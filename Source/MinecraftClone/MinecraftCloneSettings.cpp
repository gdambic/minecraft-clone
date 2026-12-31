#include "MinecraftCloneSettings.h"
#include "MinecraftClone.h"

namespace
{
	/** "/Game/Mapa/Ime" -> soft referenca na objekt Ime u tom paketu */
	FSoftObjectPath AssetPath(const FString& PackagePath)
	{
		return FSoftObjectPath(PackagePath + TEXT(".") + FPaths::GetBaseFilename(PackagePath));
	}

	/** Blueprint klasa: objekt je Ime_C */
	FSoftObjectPath ClassPath(const FString& PackagePath)
	{
		return FSoftObjectPath(PackagePath + TEXT(".") + FPaths::GetBaseFilename(PackagePath) + TEXT("_C"));
	}
}

UMinecraftCloneSettings::UMinecraftCloneSettings()
{
	InventorySlotWidgetClass = TSoftClassPtr<UInventorySlotWidget>(ClassPath(TEXT("/Game/Blueprints/UI/WBP_InventorySlot")));
	PlayerInventoryPanelClass = TSoftClassPtr<UPlayerInventoryPanel>(ClassPath(TEXT("/Game/Blueprints/UI/WBP_PlayerInventoryPanel")));
	InventoryScreenClass = TSoftClassPtr<UInventoryScreenWidget>(ClassPath(TEXT("/Game/Blueprints/UI/WBP_FullInventory")));
	CraftingTableScreenClass = TSoftClassPtr<UInventoryScreenWidget>(ClassPath(TEXT("/Game/Blueprints/UI/WBP_CraftingTable")));
	SignFontAtlas = TSoftObjectPtr<UTexture2D>(AssetPath(TEXT("/Game/UI/Signs/T_FontAtlas")));
	SignButton = TSoftObjectPtr<UTexture2D>(AssetPath(TEXT("/Game/UI/Signs/T_Button")));
	SignButtonHighlighted = TSoftObjectPtr<UTexture2D>(AssetPath(TEXT("/Game/UI/Signs/T_ButtonHighlighted")));

	// Generira ga Tools > MinecraftClone > Build Block Materials
	ItemSpriteMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Items/Generated/Materials/M_ItemSprite")));
	PickupSound = TSoftObjectPtr<USoundBase>(AssetPath(TEXT("/Game/Audio/Items/Pickup_Pop")));
	EntityColorMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Blocks/Materials/M_EntityColor")));

	// Radi ga Scripts/import_block_sounds.py
	BlockSoundAttenuation = TSoftObjectPtr<USoundAttenuation>(AssetPath(TEXT("/Game/Audio/SA_BlockSounds")));
	BlockLightCollection = TSoftObjectPtr<UMaterialParameterCollection>(AssetPath(TEXT("/Game/Blocks/Materials/MPC_BlockLight")));
	BlockCrackMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Blocks/Crack/M_BlockCrack")));
	for (int32 Stage = 0; Stage < 10; Stage++)
	{
		BlockCrackStages.Add(TSoftObjectPtr<UTexture>(AssetPath(FString::Printf(TEXT("/Game/Blocks/Crack/T_DestroyStage_%d"), Stage))));
	}
	SignTextMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Blocks/Materials/M_SignText")));

	// Redom EBlockParticle; obje spore dijele materijal. Uvozi ih Tools > MinecraftClone > Import Torch
	for (const TCHAR* Name : { TEXT("MI_ParticleFlame"), TEXT("MI_ParticleSmoke"), TEXT("MI_ParticleGlint"), TEXT("MI_ParticleSpore"),
		TEXT("MI_ParticleSpore"), TEXT("MI_ParticleNote"), TEXT("MI_ParticleGlow"), TEXT("MI_ParticleCopperFlame") })
	{
		ParticleMaterials.Add(TSoftObjectPtr<UMaterialInterface>(AssetPath(FString(TEXT("/Game/Blocks/Particles/")) + Name)));
	}

	// Uvozi ih Tools > MinecraftClone > Import Furnace
	for (int32 Index = 1; Index <= 5; Index++)
	{
		FurnaceCrackleSounds.Add(TSoftObjectPtr<USoundBase>(AssetPath(FString::Printf(TEXT("/Game/Audio/Blocks/Furnace/Fire_Crackle%d"), Index))));
	}

	// Gradi ih Tools > MinecraftClone > Build Stargate Materials
	StargateHorizonMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Stargate/M_StargateHorizon")));
	StargateKawooshMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Stargate/M_StargateKawoosh")));
	StargateChevronMaterial = TSoftObjectPtr<UMaterialInterface>(AssetPath(TEXT("/Game/Stargate/M_StargateChevron")));
}

void UMinecraftCloneSettings::ReportMissing(const FSoftObjectPath& Path)
{
	// Jednom po assetu: pozivi su i po frameu (pokupljanje, cestice)
	static TSet<FSoftObjectPath> Reported;
	if (!Reported.Contains(Path))
	{
		Reported.Add(Path);
		UE_LOG(LogVoxelData, Error, TEXT("Settings: asset ne postoji na %s (Project Settings > Game > MinecraftClone)"), *Path.ToString());
	}
}
