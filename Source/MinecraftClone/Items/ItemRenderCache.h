#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ItemType.h"
#include "ItemMeshExtruder.h"
#include "ItemRenderCache.generated.h"

class UTexture2D;
class UMaterialInterface;
class UBlockRegistry;

/**
 * Predmemorija prikaza predmeta (Minecraftov ItemModels i ItemRenderer na klijentu): ikone, materijal bloka za
 * predmet u ruci, materijal slike i ekstrudirani meshevi. Podatke cita iz UBlockRegistry; svaki asset se
 * ucitava jednom i pamti se, i neuspjeh.
 */
UCLASS()
class MINECRAFTCLONE_API UItemRenderCache : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	static UItemRenderCache* Get(const UObject* WorldContextObject);

	/**
	 * Ikona predmeta: generirana izometrijska kocka bloka (/Game/Items/Generated/T_Item_<Display.Block>) ili
	 * nacrtana slika (/Game/Items/Textures/T_Item_<Display.Texture>). Isti izvor za inventar i predmet u ruci.
	 * nullptr ako predmet nema prikaz ili tekstura ne postoji.
	 */
	UTexture2D* GetItemIconTexture(EItemType ItemType);

	/**
	 * Materijal bloka koji predmet postavlja - isti koji koristi teren; blok s tintom bioma dobiva tint prvog
	 * bioma. nullptr ako predmet ne postavlja blok ili materijal ne postoji.
	 */
	UMaterialInterface* GetBlockMaterialForItem(EItemType ItemType);

	/** M_ItemSprite (parametar "SpriteTexture") za prikaz slike u ruci, dropa i police; nullptr ako nije izgraden */
	UMaterialInterface* GetItemSpriteMaterial();

	/** Ekstrudirani mesh slike predmeta (display "sprite"); nullptr = pozivatelj crta ravan quad */
	const FItemExtrudedMeshData* GetItemExtrudedMesh(EItemType ItemType);

	/** Slika predmeta u stanju koristenja: T_Item_<Display.Texture>_Pulling<Pose> (bow_pulling_0..2); nullptr ako je nema */
	UTexture2D* GetItemPoseTexture(EItemType ItemType, int32 Pose);

	/** Ekstrudirani mesh slike u stanju koristenja; nullptr = ravan quad */
	const FItemExtrudedMeshData* GetItemPoseExtrudedMesh(EItemType ItemType, int32 Pose);

	/** Slika strijele u letu ("projectileTexture"): /Game/Items/Textures/T_Projectile_<ime>; nullptr ako je nema */
	UTexture2D* GetProjectileTexture(EItemType ItemType);

private:
	UPROPERTY()
	TObjectPtr<UBlockRegistry> Registry;

	UPROPERTY()
	TMap<EItemType, TObjectPtr<UTexture2D>> ItemIconCache;

	UPROPERTY()
	TMap<EItemType, TObjectPtr<UMaterialInterface>> ItemBlockMaterialCache;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> ItemSpriteMaterial;
	bool bItemSpriteMaterialLoaded = false;

	TMap<EItemType, TSharedPtr<FItemExtrudedMeshData>> ItemExtrudedMeshCache;

	/** Slike i meshevi stanja koristenja po (predmet, stanje), i slike strijela u letu */
	UPROPERTY()
	TMap<FIntPoint, TObjectPtr<UTexture2D>> ItemPoseTextureCache;
	TMap<FIntPoint, TSharedPtr<FItemExtrudedMeshData>> ItemPoseMeshCache;
	UPROPERTY()
	TMap<EItemType, TObjectPtr<UTexture2D>> ProjectileTextureCache;
};
