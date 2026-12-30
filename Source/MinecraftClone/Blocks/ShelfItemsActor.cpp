#include "ShelfItemsActor.h"
#include "ItemRenderCache.h"
#include "BlockDefinition.h"
#include "BlockLightReceiverComponent.h"
#include "BlockRegistry.h"
#include "ItemMeshExtruder.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"

namespace
{
	/** ShelfRenderer.submitItem: PoseStack.scale(0.25) */
	constexpr float GShelfItemScale = 0.25f;
}

AShelfItemsActor::AShelfItemsActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	for (int32 Slot = 0; Slot < NumSlots; Slot++)
	{
		BlockMeshes[Slot] = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("BlockMesh%d"), Slot));
		BlockMeshes[Slot]->SetupAttachment(Root);
		BlockMeshes[Slot]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BlockMeshes[Slot]->SetCanEverAffectNavigation(false);
		BlockMeshes[Slot]->SetVisibility(false);

		SpriteMeshes[Slot] = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("SpriteMesh%d"), Slot));
		SpriteMeshes[Slot]->SetupAttachment(Root);
		SpriteMeshes[Slot]->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SpriteMeshes[Slot]->SetCanEverAffectNavigation(false);
		SpriteMeshes[Slot]->SetVisibility(false);
	}
	LightReceiver = CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("LightReceiver"));
}

void AShelfItemsActor::SetSlotItem(int32 Slot, EItemType Item, const FVector& Location, const FRotator& Rotation)
{
	if (Slot < 0 || Slot >= NumSlots)
	{
		return;
	}
	Items[Slot] = Item;
	UStaticMeshComponent* BlockMesh = BlockMeshes[Slot];
	UProceduralMeshComponent* SpriteMesh = SpriteMeshes[Slot];
	BlockMesh->SetVisibility(false);
	SpriteMesh->SetVisibility(false);

	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* Def = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	if (!Def)
	{
		Items[Slot] = EItemType::None;
		return;
	}

	// Isti izgled kao drop (AItemDrop::InitializeFromRegistry): ravna slika je ekstrudirana ploca, ostalo mesh predmeta.
	// ShelfRenderer predmet centrira po visini granica modela; ovdje su i ploca i kocka vec centrirane u ishodistu.
	if (Def->Display.Type == TEXT("sprite"))
	{
		UItemRenderCache* RenderCache = UItemRenderCache::Get(this);
		UTexture2D* Texture = RenderCache ? RenderCache->GetItemIconTexture(Item) : nullptr;
		UMaterialInterface* Material = RenderCache ? RenderCache->GetItemSpriteMaterial() : nullptr;
		const FItemExtrudedMeshData* MeshData = RenderCache ? RenderCache->GetItemExtrudedMesh(Item) : nullptr;
		if (Texture && Material && MeshData)
		{
			UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, this);
			MID->SetTextureParameterValue(TEXT("SpriteTexture"), Texture);
			SpriteMesh->ClearAllMeshSections();
			SpriteMesh->CreateMeshSection(0, MeshData->Vertices, MeshData->Triangles, MeshData->Normals, MeshData->UVs,
				TArray<FColor>(), TArray<FProcMeshTangent>(), false);
			SpriteMesh->SetMaterial(0, MID);
			SpriteMesh->SetRelativeLocationAndRotation(Location, Rotation);
			SpriteMesh->SetRelativeScale3D(FVector(GShelfItemScale));
			SpriteMesh->SetVisibility(true);
		}
	}
	else
	{
		UStaticMesh* Mesh = Cast<UStaticMesh>(Def->Mesh.TryLoad());
		UMaterialInterface* Material = Cast<UMaterialInterface>(Def->Material.TryLoad());
		if (Mesh)
		{
			BlockMesh->SetStaticMesh(Mesh);
			if (Material)
			{
				// Blok s bojom bioma: predmet nosi zadanu boju, kao ikona i drop
				const FBlockDefinition* BlockDef = Registry->GetBlockForItem(Item);
				if (BlockDef && BlockDef->BiomeTint != EBiomeTintType::None)
				{
					UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, this);
					MID->SetVectorParameterValue(TEXT("TintFallback"), Registry->GetDefaultBiomeTint(BlockDef->BiomeTint));
					Material = MID;
				}
				BlockMesh->SetMaterial(0, Material);
			}
			const FVector Center = Mesh->GetBounds().Origin * GShelfItemScale;
			BlockMesh->SetRelativeLocationAndRotation(Location - Rotation.RotateVector(Center), Rotation);
			BlockMesh->SetRelativeScale3D(FVector(GShelfItemScale));
			BlockMesh->SetVisibility(true);
		}
	}
	if (LightReceiver)
	{
		LightReceiver->UpdateNow();
	}
}

bool AShelfItemsActor::GetSlotWorldCenter(int32 Slot, FVector& OutCenter) const
{
	if (Slot < 0 || Slot >= NumSlots || Items[Slot] == EItemType::None)
	{
		return false;
	}
	const UPrimitiveComponent* Visible = BlockMeshes[Slot]->IsVisible() ? static_cast<const UPrimitiveComponent*>(BlockMeshes[Slot])
		: SpriteMeshes[Slot]->IsVisible() ? static_cast<const UPrimitiveComponent*>(SpriteMeshes[Slot]) : nullptr;
	if (!Visible)
	{
		return false;
	}
	OutCenter = Visible->Bounds.Origin;
	return true;
}
