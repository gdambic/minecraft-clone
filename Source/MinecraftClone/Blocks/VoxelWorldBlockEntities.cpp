// Sadrzaj bloka (FBlockEntity, BlockEntity.h) po polozaju bloka i pec po Minecraftu (Docs/PLAN_Furnace.md): dohvat,
// tick u fazi sadrzaja blokova i uklanjanje; taljenje je u BlockEntity.cpp, test je u Tests/FurnaceTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "GameClockSubsystem.h"
#include "SpawnerDisplayActor.h"
#include "BlockBehavior.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "ToolData.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	constexpr int32 FurnaceCrackleCount = 5;
}

FBlockEntity* AVoxelWorld::GetBlockEntity(FIntVector GridPosition, bool bCreate)
{
	// Neucitan chunk daje Air, pa sadrzaj u njemu nije dostupan dok se ne vrati
	const EBlockType Type = GetBlockTypeAt(GridPosition);
	if (Type == EBlockType::Air)
	{
		return nullptr;
	}
	if (TUniquePtr<FBlockEntity>* Existing = BlockEntities.Find(GridPosition))
	{
		if ((*Existing)->Type == Type)
		{
			return Existing->Get();
		}
	}
	const FBlockBehavior* Behavior = bCreate ? BlockBehaviorByType[(uint16)Type] : nullptr;
	TUniquePtr<FBlockEntity> Created = Behavior ? Behavior->NewBlockEntity() : nullptr;
	if (!Created)
	{
		return nullptr;
	}
	// Sadrzaj neke prijasnje vrste bloka na istom mjestu se ne nasljeduje
	Created->Type = Type;
	return BlockEntities.Add(GridPosition, MoveTemp(Created)).Get();
}

FFurnaceBlockEntity* AVoxelWorld::GetFurnaceData(FIntVector GridPosition, bool bCreate)
{
	return CastBlockEntity<FFurnaceBlockEntity>(GetBlockEntity(GridPosition, bCreate));
}

int32 AVoxelWorld::GetFuelBurnTime(EItemType Item) const
{
	return FFurnaceBlockEntity::GetFuelBurnTime(*this, Item);
}

bool AVoxelWorld::CanSmeltItem(EItemType Item, ECookingRecipeType Type) const
{
	const UCraftingRecipeRegistry* Recipes = GetRecipes();
	return Recipes && Recipes->FindSmeltingRecipe(Item, Type) != nullptr;
}

ECookingRecipeType AVoxelWorld::GetFurnaceRecipeType(const FIntVector& Pos) const
{
	return FFurnaceBlockEntity::GetRecipeType(*this, Pos);
}

const UCraftingRecipeRegistry* AVoxelWorld::GetRecipes() const
{
	return UCraftingRecipeRegistry::Get(this);
}

int32 AVoxelWorld::TickBlockEntities()
{
	int32 Ticked = 0;
	TArray<FIntVector> Orphans;
	for (TPair<FIntVector, TUniquePtr<FBlockEntity>>& Pair : BlockEntities)
	{
		// Sadrzaj u chunku koji nije u memoriji miruje, kao u Minecraftu
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pair.Key));
		if (!Chunk || Chunk->State != EChunkState::Applied)
		{
			continue;
		}
		// Na mjestu je sad druga vrsta bloka: sadrzaj vise ne pripada nicemu
		if (Chunk->GetBlock(GridToLocal(Pair.Key)) != Pair.Value->Type)
		{
			Orphans.Add(Pair.Key);
			continue;
		}
		if (Pair.Value->Tick(*this, Pair.Key))
		{
			Ticked++;
		}
	}
	for (const FIntVector& Pos : Orphans)
	{
		TUniquePtr<FBlockEntity> Orphan;
		BlockEntities.RemoveAndCopyValue(Pos, Orphan);
		Orphan->SetRemoved(*this, Pos);
		DirtyBlockEntityDisplays.Add(Pos);
	}
	return Ticked;
}

void AVoxelWorld::RemoveBlockEntityAt(const FIntVector& Pos, bool bDropContents)
{
	TUniquePtr<FBlockEntity> Data;
	if (!BlockEntities.RemoveAndCopyValue(Pos, Data))
	{
		return;
	}
	// Level.removeBlockEntity: preRemoveSideEffects (blok razbijen) pa setRemoved
	if (bDropContents)
	{
		Data->PreRemoveSideEffects(*this, Pos);
	}
	Data->SetRemoved(*this, Pos);
	DirtyBlockEntityDisplays.Add(Pos);
}

void AVoxelWorld::BlockEntityChanged(const FIntVector& Pos)
{
	DirtyBlockEntityDisplays.Add(Pos);
}

void AVoxelWorld::MarkBlockEntityDisplaysInChunk(const FIntPoint& Coord)
{
	for (const TPair<FIntVector, TUniquePtr<FBlockEntity>>& Pair : BlockEntities)
	{
		if (GridToChunk(Pair.Key) == Coord)
		{
			DirtyBlockEntityDisplays.Add(Pair.Key);
		}
	}
}

void AVoxelWorld::UnloadBlockEntitiesInChunk(const FIntPoint& Coord)
{
	// LevelChunk.clearAllBlockEntities -> setRemoved: zvuk gramofona stane, skrinja se zatvori, zvono umiri; sadrzaj
	// ostaje u memoriji
	for (TPair<FIntVector, TUniquePtr<FBlockEntity>>& Pair : BlockEntities)
	{
		if (GridToChunk(Pair.Key) != Coord)
		{
			continue;
		}
		Pair.Value->SetRemoved(*this, Pair.Key);
		DirtyBlockEntityDisplays.Add(Pair.Key);
		// Stanja koja prate prikaz (podignut poklopac, ljuljanje; nisu Minecraftova) vrate se bez animacije, samo u
		// podacima chunka koji odlazi
		const EBlockType Type = GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Registry && Type == Pair.Value->Type ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def)
		{
			continue;
		}
		uint16 State = GetBlockStateAt(Pair.Key);
		const uint16 Before = State;
		if (Def->HasProperty(BlockStateProperties::ChestLid))
		{
			State = Def->SetValue(State, BlockStateProperties::ChestLid, EChestLid::Closed);
		}
		if (Def->HasProperty(BlockStateProperties::Shaking))
		{
			State = Def->SetValue(State, BlockStateProperties::Shaking, false);
		}
		if (State != Before)
		{
			SetBlockData(Pair.Key, Type, /*bMarkModified=*/true, State);
		}
	}
}

void AVoxelWorld::UpdateBlockEntityDisplays()
{
	if (DirtyBlockEntityDisplays.Num() > 0)
	{
		const TArray<FIntVector> Dirty = DirtyBlockEntityDisplays.Array();
		DirtyBlockEntityDisplays.Reset();
		for (const FIntVector& Pos : Dirty)
		{
			UpdateSignText(Pos);
			UpdateShelfItems(Pos);
			UpdateSpawnerDisplay(Pos);
			UpdateChestLid(Pos);
			UpdateBellBody(Pos);
			UpdatePotWobble(Pos);
		}
	}
	// SpawnerRenderState.spin = lerp(partial, oSpin, spin) * 10
	const double Partial = Clock ? Clock->GetPartialTick() : 0.f;
	for (const TPair<FIntVector, TObjectPtr<ASpawnerDisplayActor>>& Pair : SpawnerDisplays)
	{
		const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pair.Key);
		const FSpawnerBlockEntity* Entity = Found ? CastBlockEntity<FSpawnerBlockEntity>(Found->Get()) : nullptr;
		if (Entity && IsValid(Pair.Value))
		{
			Pair.Value->SetSpinDegrees((float)(FMath::Lerp(Entity->Spawner.OSpin, Entity->Spawner.Spin, Partial) * 10.0));
		}
	}
}

void AVoxelWorld::SpawnItemAt(const FVector& Position, EItemType Item)
{
	AItemDrop::SpawnItemDrop(this, Item, GetActorLocation() + Position * BlockSize);
}

void AVoxelWorld::PlayFurnaceCrackle(const FIntVector& Pos)
{
	const FVector WorldLocation = GridToWorld(Pos.X, Pos.Y, Pos.Z);
	if (!bFurnaceCrackleLoaded)
	{
		bFurnaceCrackleLoaded = true;
		for (int32 Index = 1; Index <= FurnaceCrackleCount; Index++)
		{
			const FString Path = FString::Printf(TEXT("/Game/Audio/Blocks/Furnace/Fire_Crackle%d.Fire_Crackle%d"), Index, Index);
			if (USoundBase* Sound = LoadObject<USoundBase>(nullptr, *Path))
			{
				FurnaceCrackleSounds.Add(Sound);
			}
		}
		if (FurnaceCrackleSounds.Num() == 0)
		{
			UE_LOG(LogVoxelBlocks, Warning, TEXT("VoxelWorld: nema zvuka pucketanja peci - pokreni Tools > MinecraftClone > Import Furnace"));
		}
	}
	if (FurnaceCrackleSounds.Num() == 0)
	{
		return;
	}

	USoundBase* Sound = FurnaceCrackleSounds[FMath::RandHelper(FurnaceCrackleSounds.Num())];
	UGameplayStatics::PlaySoundAtLocation(this, Sound, WorldLocation, 1.0f, 1.0f, 0.0f,
		Registry ? Registry->GetBlockSoundAttenuation() : nullptr);
}
