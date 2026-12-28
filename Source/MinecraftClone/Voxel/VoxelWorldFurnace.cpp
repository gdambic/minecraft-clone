// Sadrzaj bloka (FBlockEntity) i pec po Minecraftu (Docs/PLAN_Furnace.md): sadrzaj po polozaju bloka,
// taljenje u tickovima od 1/20 s i voxel.furnacetest. Pravila su prepisana iz
// AbstractFurnaceBlockEntity (serverTick, canBurn, burn, setItem) i FuelValues.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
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

/**
 * voxel.furnacetest - provjeri pec ([FURNACE] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelFurnaceTestCmd(
	TEXT("voxel.furnacetest"),
	TEXT("Provjeri recept peci, postavljanje, taljenje, gorivo, pravila polja i ispadanje sadrzaja."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunFurnaceTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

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
		if (const FBlockDefinition* Def = Registry->GetBlockDefinition(Type))
		{
			SetBlockStateAt(Pos, Def->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("lit"),
				Data.Furnace.IsLit() ? TEXT("true") : TEXT("false")));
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

float AVoxelWorld::RunFurnaceTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	UInventoryComponent* Inventory = Player ? Player->GetInventoryComponent() : nullptr;
	if (!Player || !Registry || !Recipes || !Inventory)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[FURNACE] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[FURNACE] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto NameOf = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const auto ResultOf = [&](const TArray<EItemType>& Grid, int32 Size)
	{
		const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
		return Recipe ? FString::Printf(TEXT("%s x%d"), *NameOf(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("NEMA recepta"));
	};
	const EItemType None = EItemType::None;

	// 1. Recepti: prsten od osam kaldrmi, i s mijesanim kamenom; mijesane daske; baklja od drvenog ugljena
	{
		const EItemType C = EItemType::Cobblestone;
		const EItemType D = EItemType::CobbledDeepslate;
		const FString Plain = ResultOf({ C, C, C, C, None, C, C, C, C }, 3);
		const FString Mixed = ResultOf({ C, D, C, D, None, C, D, D, C }, 3);
		const FString Filled = ResultOf({ C, C, C, C, C, C, C, C, C }, 3);
		Check(Plain == TEXT("Furnace x1") && Mixed == TEXT("Furnace x1") && Filled != TEXT("Furnace x1"),
			FString::Printf(TEXT("recept peci: osam kaldrmi %s, mijesani kamen %s (Furnace x1), puna mreza %s (nije pec)"), *Plain, *Mixed, *Filled));

		const FString Pickaxe = ResultOf({ EItemType::OakPlanks, EItemType::BirchPlanks, EItemType::OakPlanks,
			None, EItemType::Stick, None, None, EItemType::Stick, None }, 3);
		const FString Table = ResultOf({ EItemType::OakPlanks, EItemType::BirchPlanks, EItemType::BirchPlanks, EItemType::OakPlanks }, 2);
		const FString Torch = ResultOf({ EItemType::Charcoal, None, EItemType::Stick, None }, 2);
		Check(Pickaxe == TEXT("WoodenPickaxe x1") && Table == TEXT("CraftingTable x1") && Torch == TEXT("Torch x4"),
			FString::Printf(TEXT("mijesanje materijala: krampa od dvije vrste dasaka %s, radni stol %s, baklja od drvenog ugljena %s"),
				*Pickaxe, *Table, *Torch));
	}

	// 2. Gorivo (FuelValues): koliko tickova sto gori
	{
		struct FFuelCase { EItemType Item; int32 Ticks; };
		const FFuelCase Cases[] = {
			{ EItemType::Coal, 1600 }, { EItemType::Charcoal, 1600 }, { EItemType::OakLog, 300 }, { EItemType::BirchLog, 300 },
			{ EItemType::OakPlanks, 300 }, { EItemType::BirchPlanks, 300 }, { EItemType::CraftingTable, 300 },
			{ EItemType::WoodenPickaxe, 200 }, { EItemType::WoodenAxe, 200 }, { EItemType::WoodenSword, 200 },
			{ EItemType::Stick, 100 }, { EItemType::OakSapling, 100 }, { EItemType::BirchSapling, 100 }, { EItemType::Wool, 100 },
			{ EItemType::Torch, 0 }, { EItemType::Cobblestone, 0 }, { EItemType::RawIron, 0 },
		};
		int32 Wrong = 0;
		FString Detail;
		for (const FFuelCase& Case : Cases)
		{
			if (GetFuelBurnTime(Case.Item) != Case.Ticks)
			{
				Wrong++;
				Detail += FString::Printf(TEXT(" %s=%d(%d)"), *NameOf(Case.Item), GetFuelBurnTime(Case.Item), Case.Ticks);
			}
		}
		Check(Wrong == 0, FString::Printf(TEXT("gorivo: provjereno %d predmeta, krivih %d (0)%s"), (int32)UE_ARRAY_COUNT(Cases), Wrong, *Detail));
	}

	// 3. Recepti taljenja
	{
		struct FSmeltCase { EItemType In; EItemType Out; };
		const FSmeltCase Cases[] = {
			{ EItemType::RawIron, EItemType::IronIngot }, { EItemType::RawCopper, EItemType::CopperIngot },
			{ EItemType::RawGold, EItemType::GoldIngot }, { EItemType::Cobblestone, EItemType::Stone },
			{ EItemType::CobbledDeepslate, EItemType::Deepslate }, { EItemType::OakLog, EItemType::Charcoal },
			{ EItemType::BirchLog, EItemType::Charcoal },
		};
		int32 Wrong = 0;
		FString Detail;
		for (const FSmeltCase& Case : Cases)
		{
			const FSmeltingRecipe* Recipe = Recipes->FindSmeltingRecipe(Case.In);
			if (!Recipe || Recipe->Result.ItemType != Case.Out || Recipe->Result.Count != 1 || Recipe->CookingTime != 200)
			{
				Wrong++;
				Detail += TEXT(" ") + NameOf(Case.In);
			}
		}
		Check(Wrong == 0 && !CanSmeltItem(EItemType::Dirt) && !CanSmeltItem(EItemType::Coal),
			FString::Printf(TEXT("recepti taljenja: provjereno %d, krivih %d (0)%s; zemlja i ugljen se ne tale"),
				(int32)UE_ARRAY_COUNT(Cases), Wrong, *Detail));
		Check(Registry->GetItemIconTexture(EItemType::Furnace) != nullptr && Registry->GetItemIconTexture(EItemType::Charcoal) != nullptr,
			FString::Printf(TEXT("ikone: pec %s, drveni ugljen %s"),
				Registry->GetItemIconTexture(EItemType::Furnace) ? TEXT("postoji") : TEXT("NEDOSTAJE"),
				Registry->GetItemIconTexture(EItemType::Charcoal) ? TEXT("postoji") : TEXT("NEDOSTAJE")));
	}

	// Poligon visoko nad igracem: pod 3x3 od kamena
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	TArray<FIntVector> Built;
	for (int32 DY = -1; DY <= 1; DY++)
	{
		for (int32 DX = -1; DX <= 1; DX++)
		{
			if (PlaceBlockAt(Base + FIntVector(DX, DY, 0), EBlockType::Stone))
			{
				Built.Add(Base + FIntVector(DX, DY, 0));
			}
		}
	}

	const FBlockDefinition* FurnaceDef = Registry->GetBlockDefinition(EBlockType::Furnace);
	const auto Describe = [&](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		const uint16 State = GetBlockStateAt(Pos);
		return StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type)
			+ (Def ? TEXT(" facing=") + Def->GetStatePropertyValue(State, TEXT("facing")) + TEXT(" lit=") + Def->GetStatePropertyValue(State, TEXT("lit")) : FString());
	};
	const auto InstanceFloat = [this](const FIntVector& Pos, EBlockType Type, int32 FloatIndex)
	{
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
		const FChunkInstanceSet* Set = Chunk ? Chunk->InstanceSets.Find(Type) : nullptr;
		const int32* Index = Set && Set->Component ? Set->GridToInstance.Find(Pos) : nullptr;
		return Index && Set->Component->PerInstanceSMCustomData.IsValidIndex(*Index * NumBlockCustomFloats + FloatIndex)
			? Set->Component->PerInstanceSMCustomData[*Index * NumBlockCustomFloats + FloatIndex] : -1.f;
	};

	// 4. Postavljanje: prednja stranica gleda prema igracu (suprotno od smjera pogleda)
	const FIntVector Pos = Base + FIntVector(0, 0, 1);
	const FIntVector Other = Base + FIntVector(1, 1, 1);
	const bool bPlaced = PlaceItemAt(Pos, EItemType::Furnace, FIntVector(0, 0, 1), FVector(0.9f, 0.1f, -0.4f));
	const bool bOtherPlaced = PlaceItemAt(Other, EItemType::Furnace, FIntVector(0, 0, 1), FVector(0.2f, -0.9f, -0.3f));
	const FString OtherDescription = Describe(Other);
	DestroyBlockAt(Other, /*bDropItems=*/false);
	Check(bPlaced && bOtherPlaced && FurnaceDef && Describe(Pos) == TEXT("Furnace facing=west lit=false")
		&& OtherDescription == TEXT("Furnace facing=south lit=false"),
		FString::Printf(TEXT("postavljanje: pogled na istok daje %s (facing=west), pogled na sjever daje %s (facing=south)"),
			*Describe(Pos), *OtherDescription));

	// 5. Kopanje: drvenom krampom 2.65 s i ostavlja drop, rukom 17.5 s bez dropa
	{
		const UBlockMiningComponent* Mining = Player->FindComponentByClass<UBlockMiningComponent>();
		bool bPickaxeHarvest = false;
		bool bHandHarvest = true;
		const float PickaxeTime = Mining ? Mining->GetBreakTime(Pos, EItemType::WoodenPickaxe, &bPickaxeHarvest) : -2.f;
		const float HandTime = Mining ? Mining->GetBreakTime(Pos, EItemType::None, &bHandHarvest) : -2.f;
		Check(FMath::IsNearlyEqual(PickaxeTime, 2.65f, 0.03f) && FMath::IsNearlyEqual(HandTime, 17.5f, 0.03f) && bPickaxeHarvest && !bHandHarvest,
			FString::Printf(TEXT("kopanje: drvena krampa %.2f s (2.65) %s, ruka %.2f s (17.5) %s"),
				PickaxeTime, bPickaxeHarvest ? TEXT("s dropom") : TEXT("BEZ dropa"), HandTime, bHandHarvest ? TEXT("S DROPOM") : TEXT("bez dropa")));
	}

	FBlockEntity* Data = GetFurnaceData(Pos);
	if (!Data || !FurnaceDef)
	{
		Check(false, TEXT("pec nema podatke - ostatak testa preskocen"));
		for (const FIntVector& Block : Built)
		{
			DestroyBlockAt(Block, /*bDropItems=*/false);
		}
		UE_LOG(LogVoxelBlocks, Log, TEXT("[FURNACE] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
		return 1.0f;
	}
	const auto Step = [&](int32 Ticks)
	{
		for (int32 i = 0; i < Ticks; i++)
		{
			StepFurnace(Pos, *Data);
		}
		FlushLightDirty();
	};
	const auto Fill = [&](EItemType Input, int32 InputCount, EItemType Fuel, int32 FuelCount, EItemType Result, int32 ResultCount)
	{
		Data->Slots[0] = FInventorySlot();
		Data->Slots[1] = FInventorySlot();
		Data->Slots[2] = FInventorySlot();
		if (InputCount > 0) { Data->Slots[0].ItemType = Input; Data->Slots[0].Quantity = InputCount; }
		if (FuelCount > 0) { Data->Slots[1].ItemType = Fuel; Data->Slots[1].Quantity = FuelCount; }
		if (ResultCount > 0) { Data->Slots[2].ItemType = Result; Data->Slots[2].Quantity = ResultCount; }
		ResetFurnaceCooking(Pos);
	};
	const FIntVector Front = Pos + FIntVector(-1, 0, 0);

	// 6. Tri sirova zeljeza i jedan ugljen: prvi tick pali vatru i trosi ugljen
	Fill(EItemType::RawIron, 3, EItemType::Coal, 1, None, 0);
	Step(1);
	Check(Data->Furnace.IsLit() && Data->Furnace.LitTimeRemaining == 1600 && Data->Slots[1].IsEmpty() && Data->Furnace.CookingTimer == 1
		&& Describe(Pos) == TEXT("Furnace facing=west lit=true") && GetBlockLightAt(Pos) == 13 && GetBlockLightAt(Front) == 12
		&& InstanceFloat(Pos, EBlockType::Furnace, VariantCustomFloat) == 1.f,
		FString::Printf(TEXT("paljenje: gori jos %d (1600), goriva u polju %d (0), napredak %d (1), %s, svjetlo peci %d (13) i ispred nje %d (12), izgled %.0f (1)"),
			Data->Furnace.LitTimeRemaining, Data->Slots[1].Quantity, Data->Furnace.CookingTimer, *Describe(Pos), GetBlockLightAt(Pos), GetBlockLightAt(Front),
			InstanceFloat(Pos, EBlockType::Furnace, VariantCustomFloat)));

	// Pec gleda na zapad, pa je njezina prednja stranica (-Y u prostoru instance) okrenuta celiji s razinom 12
	const float LitFrontFace = InstanceFloat(Pos, EBlockType::Furnace, 3 + 4);   // -Y u prostoru instance = prednja stranica
	Check(FMath::IsNearlyEqual(LitFrontFace, 1.5f * 0.8f / (4.f - 3.f * 0.8f), 0.001f),
		FString::Printf(TEXT("prednja stranica peci nosi svjetlinu celije ispred sebe: %.4f (0.7500, razina 12)"), LitFrontFace));

	// Dim i plamen: po jedna cestica svake vrste na prednjoj (zapadnoj) stranici, do 6 piksela iznad dna celije
	{
		const int32 FlamesBefore = BlockParticles[0].Num();
		const int32 SmokeBefore = BlockParticles[1].Num();
		const bool bAnimated = AnimateBlock(Pos);
		const int32 NewFlames = BlockParticles[0].Num() - FlamesBefore;
		const int32 NewSmoke = BlockParticles[1].Num() - SmokeBefore;
		const FVector Where = NewSmoke == 1 ? BlockParticles[1].Last().Position : FVector::ZeroVector;
		const bool bPlace = FMath::IsNearlyEqual(Where.X, Pos.X - 0.52, 0.001) && FMath::Abs(Where.Y - Pos.Y) <= 0.3001
			&& Where.Z >= Pos.Z - 0.5001 && Where.Z <= Pos.Z - 0.5 + 0.3751;
		Check(bAnimated && NewFlames == 1 && NewSmoke == 1 && bPlace,
			FString::Printf(TEXT("cestice dok gori: plamena %d (1), dima %d (1), dim na X %.2f (%.2f), Y %+.2f od sredine (do 0.30), %.2f iznad dna (0 do 0.375)"),
				NewFlames, NewSmoke, Where.X, Pos.X - 0.52, Where.Y - Pos.Y, Where.Z - (Pos.Z - 0.5)));
		BlockParticles[0].SetNum(FlamesBefore);
		BlockParticles[1].SetNum(SmokeBefore);
	}

	Step(198);
	const int32 TimerBefore = Data->Furnace.CookingTimer;
	const int32 ResultBefore = Data->Slots[2].Quantity;
	Step(1);
	Check(TimerBefore == 199 && ResultBefore == 0 && Data->Furnace.CookingTimer == 0 && Data->Slots[2].ItemType == EItemType::IronIngot
		&& Data->Slots[2].Quantity == 1 && Data->Slots[0].Quantity == 2,
		FString::Printf(TEXT("jedno taljenje: nakon 199 tickova napredak %d i rezultata %d, nakon 200. ticka (10 s) %s x%d, na ulazu ostalo %d (2)"),
			TimerBefore, ResultBefore, *NameOf(Data->Slots[2].ItemType), Data->Slots[2].Quantity, Data->Slots[0].Quantity));

	Step(400);
	Check(Data->Slots[2].Quantity == 3 && Data->Slots[0].IsEmpty() && Data->Furnace.IsLit() && Data->Furnace.LitTimeRemaining == 1001 && Data->Furnace.CookingTimer == 0,
		FString::Printf(TEXT("nakon 600 tickova (30 s): poluga %d (3), ulaz %s, vatra jos gori %d tickova (1001)"),
			Data->Slots[2].Quantity, Data->Slots[0].IsEmpty() ? TEXT("prazan") : TEXT("NIJE prazan"), Data->Furnace.LitTimeRemaining));

	// Upaljeno gorivo dogorijeva i bez ulaza; kad dogori, pec se gasi
	Step(1000);
	const bool bLitAt1600 = Data->Furnace.IsLit();
	Step(1);
	const bool bAnimatedUnlit = AnimateBlock(Pos);
	Check(bLitAt1600 && !Data->Furnace.IsLit() && Describe(Pos) == TEXT("Furnace facing=west lit=false") && GetBlockLightAt(Pos) == 0
		&& GetBlockLightAt(Front) == 0 && InstanceFloat(Pos, EBlockType::Furnace, VariantCustomFloat) == 0.f && !bAnimatedUnlit,
		FString::Printf(TEXT("dogorijevanje: u 1600. ticku %s, u 1601. %s, %s, svjetlo %d i %d (0 i 0), izgled %.0f (0)"),
			bLitAt1600 ? TEXT("gori") : TEXT("NE gori"), Data->Furnace.IsLit() ? TEXT("GORI") : TEXT("ugasena"), *Describe(Pos),
			GetBlockLightAt(Pos), GetBlockLightAt(Front), InstanceFloat(Pos, EBlockType::Furnace, VariantCustomFloat)));

	// 7. Jedan ugljen istali tocno osam predmeta
	Fill(EItemType::RawCopper, 10, EItemType::Coal, 1, None, 0);
	Step(1601);
	Check(Data->Slots[2].ItemType == EItemType::CopperIngot && Data->Slots[2].Quantity == 8 && Data->Slots[0].Quantity == 2 && !Data->Furnace.IsLit(),
		FString::Printf(TEXT("jedan ugljen: istaljeno %d (8), na ulazu ostalo %d (2), vatra %s"),
			Data->Slots[2].Quantity, Data->Slots[0].Quantity, Data->Furnace.IsLit() ? TEXT("GORI") : TEXT("ugasena")));

	// 8. Gorivo se ne pali bez icega za taljenje, ni kad se ulaz ne moze taliti
	Fill(None, 0, EItemType::Coal, 2, None, 0);
	Step(20);
	const bool bIdleEmpty = !Data->Furnace.IsLit() && Data->Slots[1].Quantity == 2;
	Fill(EItemType::Dirt, 1, EItemType::Coal, 2, None, 0);
	Step(20);
	const bool bIdleUnsmeltable = !Data->Furnace.IsLit() && Data->Slots[1].Quantity == 2 && Data->Slots[0].Quantity == 1;
	Check(bIdleEmpty && bIdleUnsmeltable,
		FString::Printf(TEXT("gorivo se ne trosi uprazno: prazan ulaz %s, zemlja na ulazu %s"),
			bIdleEmpty ? TEXT("ne pali") : TEXT("PALI"), bIdleUnsmeltable ? TEXT("ne pali") : TEXT("PALI")));

	// 9. Puno polje rezultata ili druga vrsta predmeta u njemu zaustavlja pec
	Fill(EItemType::RawIron, 1, EItemType::Coal, 2, EItemType::IronIngot, 64);
	Step(20);
	const bool bFullStops = !Data->Furnace.IsLit() && Data->Slots[1].Quantity == 2;
	Fill(EItemType::RawIron, 1, EItemType::Coal, 2, EItemType::CopperIngot, 1);
	Step(20);
	const bool bOtherStops = !Data->Furnace.IsLit() && Data->Slots[1].Quantity == 2;
	Check(bFullStops && bOtherStops,
		FString::Printf(TEXT("polje rezultata: puno (64) %s, druga vrsta %s"),
			bFullStops ? TEXT("zaustavlja") : TEXT("NE zaustavlja"), bOtherStops ? TEXT("zaustavlja") : TEXT("NE zaustavlja")));

	// 10. Stap gori 100 tickova: taljenje stane na pola, napredak se vraca po dva, a novo gorivo nastavlja odande
	Fill(EItemType::RawGold, 1, EItemType::Stick, 1, None, 0);
	Step(100);
	const int32 TimerAt100 = Data->Furnace.CookingTimer;
	Step(1);
	const int32 TimerAt101 = Data->Furnace.CookingTimer;
	Step(9);
	const int32 TimerAt110 = Data->Furnace.CookingTimer;
	Data->Slots[1].ItemType = EItemType::Coal;
	Data->Slots[1].Quantity = 1;
	Step(1);
	Check(TimerAt100 == 100 && TimerAt101 == 98 && TimerAt110 == 80 && Data->Furnace.CookingTimer == 81 && Data->Furnace.IsLit(),
		FString::Printf(TEXT("gorivo nestane usred taljenja: napredak %d (100), pa %d (98), pa %d (80); s novim gorivom %d (81)"),
			TimerAt100, TimerAt101, TimerAt110, Data->Furnace.CookingTimer));

	// 11. Pravila polja kroz igracev inventar (prozor peci otvoren)
	{
		TArray<FInventorySlot> Saved = Inventory->GetAllSlots();
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, None, 0);
		}
		Inventory->OpenFurnace(this, Pos);
		const int32 InputIndex = UInventoryComponent::FurnaceInputIndex;
		const int32 FuelIndex = UInventoryComponent::FurnaceFuelIndex;
		const int32 ResultIndex = UInventoryComponent::FurnaceResultIndex;

		// Uzimanje predmeta s ulaza vraca napredak na nulu, i kad se isti predmet vrati
		const bool bPicked = Inventory->PickUpItem(InputIndex);
		const int32 TimerAfterPick = Data->Furnace.CookingTimer;
		const bool bReturned = Inventory->PlaceItem(InputIndex);
		Check(bPicked && bReturned && TimerAfterPick == 0 && Data->Furnace.CookingTimer == 0 && Data->Slots[0].ItemType == EItemType::RawGold,
			FString::Printf(TEXT("uzimanje predmeta s ulaza: napredak %d (0), nakon vracanja %d (0)"), TimerAfterPick, Data->Furnace.CookingTimer));

		// Zemlja ne ide u gorivo ni u rezultat; ugljen ide u gorivo
		Data->Slots[1] = FInventorySlot();
		Inventory->SetSlot(0, EItemType::Dirt, 5);
		Inventory->PickUpItem(0);
		const bool bDirtAsFuel = Inventory->PlaceItem(FuelIndex);
		const bool bDirtAsResult = Inventory->PlaceItem(ResultIndex);
		const bool bDirtOneAsFuel = Inventory->PlaceOne(FuelIndex);
		Inventory->PlaceItem(0);
		Inventory->SetSlot(1, EItemType::Coal, 3);
		Inventory->PickUpItem(1);
		const bool bCoalAsFuel = Inventory->PlaceItem(FuelIndex);
		Check(!bDirtAsFuel && !bDirtAsResult && !bDirtOneAsFuel && bCoalAsFuel && Data->Slots[1].ItemType == EItemType::Coal && Data->Slots[1].Quantity == 3,
			FString::Printf(TEXT("polja: zemlja u gorivo %s, zemlja u rezultat %s, ugljen u gorivo %s"),
				bDirtAsFuel || bDirtOneAsFuel ? TEXT("PRIMLJENA") : TEXT("odbijena"), bDirtAsResult ? TEXT("PRIMLJENA") : TEXT("odbijena"),
				bCoalAsFuel ? TEXT("primljen") : TEXT("ODBIJEN")));

		// Shift+klik iz inventara: ruda na ulaz (ne ako je ondje druga vrsta), gorivo u gorivo, ostalo izmedu inventara i trake
		Inventory->SetSlot(2, EItemType::RawIron, 4);
		const bool bBlocked = Inventory->QuickMove(2);
		Data->Slots[0] = FInventorySlot();
		const bool bToInput = Inventory->QuickMove(2);
		const bool bInputOk = Data->Slots[0].ItemType == EItemType::RawIron && Data->Slots[0].Quantity == 4 && Inventory->GetSlot(2).IsEmpty();
		Inventory->SetSlot(3, EItemType::Stick, 2);
		const bool bStickBlocked = Inventory->QuickMove(3);   // u gorivu je ugljen
		Inventory->SetSlot(4, EItemType::Coal, 2);
		const bool bToFuel = Inventory->QuickMove(4);
		const bool bFuelOk = Data->Slots[1].Quantity == 5 && Inventory->GetSlot(4).IsEmpty();
		Inventory->SetSlot(5, EItemType::OakLog, 2);
		const bool bLogBlocked = Inventory->QuickMove(5);     // deblo se tali, a na ulazu je zeljezo: ne ide u gorivo
		const bool bDirtMoved = Inventory->QuickMove(0);
		const bool bDirtInHotbar = Inventory->GetItemCount(EItemType::Dirt) == 5 && Inventory->GetSlot(0).IsEmpty();
		Check(!bBlocked && bToInput && bInputOk && !bStickBlocked && bToFuel && bFuelOk && !bLogBlocked && bDirtMoved && bDirtInHotbar,
			FString::Printf(TEXT("Shift+klik: ruda na zauzet ulaz %s, na prazan %s, stap uz ugljen %s, ugljen u gorivo %s (%d, ocekivano 5), deblo uz zeljezo %s, zemlja u traku %s"),
				bBlocked ? TEXT("PREMJESTENA") : TEXT("ostaje"), bToInput && bInputOk ? TEXT("premjestena") : TEXT("NIJE"),
				bStickBlocked ? TEXT("PREMJESTEN") : TEXT("ostaje"), bToFuel ? TEXT("premjesten") : TEXT("NIJE"), Data->Slots[1].Quantity,
				bLogBlocked ? TEXT("PREMJESTENO") : TEXT("ostaje"), bDirtMoved && bDirtInHotbar ? TEXT("premjestena") : TEXT("NIJE")));

		// Rezultat: Shift+klik ga salje u inventar; klik rukom s istim predmetom ga uzima u ruku
		Data->Slots[2].ItemType = EItemType::IronIngot;
		Data->Slots[2].Quantity = 5;
		const bool bResultMoved = Inventory->QuickMove(ResultIndex);
		const int32 IngotsInInventory = Inventory->GetItemCount(EItemType::IronIngot);
		Data->Slots[2].ItemType = EItemType::IronIngot;
		Data->Slots[2].Quantity = 2;
		const int32 IngotSlot = Inventory->FindSlotWithItem(EItemType::IronIngot);
		Inventory->PickUpItem(IngotSlot);
		const bool bTopUp = Inventory->PlaceItem(ResultIndex);
		const int32 HeldAfter = Inventory->GetHeldItem().Quantity;
		Inventory->PlaceItem(IngotSlot);
		Check(bResultMoved && IngotsInInventory == 5 && bTopUp && HeldAfter == 7 && Data->Slots[2].IsEmpty(),
			FString::Printf(TEXT("polje rezultata: Shift+klik premjestio %d (5) u inventar; klik s polugama u ruci daje %d u ruci (7)"),
				IngotsInInventory, HeldAfter));

		Inventory->CloseFurnace();
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
		}
		Check(!Inventory->IsValidSlotIndex(UInventoryComponent::FurnaceInputIndex),
			FString::Printf(TEXT("zatvoren prozor: polja peci %s"), Inventory->IsValidSlotIndex(UInventoryComponent::FurnaceInputIndex) ? TEXT("JOS VRIJEDE") : TEXT("vise ne vrijede")));
	}

	// 12. Chunk s peci izlazi iz memorije i vraca se: pec miruje, pa nastavlja gdje je stala
	{
		Step(50);
		const FBlockEntity Snapshot = *Data;
		const FIntPoint FurnaceChunk = GridToChunk(Pos);
		UnloadChunk(FurnaceChunk);
		const int32 SteppedWhileUnloaded = StepLoadedFurnaces();
		const bool bFrozen = BlockEntities.Contains(Pos) && BlockEntities[Pos].Furnace.CookingTimer == Snapshot.Furnace.CookingTimer
			&& BlockEntities[Pos].Furnace.LitTimeRemaining == Snapshot.Furnace.LitTimeRemaining && GetFurnaceData(Pos) == nullptr;
		ApplyChunkVisuals(LoadChunkData(FurnaceChunk));
		FlushLightDirty();
		Data = GetFurnaceData(Pos);
		const bool bSame = Data && Data->Furnace.CookingTimer == Snapshot.Furnace.CookingTimer && Data->Furnace.LitTimeRemaining == Snapshot.Furnace.LitTimeRemaining
			&& Data->Slots[0].Quantity == Snapshot.Slots[0].Quantity && Data->Slots[1].Quantity == Snapshot.Slots[1].Quantity;
		const FString After = Describe(Pos);
		const int32 LightAfter = GetBlockLightAt(Pos);
		if (Data)
		{
			Step(1);
		}
		Check(Snapshot.Furnace.IsLit() && Snapshot.Furnace.CookingTimer == 50 && SteppedWhileUnloaded == 0 && bFrozen && bSame
			&& After == TEXT("Furnace facing=west lit=true") && LightAfter == 13 && Data && Data->Furnace.CookingTimer == 51,
			FString::Printf(TEXT("chunk izvan memorije: izracunato peci %d (0), podaci %s; nakon povratka %s, svjetlo %d (13), napredak %d pa %d (50 pa 51)"),
				SteppedWhileUnloaded, bFrozen && bSame ? TEXT("sacuvani") : TEXT("PROMIJENJENI"), *After, LightAfter,
				Snapshot.Furnace.CookingTimer, Data ? Data->Furnace.CookingTimer : -1));
	}

	// 13. Razbijena pec ispusti sebe i sve iz sva tri polja; svjetlo nestaje
	if (Data)
	{
		Data->Slots[2].ItemType = EItemType::IronIngot;
		Data->Slots[2].Quantity = 2;
		const int32 Expected = 1 + Data->Slots[0].Quantity + Data->Slots[1].Quantity + Data->Slots[2].Quantity;
		TSet<AItemDrop*> Before;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Before.Add(*It);
		}
		DestroyBlockAt(Pos, /*bDropItems=*/true);
		FlushLightDirty();
		int32 Dropped = 0;
		int32 FurnaceDrops = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Before.Contains(*It))
			{
				Dropped++;
				FurnaceDrops += It->ItemType == EItemType::Furnace ? 1 : 0;
				It->Destroy();   // da ne padnu igracu u inventar
			}
		}
		Check(Dropped == Expected && FurnaceDrops == 1 && !BlockEntities.Contains(Pos) && GetBlockTypeAt(Pos) == EBlockType::Air
			&& GetBlockLightAt(Pos) == 0 && GetBlockLightAt(Front) == 0,
			FString::Printf(TEXT("razbijanje: ispalo predmeta %d (%d), od toga peci %d (1); podaci %s, svjetlo %d (0)"),
				Dropped, Expected, FurnaceDrops, BlockEntities.Contains(Pos) ? TEXT("OSTALI") : TEXT("obrisani"), GetBlockLightAt(Pos)));
	}

	// 14. Izlozba kod spawna: jedna pec, okrenuta prema jugu (prema mjestu na kojem igrac pocinje)
	{
		int32 Count = 0;
		FString Facing;
		if (const FVoxelChunk* Showcase = FindChunk(FIntPoint::ZeroValue))
		{
			for (int32 Index = 0; Index < Showcase->Blocks.Num(); Index++)
			{
				if (Showcase->Blocks[Index] == EBlockType::Furnace && Showcase->States.IsValidIndex(Index))
				{
					Count++;
					Facing = FurnaceDef->GetStatePropertyValue(Showcase->States[Index], TEXT("facing"));
				}
			}
		}
		Check(Count == 1 && Facing == TEXT("south"), FString::Printf(TEXT("izlozba: peci %d (1), gleda na %s (south)"), Count, *Facing));
	}

	for (const FIntVector& Block : Built)
	{
		DestroyBlockAt(Block, /*bDropItems=*/false);
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[FURNACE] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
