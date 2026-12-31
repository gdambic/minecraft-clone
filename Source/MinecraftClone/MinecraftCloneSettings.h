#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "MinecraftCloneSettings.generated.h"

class UMaterialInterface;
class UMaterialParameterCollection;
class USoundBase;
class USoundAttenuation;
class UTexture;
class UTexture2D;
class UInventorySlotWidget;
class UPlayerInventoryPanel;
class UInventoryScreenWidget;

/**
 * Asseti koje kod koristi po imenu, na jednom mjestu (Project Settings > Game > MinecraftClone). Zadane vrijednosti
 * su u konstruktoru, a izmjena u editoru ide u Config/DefaultGame.ini. Asseti koji se nalaze po konvenciji imena
 * (T_Item_<ime>, materijal bloka iz Blocks.json, slicice prozora po imenu) ostaju u kodu i podacima.
 *
 *   const UMinecraftCloneSettings* Settings = GetDefault<UMinecraftCloneSettings>();
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "MinecraftClone"))
class MINECRAFTCLONE_API UMinecraftCloneSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UMinecraftCloneSettings();

	virtual FName GetCategoryName() const override { return TEXT("Game"); }

	/** Ucita soft referencu (sinkrono, ali samo prvi put; poslije je to pretraga ucitanog objekta) i javi ako je nema */
	template <typename T>
	static T* Load(const TSoftObjectPtr<T>& Asset)
	{
		T* Object = Asset.LoadSynchronous();
		if (!Object && !Asset.IsNull())
		{
			ReportMissing(Asset.ToSoftObjectPath());
		}
		return Object;
	}

	template <typename T>
	static UClass* Load(const TSoftClassPtr<T>& Class)
	{
		UClass* Loaded = Class.LoadSynchronous();
		if (!Loaded && !Class.IsNull())
		{
			ReportMissing(Class.ToSoftObjectPath());
		}
		return Loaded;
	}

	// === Prozori ===

	/** Polje inventara u svim prozorima */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftClassPtr<UInventorySlotWidget> InventorySlotWidgetClass;

	/** 36 polja igraca ispod prozora peci, skrinje i rezaca */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftClassPtr<UPlayerInventoryPanel> PlayerInventoryPanelClass;

	/** Prozor inventara (E) s mrezom izrade 2x2 */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftClassPtr<UInventoryScreenWidget> InventoryScreenClass;

	/** Prozor radnog stola; prozori koje slaze C++ od njega uzimaju pozadinu i mjerilo */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftClassPtr<UInventoryScreenWidget> CraftingTableScreenClass;

	/** Minecraftov font (atlas iz Generated/Font.json) za prozor upisa na znak */
	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftObjectPtr<UTexture2D> SignFontAtlas;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftObjectPtr<UTexture2D> SignButton;

	UPROPERTY(Config, EditAnywhere, Category = "UI")
	TSoftObjectPtr<UTexture2D> SignButtonHighlighted;

	// === Predmeti ===

	/** Materijal ravne slike predmeta (parametar "SpriteTexture"): ruka, drop, polica, strijela */
	UPROPERTY(Config, EditAnywhere, Category = "Items")
	TSoftObjectPtr<UMaterialInterface> ItemSpriteMaterial;

	/** Zvuk pokupljanja dropa i strijele (entity.item.pickup) */
	UPROPERTY(Config, EditAnywhere, Category = "Items")
	TSoftObjectPtr<USoundBase> PickupSound;

	/** Materijal jednobojnih dijelova koji primaju svjetlo baklje (ruka, buzdovan) */
	UPROPERTY(Config, EditAnywhere, Category = "Items")
	TSoftObjectPtr<UMaterialInterface> EntityColorMaterial;

	// === Blokovi ===

	/** Prostorni pad zvukova blokova */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TSoftObjectPtr<USoundAttenuation> BlockSoundAttenuation;

	/** Jacina svjetla blokova za sve materijale blokova */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TSoftObjectPtr<UMaterialParameterCollection> BlockLightCollection;

	/** Pukotina pri kopanju: materijal i slicice destroy_stage 0-9 */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TSoftObjectPtr<UMaterialInterface> BlockCrackMaterial;

	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TArray<TSoftObjectPtr<UTexture>> BlockCrackStages;

	/** Tekst na znaku (slova iz atlasa fonta) */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TSoftObjectPtr<UMaterialInterface> SignTextMaterial;

	/** Cestice po vrsti, redom EBlockParticle (plamen, dim, iskra, spora koja pada, spora u zraku, nota, sjaj, bakreni plamen) */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TArray<TSoftObjectPtr<UMaterialInterface>> ParticleMaterials;

	/** Pucketanje vatre u peci (block.furnace.fire_crackle) */
	UPROPERTY(Config, EditAnywhere, Category = "Blocks")
	TArray<TSoftObjectPtr<USoundBase>> FurnaceCrackleSounds;

	// === Stargate (Docs/PLAN_Stargate.md) ===

	/** Horizont dogadaja u otvoru vrata (dvostran, proziran) */
	UPROPERTY(Config, EditAnywhere, Category = "Stargate")
	TSoftObjectPtr<UMaterialInterface> StargateHorizonMaterial;

	/** Nestabilni vrtlog pri otvaranju vrata (parametar "Opacity") */
	UPROPERTY(Config, EditAnywhere, Category = "Stargate")
	TSoftObjectPtr<UMaterialInterface> StargateKawooshMaterial;

	/** Narancasti sjaj zakljucanog chevrona preko bloka oboda */
	UPROPERTY(Config, EditAnywhere, Category = "Stargate")
	TSoftObjectPtr<UMaterialInterface> StargateChevronMaterial;

private:
	static void ReportMissing(const FSoftObjectPath& Path);
};
