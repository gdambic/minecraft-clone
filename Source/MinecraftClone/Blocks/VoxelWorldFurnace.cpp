// Sadrzaj bloka (FBlockEntity) i pec po Minecraftu (Docs/PLAN_Furnace.md): sadrzaj po polozaju bloka,
// taljenje u tickovima od 1/20 s; test je u Tests/FurnaceTest.cpp. Pravila su prepisana iz
// AbstractFurnaceBlockEntity (serverTick, canBurn, burn, setItem) i FuelValues.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "Components/AudioComponent.h"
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
	/** Nakon zastoja (ucitavanje) pec ne nadoknaduje vise od ovoliko tickova po frameu */
	constexpr int32 MaxFurnaceTicksPerFrame = 10;

	constexpr int32 FurnaceCrackleCount = 5;
}

FBlockEntity* AVoxelWorld::GetBlockEntity(FIntVector GridPosition, bool bCreate)
{
	// Neucitan chunk daje Air, pa sadrzaj u njemu nije dostupan dok se ne vrati
	const EBlockType Type = GetBlockTypeAt(GridPosition);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || (Def->ContainerSize <= 0 && !IsSignBehavior(Def->Behavior) && Def->Behavior != EBlockBehavior::Spawner))
	{
		return nullptr;
	}
	FBlockEntity* Existing = BlockEntities.Find(GridPosition);
	if (Existing && Existing->Type == Type)
	{
		return Existing;
	}
	if (!bCreate)
	{
		return nullptr;
	}
	// Sadrzaj neke prijasnje vrste bloka na istom mjestu se ne nasljeduje
	FBlockEntity& Created = BlockEntities.Add(GridPosition);
	Created.Type = Type;
	Created.Slots.SetNum(Def->ContainerSize);
	return &Created;
}

FBlockEntity* AVoxelWorld::GetFurnaceData(FIntVector GridPosition, bool bCreate)
{
	return BehaviorByType[(uint16)GetBlockTypeAt(GridPosition)] == EBlockBehavior::Furnace
		? GetBlockEntity(GridPosition, bCreate) : nullptr;
}

int32 AVoxelWorld::GetFuelBurnTime(EItemType Item) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* Def = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	return Def ? FMath::Max(Def->BurnTime, 0) : 0;
}

bool AVoxelWorld::CanSmeltItem(EItemType Item, ECookingRecipeType Type) const
{
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	return Recipes && Recipes->FindSmeltingRecipe(Item, Type) != nullptr;
}

ECookingRecipeType AVoxelWorld::GetFurnaceRecipeType(const FIntVector& Pos) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	return Def ? Def->FurnaceRecipeType : ECookingRecipeType::Smelting;
}

void AVoxelWorld::ResetFurnaceCooking(FIntVector GridPosition)
{
	FBlockEntity* Data = BlockEntities.Find(GridPosition);
	if (!Data)
	{
		return;
	}
	// setItem: novo trajanje po receptu novog predmeta (200 ako recepta nema), napredak na nulu
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const FInventorySlot& Input = Data->Slots[FFurnaceData::SlotInput];
	const FSmeltingRecipe* Recipe = Recipes && !Input.IsEmpty()
		? Recipes->FindSmeltingRecipe(Input.ItemType, GetFurnaceRecipeType(GridPosition)) : nullptr;
	Data->Furnace.CookingTotalTime = Recipe ? Recipe->CookingTime : FFurnaceData::DefaultCookingTime;
	Data->Furnace.CookingTimer = 0;
}

void AVoxelWorld::StepFurnace(const FIntVector& Pos, FBlockEntity& Data)
{
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Recipes || !Registry)
	{
		return;
	}

	FInventorySlot& Input = Data.Slots[FFurnaceData::SlotInput];
	FInventorySlot& Fuel = Data.Slots[FFurnaceData::SlotFuel];
	FInventorySlot& Result = Data.Slots[FFurnaceData::SlotResult];

	// Visoka pec i dimilica: samo recepti svoje vrste, gorivo upola krace (BlastFurnaceBlockEntity.getBurnDuration)
	const ECookingRecipeType RecipeType = GetFurnaceRecipeType(Pos);
	const int32 BurnDivisor = RecipeType == ECookingRecipeType::Smelting ? 1 : 2;

	const bool bWasLit = Data.Furnace.IsLit();
	if (bWasLit)
	{
		Data.Furnace.LitTimeRemaining--;
	}

	const bool bHasInput = !Input.IsEmpty();
	const bool bHasFuel = !Fuel.IsEmpty();

	if (Data.Furnace.IsLit() || (bHasFuel && bHasInput))
	{
		const FSmeltingRecipe* Recipe = bHasInput ? Recipes->FindSmeltingRecipe(Input.ItemType, RecipeType) : nullptr;

		// canBurn: ima sto taliti i rezultat ima kamo (prazno polje ili isti predmet koji jos stane)
		const auto CanBurn = [&]()
		{
			if (Input.IsEmpty() || !Recipe)
			{
				return false;
			}
			if (Result.IsEmpty())
			{
				return true;
			}
			if (Result.ItemType != Recipe->Result.ItemType)
			{
				return false;
			}
			const FItemDefinition* ResultDef = Registry->GetItemDefinition(Result.ItemType);
			return Result.Quantity < (ResultDef ? ResultDef->MaxStackSize : 64);
		};

		// Novi komad goriva pali se samo kad ima sto taliti
		if (!Data.Furnace.IsLit() && CanBurn())
		{
			Data.Furnace.LitTimeRemaining = GetFuelBurnTime(Fuel.ItemType) / BurnDivisor;
			Data.Furnace.LitTotalTime = Data.Furnace.LitTimeRemaining;
			if (Data.Furnace.IsLit() && bHasFuel)
			{
				Fuel.Quantity--;
				if (Fuel.Quantity <= 0)
				{
					Fuel.Clear();
				}
			}
		}

		if (Data.Furnace.IsLit() && CanBurn())
		{
			Data.Furnace.CookingTimer++;
			if (Data.Furnace.CookingTimer == Data.Furnace.CookingTotalTime)
			{
				Data.Furnace.CookingTimer = 0;
				Data.Furnace.CookingTotalTime = Recipe->CookingTime;

				// burn: jedan predmet s ulaza postaje jedan rezultat
				if (Result.IsEmpty())
				{
					Result.ItemType = Recipe->Result.ItemType;
					Result.Quantity = Recipe->Result.Count;
				}
				else
				{
					Result.Quantity++;
				}
				Input.Quantity--;
				if (Input.Quantity <= 0)
				{
					Input.Clear();
				}
			}
		}
		else
		{
			Data.Furnace.CookingTimer = 0;
		}
	}
	else if (!Data.Furnace.IsLit() && Data.Furnace.CookingTimer > 0)
	{
		// Bez vatre se napredak vraca, dva ticka odjednom (BURN_COOL_SPEED)
		Data.Furnace.CookingTimer = FMath::Clamp(Data.Furnace.CookingTimer - 2, 0, Data.Furnace.CookingTotalTime);
	}

	// Vatra se upalila ili ugasila: stanje bloka nosi izgled i svjetlo
	if (bWasLit != Data.Furnace.IsLit())
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		if (Def && Def->HasProperty(BlockStateProperties::Lit))
		{
			SetBlockStateAt(Pos, Def->SetValue(GetBlockStateAt(Pos), BlockStateProperties::Lit, Data.Furnace.IsLit()));
		}
	}
}

int32 AVoxelWorld::StepLoadedFurnaces()
{
	int32 Stepped = 0;
	TArray<FIntVector> Orphans;
	for (TPair<FIntVector, FBlockEntity>& Pair : BlockEntities)
	{
		// Pec u chunku koji nije u memoriji miruje, kao u Minecraftu
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pair.Key));
		if (!Chunk || Chunk->State != EChunkState::Applied)
		{
			continue;
		}
		// Na mjestu je sad druga vrsta bloka: sadrzaj vise ne pripada nicemu
		const EBlockType Type = Chunk->GetBlock(GridToLocal(Pair.Key));
		if (Type != Pair.Value.Type)
		{
			Orphans.Add(Pair.Key);
			continue;
		}
		if (BehaviorByType[(uint16)Type] == EBlockBehavior::Furnace)
		{
			StepFurnace(Pair.Key, Pair.Value);
			Stepped++;
		}
		// JukeboxBlock.getTicker: pjesma tece dok je chunk u memoriji
		else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Jukebox)
		{
			StepJukebox(Pair.Key, Pair.Value);
		}
		// SpawnerBlock.getTicker: serverTick i clientTick svaki tick dok je chunk u memoriji
		else if (BehaviorByType[(uint16)Type] == EBlockBehavior::Spawner)
		{
			StepSpawner(Pair.Key, Pair.Value);
		}
	}
	for (const FIntVector& Pos : Orphans)
	{
		BlockEntities.Remove(Pos);
	}
	return Stepped;
}

void AVoxelWorld::TickFurnaces(float DeltaSeconds)
{
	if (BlockEntities.Num() == 0)
	{
		FurnaceTickAccumulator = 0.f;
		return;
	}

	FurnaceTickAccumulator = FMath::Min(FurnaceTickAccumulator + DeltaSeconds, MaxFurnaceTicksPerFrame * VoxelConstants::TickSeconds);
	while (FurnaceTickAccumulator >= VoxelConstants::TickSeconds)
	{
		FurnaceTickAccumulator -= VoxelConstants::TickSeconds;
		StepLoadedFurnaces();
	}
}

void AVoxelWorld::RemoveBlockEntityAt(const FIntVector& Pos, bool bDropContents)
{
	FBlockEntity Data;
	if (!BlockEntities.RemoveAndCopyValue(Pos, Data))
	{
		return;
	}
	// Gramofon (JukeboxBlockEntity.setRemoved): zvuk pjesme stane
	TObjectPtr<UAudioComponent> Audio;
	if (JukeboxAudio.RemoveAndCopyValue(Pos, Audio) && Audio)
	{
		Audio->Stop();
	}
	if (!bDropContents)
	{
		return;
	}
	// JukeboxBlockEntity.preRemoveSideEffects -> popOutTheItem: ploca iskoci iznad bloka
	if (BehaviorByType[(uint16)Data.Type] == EBlockBehavior::Jukebox)
	{
		if (Data.Slots.Num() > 0 && !Data.Slots[0].IsEmpty())
		{
			const FVector Offset((ParticleRandom.FRand() - 0.5f) * 0.7f, (ParticleRandom.FRand() - 0.5f) * 0.7f, 0.51f);
			AItemDrop::SpawnItemDrop(this, Data.Slots[0].ItemType, GridToWorld(Pos.X, Pos.Y, Pos.Z) + Offset * BlockSize);
		}
		return;
	}

	// Containers.dropContents: sve iz svih polja ispada na mjestu bloka
	const float Jitter = BlockSize * 0.25f;
	for (const FInventorySlot& Slot : Data.Slots)
	{
		for (int32 i = 0; !Slot.IsEmpty() && i < Slot.Quantity; i++)
		{
			AItemDrop::SpawnItemDrop(this, Slot.ItemType, GridToWorld(Pos.X, Pos.Y, Pos.Z)
				+ FVector(FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter)));
		}
	}
}

void AVoxelWorld::PlayFurnaceCrackle(const FVector& WorldLocation)
{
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

	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	USoundBase* Sound = FurnaceCrackleSounds[FMath::RandHelper(FurnaceCrackleSounds.Num())];
	UGameplayStatics::PlaySoundAtLocation(this, Sound, WorldLocation, 1.0f, 1.0f, 0.0f,
		Registry ? Registry->GetBlockSoundAttenuation() : nullptr);
}
