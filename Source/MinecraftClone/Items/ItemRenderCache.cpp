#include "ItemRenderCache.h"
#include "MinecraftCloneSettings.h"
#include "BlockRegistry.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MinecraftClone.h"

void UItemRenderCache::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Registry = Collection.InitializeDependency<UBlockRegistry>();
}

UItemRenderCache* UItemRenderCache::Get(const UObject* WorldContextObject)
{
	const UWorld* World = WorldContextObject ? WorldContextObject->GetWorld() : nullptr;
	const UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UItemRenderCache>() : nullptr;
}

UTexture2D* UItemRenderCache::GetItemIconTexture(EItemType ItemType)
{
	if (const TObjectPtr<UTexture2D>* Cached = ItemIconCache.Find(ItemType))
	{
		return *Cached;
	}

	UTexture2D* Texture = nullptr;
	FString Path;
	if (const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(ItemType) : nullptr)
	{
		if (Def->Display.Type == TEXT("block") && !Def->Display.Block.IsEmpty())
		{
			// Generirana izometrijska kocka: /Game/Items/Generated/T_Item_<Block>
			// (generira je Tools > MinecraftClone > Generate Items Sprites)
			Path = FString::Printf(
				TEXT("/Game/Items/Generated/T_Item_%s.T_Item_%s"),
				*Def->Display.Block, *Def->Display.Block);
		}
		else if (Def->Display.Type == TEXT("sprite") && !Def->Display.Texture.IsEmpty())
		{
			// Rucno nacrtan sprite: /Game/Items/Textures/T_Item_<Texture>
			Path = FString::Printf(
				TEXT("/Game/Items/Textures/T_Item_%s.T_Item_%s"),
				*Def->Display.Texture, *Def->Display.Texture);
		}
	}

	if (!Path.IsEmpty())
	{
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("ItemRenderCache: ikona itema ne postoji na %s"), *Path);
		}
	}

	ItemIconCache.Add(ItemType, Texture);
	return Texture;
}

UMaterialInterface* UItemRenderCache::GetItemSpriteMaterial()
{
	if (!bItemSpriteMaterialLoaded)
	{
		bItemSpriteMaterialLoaded = true;
		ItemSpriteMaterial = GetDefault<UMinecraftCloneSettings>()->ItemSpriteMaterial.LoadSynchronous();
		if (!ItemSpriteMaterial)
		{
			UE_LOG(LogVoxelData, Error, TEXT("ItemRenderCache: M_ItemSprite ne postoji - pokreni Tools > MinecraftClone > Build Block Materials"));
		}
	}

	return ItemSpriteMaterial;
}

const FItemExtrudedMeshData* UItemRenderCache::GetItemExtrudedMesh(EItemType ItemType)
{
	if (const TSharedPtr<FItemExtrudedMeshData>* Cached = ItemExtrudedMeshCache.Find(ItemType))
	{
		return Cached->Get();
	}

	TSharedPtr<FItemExtrudedMeshData> MeshData;
	const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(ItemType) : nullptr;
	if (Def && Def->Display.Type == TEXT("sprite"))
	{
		if (UTexture2D* Texture = GetItemIconTexture(ItemType))
		{
			FItemExtrudedMeshData Built = FItemMeshExtruder::Extrude(Texture);
			if (Built.IsValid())
			{
				MeshData = MakeShared<FItemExtrudedMeshData>(MoveTemp(Built));
			}
			// Neuspjeh je vec logiran u Extrude(); nullptr u cacheu znaci
			// da pozivatelji trajno padaju na flat quad
		}
	}

	ItemExtrudedMeshCache.Add(ItemType, MeshData);
	return MeshData.Get();
}

UTexture2D* UItemRenderCache::GetItemPoseTexture(EItemType ItemType, int32 Pose)
{
	const FIntPoint Key((int32)ItemType, Pose);
	if (const TObjectPtr<UTexture2D>* Cached = ItemPoseTextureCache.Find(Key))
	{
		return *Cached;
	}
	UTexture2D* Texture = nullptr;
	const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(ItemType) : nullptr;
	if (Def && Def->Display.Type == TEXT("sprite") && !Def->Display.Texture.IsEmpty())
	{
		const FString Name = FString::Printf(TEXT("T_Item_%s_Pulling%d"), *Def->Display.Texture, Pose);
		const FString Path = FString::Printf(TEXT("/Game/Items/Textures/%s.%s"), *Name, *Name);
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("ItemRenderCache: slika napinjanja ne postoji na %s - Tools > MinecraftClone > Import Custom Textures"), *Path);
		}
	}
	ItemPoseTextureCache.Add(Key, Texture);
	return Texture;
}

const FItemExtrudedMeshData* UItemRenderCache::GetItemPoseExtrudedMesh(EItemType ItemType, int32 Pose)
{
	const FIntPoint Key((int32)ItemType, Pose);
	if (const TSharedPtr<FItemExtrudedMeshData>* Cached = ItemPoseMeshCache.Find(Key))
	{
		return Cached->Get();
	}
	TSharedPtr<FItemExtrudedMeshData> MeshData;
	if (UTexture2D* Texture = GetItemPoseTexture(ItemType, Pose))
	{
		FItemExtrudedMeshData Built = FItemMeshExtruder::Extrude(Texture);
		if (Built.IsValid())
		{
			MeshData = MakeShared<FItemExtrudedMeshData>(MoveTemp(Built));
		}
	}
	ItemPoseMeshCache.Add(Key, MeshData);
	return MeshData.Get();
}

UTexture2D* UItemRenderCache::GetProjectileTexture(EItemType ItemType)
{
	if (const TObjectPtr<UTexture2D>* Cached = ProjectileTextureCache.Find(ItemType))
	{
		return *Cached;
	}
	UTexture2D* Texture = nullptr;
	const FItemDefinition* Def = Registry ? Registry->GetItemDefinition(ItemType) : nullptr;
	if (Def && !Def->ProjectileTexture.IsEmpty())
	{
		const FString Path = FString::Printf(TEXT("/Game/Items/Textures/T_Projectile_%s.T_Projectile_%s"),
			*Def->ProjectileTexture, *Def->ProjectileTexture);
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("ItemRenderCache: slika strijele u letu ne postoji na %s - Tools > MinecraftClone > Import Custom Textures"), *Path);
		}
	}
	ProjectileTextureCache.Add(ItemType, Texture);
	return Texture;
}

UMaterialInterface* UItemRenderCache::GetBlockMaterialForItem(EItemType ItemType)
{
	if (const TObjectPtr<UMaterialInterface>* Cached = ItemBlockMaterialCache.Find(ItemType))
	{
		return *Cached;
	}

	UMaterialInterface* Material = nullptr;
	const FBlockDefinition* Def = Registry ? Registry->GetBlockForItem(ItemType) : nullptr;
	if (Def && Def->Material.IsValid())
	{
		Material = Cast<UMaterialInterface>(Def->Material.TryLoad());
	}

	// Blok s biome tintom: item u ruci nosi default tint (prvi biom u JSON-u),
	// kao Minecraft - item je apstraktan, tek blok u svijetu ima biom
	if (Material && Def->BiomeTint != EBiomeTintType::None)
	{
		UMaterialInstanceDynamic* TintedMID = UMaterialInstanceDynamic::Create(Material, this);
		TintedMID->SetVectorParameterValue(TEXT("TintFallback"), Registry->GetDefaultBiomeTint(Def->BiomeTint));
		Material = TintedMID;
	}

	ItemBlockMaterialCache.Add(ItemType, Material);
	return Material;
}
