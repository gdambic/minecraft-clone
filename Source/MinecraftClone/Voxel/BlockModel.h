#pragma once

#include "CoreMinimal.h"

class FJsonObject;
class UStaticMesh;
class UMaterialInterface;

/**
 * Model bloka koji nije puna kocka, u Minecraftovom formatu (models/block/*.json):
 * popis kvadara s koordinatama 0..16 unutar celije, opcionalnom rotacijom oko
 * jedne osi i UV pravokutnikom po stranici. JSON polje "model" u Blocks.json
 * se prepisuje iz jara bez preracunavanja.
 *
 * Minecraftove osi su x = istok, y = gore, z = jug; nase su X = istok, Y = jug,
 * Z = gore. Pretvorbu radi BlockModel::McToLocal i nigdje drugdje.
 */
struct FBlockModelFace
{
	bool bPresent = false;

	/** u1, v1, u2, v2 u pikselima teksture (v raste prema dolje) */
	FVector4f UV = FVector4f(0.f, 0.f, 16.f, 16.f);

	/** Zakret teksture na licu u cetvrtinama kruga (JSON "rotation": 0/90/180/270, Minecraftov Quadrant) */
	int32 RotationShift = 0;

	/** Ploha s Minecraftovim "tintindex" (JSON "tint"): materijal je boji bojom bioma bloka */
	bool bTint = false;
};

struct FBlockModelElement
{
	FVector3f From = FVector3f::ZeroVector;
	FVector3f To = FVector3f(16.f);

	bool bHasRotation = false;
	FVector3f RotationOrigin = FVector3f(8.f);

	/** 0 = x, 1 = y, 2 = z (Minecraftove osi) */
	int32 RotationAxis = 1;

	/** Stupnjevi; pozitivno = suprotno od kazaljke gledano s pozitivnog kraja osi */
	float RotationAngle = 0.f;

	/**
	 * Minecraftov "rescale" (BlockElementRotation.computeRescale): prije zakreta se element okomito
	 * na os rastegne za 1 / max(|cos|, |sin|), pa krizni model biljke ide od kuta do kuta celije
	 */
	bool bRescale = false;

	/** Minecraftov "light_emission" (0-15): element se crta tom svjetlinom i u mraku (krijesnice) */
	int32 LightEmission = 0;

	/** Redom: down, up, north, south, west, east */
	FBlockModelFace Faces[6];

	/**
	 * Zakret cijelog elementa oko sredista celije, u nasim osima, nakon vlastite
	 * rotacije elementa. Postavlja ga slaganje modela iz dijelova (JSON
	 * "multipart"): bocna precka ograde je isti model zakrenut na cetiri strane.
	 */
	FQuat4f PartRotation = FQuat4f::Identity;
};

/**
 * Cetverokut zadan vrhovima (JSON "quads"): model koji Minecraft ne crta iz modela bloka nego
 * iz entitetskog modela u kodu (znak, SignRenderer). Generator vrhove vec stavi u celiju, pa
 * igra samo pretvara osi. Vrhovi su u Minecraftovim pikselima celije, UV u pikselima teksture.
 */
struct FBlockModelQuad
{
	FVector3f Positions[4];
	FVector2f UVs[4];

	/** Normala lica u Minecraftovim osima; po njoj se bira redoslijed vrhova trokuta */
	FVector3f Normal = FVector3f(0.f, 1.f, 0.f);

	/** Zakret oko sredista celije u nasim osima, kao FBlockModelElement::PartRotation */
	FQuat4f PartRotation = FQuat4f::Identity;

	/** Boja vrhova (sRGB); tekst znaka u nju upise boju teksta, model bloka ostaje bijel */
	FColor Color = FColor::White;
};

struct FBlockModel
{
	TArray<FBlockModelElement> Elements;
	TArray<FBlockModelQuad> Quads;

	/**
	 * Sirina i visina teksture u pikselima - UV se dijeli s njima. JSON
	 * "textureSize": broj (kvadrat) ili [sirina, visina] za teksturu slozenu od
	 * vise Minecraftovih (poluga: kamen i rucka jedno do drugog, 32 x 16).
	 */
	FVector2f TextureSize = FVector2f(16.f, 16.f);

	/**
	 * Vlastiti obris modela za ciljanje (JSON "shape" unutar modela), kad se
	 * razlikuje od obrisa bloka: pritisnut gumb je nizi od otpustenog. U nasim
	 * osima i u jedinici "blok", kao FBlockDefinition::Shape.
	 */
	bool bHasShape = false;
	FBox Shape = FBox(ForceInit);
};

namespace BlockModel
{
	/** Procitaj "model" objekt iz Blocks.json. Vraca false i opis greske ako unos nije ispravan. */
	bool Parse(const TSharedPtr<FJsonObject>& Json, FBlockModel& OutModel, FString& OutError);

	/** Dodaj elemente modela Part u Target, zakrenute oko sredista celije (nase osi). */
	/**
	 * Dodaj dio modela zakrenut za Rotation (multipart). bUvLock: tekstura ostaje
	 * poravnata sa svijetom (Minecraftov "uvlock") - lice dobiva zadani UV
	 * (FaceBakery.defaultFaceUV) mjesta na kojem je nakon zakreta, unutar istog
	 * mjesta u slozenoj teksturi.
	 */
	void AppendRotated(FBlockModel& Target, const FBlockModel& Part, const FQuat& Rotation, bool bUvLock = false);

	/** Kutija oko svih elemenata modela u lokalnom prostoru bloka. */
	FBox GetBounds(const FBlockModel& Model, float BlockSize);

	/** Tocka u Minecraftovim koordinatama celije (0..16) -> lokalni prostor bloka (ishodiste = srediste celije). */
	FVector McToLocal(const FVector3f& McPoint, float BlockSize);

	/**
	 * Izgradi static mesh iz modela (u memoriji, bez asseta). Kolizija mesha je
	 * jedna kutija CollisionBox (obris za ciljanje), u lokalnom prostoru bloka.
	 */
	UStaticMesh* BuildStaticMesh(UObject* Outer, FName Name, const FBlockModel& Model,
		UMaterialInterface* Material, const FBox& CollisionBox, float BlockSize, const TArray<FBox>* CollisionBoxes = nullptr);

	/** Kutije elemenata modela nakon zakreta dijela, u lokalnom prostoru bloka */
	TArray<FBox> GetElementBoxes(const FBlockModel& Model, float BlockSize);
}
