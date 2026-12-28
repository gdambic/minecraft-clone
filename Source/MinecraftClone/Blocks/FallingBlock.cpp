#include "FallingBlock.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "VoxelWorld.h"
#include "VoxelConstants.h"

AFallingBlock::AFallingBlock()
{
	// Korake daje AVoxelWorld
	PrimaryActorTick.bCanEverTick = false;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetCanEverAffectNavigation(false);
	MeshComponent->SetMobility(EComponentMobility::Movable);
	RootComponent = MeshComponent;
}

void AFallingBlock::Init(const FIntVector& Pos, EBlockType Type, uint16 State, UStaticMesh* Mesh, UMaterialInterface* Material,
	const FVector& WorldLocation)
{
	BlockType = Type;
	BlockState = State;
	GridX = Pos.X;
	GridY = Pos.Y;
	CenterZ = Pos.Z;
	PreviousCenterZ = Pos.Z;
	ColumnOrigin = WorldLocation - FVector(0., 0., Pos.Z * VoxelConstants::BlockSize);

	MeshComponent->SetStaticMesh(Mesh);
	if (Material)
	{
		MeshComponent->SetMaterial(0, Material);
	}
	SetActorLocation(WorldLocation);
}

bool AFallingBlock::StepTick(AVoxelWorld& World)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	const auto IsSolid = [&World, Registry, this](int32 Z)
	{
		const EBlockType Type = World.GetBlockTypeAt(FIntVector(GridX, GridY, Z));
		const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		return Def && Def->bHasCollision;
	};
	const auto DropAsItem = [&World, Registry, this](int32 Z)
	{
		// FallingBlockEntity: spawnAtLocation(block) - ispada sam blok, ne njegov plijen
		const EItemType Item = Registry ? Registry->GetItemTypeForBlock(BlockType) : EItemType::None;
		AItemDrop::SpawnItemDrop(&World, Item, World.GridToWorld(GridX, GridY, Z));
	};

	Time++;
	PreviousCenterZ = CenterZ;
	VelocityZ -= Gravity;
	const double NewCenterZ = CenterZ + VelocityZ;

	// Tlo: prva celija s kolizijom izmedu celije u kojoj je blok i dna bloka nakon pomaka
	const int32 CurrentCell = FMath::RoundToInt32(CenterZ);
	const int32 BottomCell = FMath::RoundToInt32(NewCenterZ - 0.5);
	for (int32 Z = CurrentCell - 1; Z >= BottomCell; Z--)
	{
		if (!IsSolid(Z))
		{
			continue;
		}

		// Blok je na tlu u celiji iznad. Prazna celija prima blok; zauzeta (baklja) ga pretvara u predmet
		const FIntVector Landing(GridX, GridY, Z + 1);
		CenterZ = Z + 1;
		if (World.GetBlockTypeAt(Landing) == EBlockType::Air && VoxelGrid::IsValidZ(Landing.Z))
		{
			World.SetBlockType(Landing.X, Landing.Y, Landing.Z, BlockType);
			if (World.GetBlockTypeAt(Landing) != BlockType)
			{
				// Chunk nije ucitan do kraja: blok se ne smije izgubiti
				DropAsItem(Landing.Z);
			}
		}
		else
		{
			DropAsItem(Landing.Z);
		}
		return false;
	}

	CenterZ = NewCenterZ;

	// FallingBlockEntity.tick: nakon 100 tickova izvan svijeta ili nakon 600 tickova blok ispada kao predmet
	const int32 Cell = FMath::RoundToInt32(CenterZ);
	if ((Time > 100 && !VoxelGrid::IsValidZ(Cell)) || Time > 600)
	{
		DropAsItem(Cell);
		return false;
	}

	VelocityZ *= Drag;
	return true;
}

void AFallingBlock::UpdateVisual(float Partial)
{
	const double Z = FMath::Lerp(PreviousCenterZ, CenterZ, (double)FMath::Clamp(Partial, 0.f, 1.f));
	SetActorLocation(ColumnOrigin + FVector(0., 0., Z * VoxelConstants::BlockSize));
}
