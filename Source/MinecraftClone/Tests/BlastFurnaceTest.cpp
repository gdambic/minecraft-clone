// voxel.blasttest: visoka pec i dimilica (Docs/PLAN_AllBlocks.md, dio 7b) i plijen svinje i ovce iz Minecraftovih tablica
// ([BLAST] u logu). Pravila su u VoxelWorldFurnace.cpp (vrsta recepta po bloku, gorivo upola krace),
// VoxelWorldParticles.cpp (dim i zvuk) i CreatureBase.cpp (tablica stvorenja pri smrti). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"
#include "ItemRenderCache.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "FurnaceMenu.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "MobBase.h"
#include "Pig.h"
#include "Sheep.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FBlastFurnaceTest : public FVoxelTest
{
public:
	FBlastFurnaceTest() : FVoxelTest(TEXT("[BLAST]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FBlastFurnaceTest> GBlastFurnaceTestCommand(
	TEXT("voxel.blasttest"),
	TEXT("Provjeri visoku pec i dimilicu (recepti po vrsti, gorivo, cestice) i plijen svinje i ovce."));

float FBlastFurnaceTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	UInventoryComponent* Inventory = Player.IsValid() ? Player->GetInventoryComponent() : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Inventory)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto NameOf = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const EItemType None = EItemType::None;

	// 1. Podaci: obje su pec s tri polja i prozorom peci, svaka sa svojom vrstom recepata; predmeti i ikone
	{
		const FBlockDefinition* Blast = Registry->GetBlockDefinition(EBlockType::BlastFurnace);
		const FBlockDefinition* Smoker = Registry->GetBlockDefinition(EBlockType::Smoker);
		const FBlockDefinition* Furnace = Registry->GetBlockDefinition(EBlockType::Furnace);
		const auto Describe = [](const FBlockDefinition* Def)
		{
			return Def ? FString::Printf(TEXT("ponasanje %d, polja %d, recepti %d, puna kocka %d"), (int32)Def->Behavior,
				Def->ContainerSize, (int32)Def->FurnaceRecipeType, Def->bFullCube ? 1 : 0) : FString(TEXT("NEMA"));
		};
		const auto IsFurnace = [](const FBlockDefinition* Def, ECookingRecipeType Type)
		{
			return Def && Def->Behavior == EBlockBehavior::Furnace && Def->ContainerSize == 3
				&& Def->FurnaceRecipeType == Type && Def->bFullCube;
		};
		Check(IsFurnace(Blast, ECookingRecipeType::Blasting) && IsFurnace(Smoker, ECookingRecipeType::Smoking) && IsFurnace(Furnace, ECookingRecipeType::Smelting),
			FString::Printf(TEXT("podaci: visoka pec %s; dimilica %s; pec %s"), *Describe(Blast), *Describe(Smoker), *Describe(Furnace)));

		const EItemType Icons[] = { EItemType::BlastFurnace, EItemType::Smoker, EItemType::Porkchop, EItemType::CookedPorkchop,
			EItemType::Mutton, EItemType::CookedMutton };
		FString Missing;
		for (const EItemType Item : Icons)
		{
			if (!UItemRenderCache::Get(World)->GetItemIconTexture(Item))
			{
				Missing += TEXT(" ") + NameOf(Item);
			}
		}
		Check(Missing.IsEmpty(), FString::Printf(TEXT("ikone predmeta: bez ikone%s"), Missing.IsEmpty() ? TEXT(" nijedan") : *Missing));
	}

	// 2. Recepti izrade: visoka pec od pet zeljeznih poluga, peci i tri glatka kamena; dimilica od cetiri debla i peci
	{
		const auto ResultOf = [&](const TArray<EItemType>& Grid)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, 3);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *NameOf(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("NEMA recepta"));
		};
		const EItemType I = EItemType::IronIngot;
		const EItemType F = EItemType::Furnace;
		const EItemType S = EItemType::SmoothStone;
		const FString Blast = ResultOf({ I, I, I, I, F, I, S, S, S });
		const FString Smoker = ResultOf({ None, EItemType::OakLog, None, EItemType::BirchLog, F, EItemType::StrippedOakLog, None, EItemType::OakLog, None });
		const FString NoFurnace = ResultOf({ None, EItemType::OakLog, None, EItemType::OakLog, None, EItemType::OakLog, None, EItemType::OakLog, None });
		Check(Blast == TEXT("BlastFurnace x1") && Smoker == TEXT("Smoker x1") && NoFurnace != TEXT("Smoker x1"),
			FString::Printf(TEXT("recepti: visoka pec %s (BlastFurnace x1), dimilica od mijesanih debala %s (Smoker x1), debla bez peci %s"),
				*Blast, *Smoker, *NoFurnace));
	}

	// 3. Recepti taljenja po vrsti: visoka pec rude, dimilica hranu, oboje upola krace od peci
	{
		struct FCase { EItemType In; ECookingRecipeType Type; EItemType Out; int32 Time; };
		const FCase Cases[] = {
			{ EItemType::RawIron, ECookingRecipeType::Blasting, EItemType::IronIngot, 100 },
			{ EItemType::RawCopper, ECookingRecipeType::Blasting, EItemType::CopperIngot, 100 },
			{ EItemType::RawGold, ECookingRecipeType::Blasting, EItemType::GoldIngot, 100 },
			{ EItemType::RawTin, ECookingRecipeType::Blasting, EItemType::TinIngot, 100 },
			{ EItemType::Porkchop, ECookingRecipeType::Smoking, EItemType::CookedPorkchop, 100 },
			{ EItemType::Mutton, ECookingRecipeType::Smoking, EItemType::CookedMutton, 100 },
			{ EItemType::Porkchop, ECookingRecipeType::Smelting, EItemType::CookedPorkchop, 200 },
			{ EItemType::Mutton, ECookingRecipeType::Smelting, EItemType::CookedMutton, 200 },
			{ EItemType::RawIron, ECookingRecipeType::Smelting, EItemType::IronIngot, 200 },
			{ EItemType::Porkchop, ECookingRecipeType::Blasting, None, 0 },
			{ EItemType::RawIron, ECookingRecipeType::Smoking, None, 0 },
			{ EItemType::Cobblestone, ECookingRecipeType::Blasting, None, 0 },
			{ EItemType::OakLog, ECookingRecipeType::Smoking, None, 0 },
		};
		int32 Wrong = 0;
		FString Detail;
		for (const FCase& Case : Cases)
		{
			const FSmeltingRecipe* Recipe = Recipes->FindSmeltingRecipe(Case.In, Case.Type);
			const bool bOk = Case.Out == None ? Recipe == nullptr
				: Recipe && Recipe->Result.ItemType == Case.Out && Recipe->Result.Count == 1 && Recipe->CookingTime == Case.Time;
			if (!bOk)
			{
				Wrong++;
				Detail += FString::Printf(TEXT(" %s/%d"), *NameOf(Case.In), (int32)Case.Type);
			}
		}
		int32 Counts[3] = {};
		for (const FSmeltingRecipe& Recipe : Recipes->GetSmeltingRecipes())
		{
			Counts[(int32)Recipe.Type]++;
		}
		// Visoka pec: sirovo zeljezo, bakar i zlato, od koraka 8 zeljezni alati u grumen, od dijela 9b bakreni alati u grumen,
		// od luka (Docs/PLAN_Bow.md) sirovi kositar
		Check(Wrong == 0 && Counts[1] == 6 && Counts[2] == 2,
			FString::Printf(TEXT("recepti taljenja po vrsti: provjereno %d, krivih %d (0)%s; recepata pec %d, visoka pec %d (6), dimilica %d (2)"),
				(int32)UE_ARRAY_COUNT(Cases), Wrong, *Detail, Counts[0], Counts[1], Counts[2]));
	}

	// Poligon visoko nad igracem: pod 3x3 od kamena
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	TArray<FIntVector> Built;
	for (int32 DY = -1; DY <= 1; DY++)
	{
		for (int32 DX = -1; DX <= 1; DX++)
		{
			if (World->PlaceBlockAt(Base + FIntVector(DX, DY, 0), EBlockType::Stone))
			{
				Built.Add(Base + FIntVector(DX, DY, 0));
			}
		}
	}
	const auto Describe = [&](const FIntVector& Pos)
	{
		const EBlockType Type = World->GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		const uint16 State = World->GetBlockStateAt(Pos);
		return StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type)
			+ (Def ? TEXT(" facing=") + Def->GetValueName(State, BSP::Facing) + TEXT(" lit=") + Def->GetValueName(State, BSP::Lit) : FString());
	};

	// 4. Postavljanje (prednja stranica prema igracu) i kopanje: krampom ispusta sebe, rukom nista
	const FIntVector BlastPos = Base + FIntVector(0, 0, 1);
	const FIntVector SmokerPos = Base + FIntVector(1, 1, 1);
	{
		const bool bBlast = World->PlaceItemAt(BlastPos, EItemType::BlastFurnace, FIntVector(0, 0, 1), FVector(0.9f, 0.1f, -0.4f));
		const bool bSmoker = World->PlaceItemAt(SmokerPos, EItemType::Smoker, FIntVector(0, 0, 1), FVector(0.2f, -0.9f, -0.3f));
		// Tablica plijena daje blok; bez krampe se blok razbije bez dropa (requiresTool, pravilo kopanja)
		TArray<FLootDrop> Pickaxe;
		World->GetBlockDrops(EBlockType::BlastFurnace, World->GetBlockStateAt(BlastPos), EItemType::WoodenPickaxe, Pickaxe);
		const UBlockMiningComponent* Mining = Player->FindComponentByClass<UBlockMiningComponent>();
		bool bPickaxeHarvest = false;
		bool bHandHarvest = true;
		const float PickaxeTime = Mining ? Mining->GetBreakTime(SmokerPos, EItemType::WoodenPickaxe, &bPickaxeHarvest) : -2.f;
		const float HandTime = Mining ? Mining->GetBreakTime(SmokerPos, EItemType::None, &bHandHarvest) : -2.f;
		const bool bDrops = Pickaxe.Num() == 1 && Pickaxe[0].Item == EItemType::BlastFurnace && Pickaxe[0].Count == 1;
		Check(bBlast && bSmoker && Describe(BlastPos) == TEXT("BlastFurnace facing=west lit=false")
			&& Describe(SmokerPos) == TEXT("Smoker facing=south lit=false") && bDrops && bPickaxeHarvest && !bHandHarvest
			&& FMath::IsNearlyEqual(PickaxeTime, 2.65f, 0.03f) && FMath::IsNearlyEqual(HandTime, 17.5f, 0.03f),
			FString::Printf(TEXT("postavljanje: %s (facing=west), %s (facing=south); plijen visoke peci %s; dimilica drvenom krampom %.2f s (2.65) %s, rukom %.2f s (17.5) %s"),
				*Describe(BlastPos), *Describe(SmokerPos), Pickaxe.Num() ? *NameOf(Pickaxe[0].Item) : TEXT("nista"),
				PickaxeTime, bPickaxeHarvest ? TEXT("s dropom") : TEXT("BEZ dropa"), HandTime, bHandHarvest ? TEXT("S DROPOM") : TEXT("bez dropa")));
	}

	FFurnaceBlockEntity* Blast = World->GetFurnaceData(BlastPos);
	FFurnaceBlockEntity* Smoker = World->GetFurnaceData(SmokerPos);
	if (!Blast || !Smoker)
	{
		Check(false, TEXT("visoka pec ili dimilica nema podatke - ostatak testa preskocen"));
		World->DestroyBlockAt(BlastPos, false);
		World->DestroyBlockAt(SmokerPos, false);
		for (const FIntVector& Block : Built)
		{
			World->DestroyBlockAt(Block, false);
		}
		Finish();
		return 1.0f;
	}
	const auto Step = [&](const FIntVector& Pos, FFurnaceBlockEntity& Data, int32 Ticks)
	{
		for (int32 i = 0; i < Ticks; i++)
		{
			Data.Tick(*World, Pos);
		}
		World->FlushLightDirty();
	};
	const auto Fill = [&](const FIntVector& Pos, FFurnaceBlockEntity& Data, EItemType Input, int32 InputCount, EItemType Fuel, int32 FuelCount)
	{
		for (FInventorySlot& Slot : Data.Slots)
		{
			Slot = FInventorySlot();
		}
		Data.LitTimeRemaining = 0;
		Data.LitTotalTime = 0;
		Data.CookingTimer = 0;
		Data.CookingTotalTime = FFurnaceBlockEntity::DefaultCookingTime;
		if (InputCount > 0) { Data.Slots[0].ItemType = Input; Data.Slots[0].Quantity = InputCount; }
		if (FuelCount > 0) { Data.Slots[1].ItemType = Fuel; Data.Slots[1].Quantity = FuelCount; }
		Data.ResetCooking(*World, Pos);
	};

	// 5. Visoka pec: ugljen gori 800 tickova, jedno zeljezo 100 tickova, svjetlo 13 dok gori
	Fill(BlastPos, *Blast, EItemType::RawIron, 3, EItemType::Coal, 1);
	Step(BlastPos, *Blast, 1);
	const int32 LitAfterFirst = Blast->LitTimeRemaining;
	const FString LitState = Describe(BlastPos);
	const int32 LitLight = World->GetBlockLightAt(BlastPos);
	Step(BlastPos, *Blast, 98);
	const int32 BeforeIngot = Blast->Slots[2].Quantity;
	Step(BlastPos, *Blast, 1);
	Check(LitAfterFirst == 800 && Blast->LitTotalTime == 800 && Blast->Slots[1].IsEmpty() && LitState == TEXT("BlastFurnace facing=west lit=true")
		&& LitLight == 13 && BeforeIngot == 0 && Blast->Slots[2].ItemType == EItemType::IronIngot && Blast->Slots[2].Quantity == 1,
		FString::Printf(TEXT("visoka pec: ugljen gori %d tickova (800), %s, svjetlo %d (13); nakon 99 tickova poluga %d (0), nakon 100 %s x%d (1)"),
			LitAfterFirst, *LitState, LitLight, BeforeIngot, *NameOf(Blast->Slots[2].ItemType), Blast->Slots[2].Quantity));

	// Jedan ugljen i u visokoj peci istali osam predmeta (pola trajanja, pola vremena po predmetu)
	Fill(BlastPos, *Blast, EItemType::RawCopper, 10, EItemType::Coal, 1);
	Step(BlastPos, *Blast, 801);
	Check(Blast->Slots[2].ItemType == EItemType::CopperIngot && Blast->Slots[2].Quantity == 8 && Blast->Slots[0].Quantity == 2 && !Blast->IsLit()
		&& Describe(BlastPos) == TEXT("BlastFurnace facing=west lit=false"),
		FString::Printf(TEXT("jedan ugljen u visokoj peci: %s x%d (8), na ulazu ostalo %d (2), %s"),
			*NameOf(Blast->Slots[2].ItemType), Blast->Slots[2].Quantity, Blast->Slots[0].Quantity, *Describe(BlastPos)));

	// Visoka pec ne pece meso: gorivo se ne pali
	Fill(BlastPos, *Blast, EItemType::Porkchop, 3, EItemType::Coal, 1);
	Step(BlastPos, *Blast, 5);
	Check(!Blast->IsLit() && Blast->Slots[1].Quantity == 1 && Blast->CookingTimer == 0 && Blast->Slots[2].IsEmpty(),
		FString::Printf(TEXT("visoka pec i svinjetina: vatra %s, ugljena %d (1), napredak %d (0)"),
			Blast->IsLit() ? TEXT("GORI") : TEXT("ne gori"), Blast->Slots[1].Quantity, Blast->CookingTimer));

	// 6. Dimilica: stap gori 50 tickova (100 / 2), pa se napredak bez vatre vraca po dva; svinjetina se pece 100 tickova
	Fill(SmokerPos, *Smoker, EItemType::Porkchop, 2, EItemType::Stick, 1);
	Step(SmokerPos, *Smoker, 1);
	const int32 StickBurn = Smoker->LitTimeRemaining;
	Step(SmokerPos, *Smoker, 49);
	const int32 TimerAt50 = Smoker->CookingTimer;
	Step(SmokerPos, *Smoker, 1);
	const bool bStickOut = !Smoker->IsLit();
	const int32 TimerAt51 = Smoker->CookingTimer;
	Fill(SmokerPos, *Smoker, EItemType::Porkchop, 2, EItemType::Coal, 1);
	Step(SmokerPos, *Smoker, 100);
	Check(StickBurn == 50 && TimerAt50 == 50 && bStickOut && TimerAt51 == 48 && Smoker->Slots[2].ItemType == EItemType::CookedPorkchop
		&& Smoker->Slots[2].Quantity == 1 && Smoker->Slots[0].Quantity == 1 && World->GetBlockLightAt(SmokerPos) == 13,
		FString::Printf(TEXT("dimilica: stap gori %d (50), napredak %d (50), u 51. ticku vatra %s i napredak %d (48); ugljenom nakon 100 tickova %s x%d (CookedPorkchop x1), svjetlo %d (13)"),
			StickBurn, TimerAt50, bStickOut ? TEXT("ugasena") : TEXT("GORI"), TimerAt51, *NameOf(Smoker->Slots[2].ItemType), Smoker->Slots[2].Quantity,
			World->GetBlockLightAt(SmokerPos)));

	Fill(SmokerPos, *Smoker, EItemType::RawIron, 3, EItemType::Coal, 1);
	Step(SmokerPos, *Smoker, 5);
	Check(!Smoker->IsLit() && Smoker->Slots[1].Quantity == 1 && Smoker->Slots[2].IsEmpty(),
		FString::Printf(TEXT("dimilica i sirovo zeljezo: vatra %s, ugljena %d (1)"), Smoker->IsLit() ? TEXT("GORI") : TEXT("ne gori"), Smoker->Slots[1].Quantity));

	// 7. Shift+klik u otvorenu dimilicu: meso na ulaz, sirovo zeljezo ne (nije recept dimilice ni gorivo), ugljen u gorivo
	{
		TArray<FInventorySlot> Saved = Inventory->GetAllSlots();
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, None, 0);
		}
		Fill(SmokerPos, *Smoker, None, 0, None, 0);
		const TSharedRef<FFurnaceMenu> Menu = MakeShared<FFurnaceMenu>(*Inventory, SmokerPos);
		Inventory->SetSlot(0, EItemType::RawIron, 4);
		Menu->QuickMove(0);
		const bool bIronStayed = Smoker->Slots[0].IsEmpty() && Inventory->GetItemCount(EItemType::RawIron) == 4;
		Inventory->SetSlot(1, EItemType::Mutton, 3);
		const bool bMuttonMoved = Menu->QuickMove(1);
		Inventory->SetSlot(2, EItemType::Coal, 2);
		const bool bCoalMoved = Menu->QuickMove(2);
		Check(bIronStayed && bMuttonMoved && Smoker->Slots[0].ItemType == EItemType::Mutton && Smoker->Slots[0].Quantity == 3
			&& bCoalMoved && Smoker->Slots[1].ItemType == EItemType::Coal && Smoker->Slots[1].Quantity == 2,
			FString::Printf(TEXT("Shift+klik u dimilicu: sirovo zeljezo %s, ovcetina na ulaz %s (%d), ugljen u gorivo %s (%d)"),
				bIronStayed ? TEXT("ostaje u inventaru") : TEXT("PREMJESTENO NA ULAZ"), bMuttonMoved ? TEXT("premjestena") : TEXT("NIJE"),
				Smoker->Slots[0].Quantity, bCoalMoved ? TEXT("premjesten") : TEXT("NIJE"), Smoker->Slots[1].Quantity));
		Menu->Removed();
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
		}
	}

	// 8. Cestice dok gori: visoka pec samo dim na prednjoj (zapadnoj) stranici do 9 piksela iznad dna, dimilica dim 1.1 bloka iznad dna
	{
		Fill(BlastPos, *Blast, EItemType::RawIron, 1, EItemType::Coal, 1);
		Step(BlastPos, *Blast, 1);
		Fill(SmokerPos, *Smoker, EItemType::Porkchop, 1, EItemType::Coal, 1);
		Step(SmokerPos, *Smoker, 1);
		const int32 FlamesBefore = World->Particles->GetParticles(0).Num();
		const int32 SmokeBefore = World->Particles->GetParticles(1).Num();
		bool bBlastPlace = true;
		for (int32 i = 0; i < 20; i++)
		{
			World->AnimateBlock(BlastPos);
			const FVector Where = World->Particles->GetParticles(1).Last().Position;
			bBlastPlace &= FMath::IsNearlyEqual(Where.X, BlastPos.X - 0.52, 0.001) && FMath::Abs(Where.Y - BlastPos.Y) <= 0.3001
				&& Where.Z >= BlastPos.Z - 0.5001 && Where.Z <= BlastPos.Z - 0.5 + 9.0 / 16.0 + 0.0001;
		}
		const int32 BlastFlames = World->Particles->GetParticles(0).Num() - FlamesBefore;
		const int32 BlastSmoke = World->Particles->GetParticles(1).Num() - SmokeBefore;
		const bool bSmokerAnimated = World->AnimateBlock(SmokerPos);
		const FVector SmokerWhere = World->Particles->GetParticles(1).Last().Position;
		const bool bSmokerPlace = SmokerWhere.Equals(FVector(SmokerPos.X, SmokerPos.Y, SmokerPos.Z + 0.6), 0.001);
		const int32 SmokerFlames = World->Particles->GetParticles(0).Num() - FlamesBefore - BlastFlames;
		float Volume = 0.f, Pitch = 0.f;
		const bool bSounds = Registry->GetEventSound(TEXT("block.blastfurnace.fire_crackle"), Volume, Pitch) != nullptr
			&& Registry->GetEventSound(TEXT("block.smoker.smoke"), Volume, Pitch) != nullptr;
		Check(BlastFlames == 0 && BlastSmoke == 20 && bBlastPlace && bSmokerAnimated && SmokerFlames == 0 && bSmokerPlace && bSounds,
			FString::Printf(TEXT("cestice: visoka pec u 20 poziva plamena %d (0), dima %d (20) %s; dimilica dim na %.2f iznad sredine celije (0.60), plamena %d (0); zvukovi %s"),
				BlastFlames, BlastSmoke, bBlastPlace ? TEXT("na prednjoj stranici") : TEXT("NA KRIVOM MJESTU"), SmokerWhere.Z - SmokerPos.Z,
				SmokerFlames, bSounds ? TEXT("postoje") : TEXT("NEDOSTAJU (Import Block Sounds)")));
		World->Particles->GetParticles(0).SetNum(FlamesBefore);
		World->Particles->GetParticles(1).SetNum(SmokeBefore);
	}

	// 9. Tablice plijena stvorenja (20000 izvlacenja s istim sjemenom): svinja 1-3 svinjetine, ovca 1-2 ovcetine i vuna svoje boje
	{
		const FLootTable* PigTable = Registry->GetEntityLootTable(TEXT("entities/pig"));
		const FLootTable* SheepTable = Registry->GetEntityLootTable(TEXT("entities/sheep"));
		const auto Roll = [&](const FLootTable* Table, const FString& Color, bool bSheared, bool bOnFire, int32 Trials, TMap<EItemType, int32>& Totals,
			int32& MinCount, int32& MaxCount, EItemType Counted)
		{
			FRandomStream Random(1234);
			FLootContext Context;
			Context.bHasEntity = true;
			Context.Random = &Random;
			Context.SheepColor = Color;
			Context.bSheared = bSheared;
			Context.bEntityOnFire = bOnFire;
			Context.ResolveTable = [this](const FString& Id) { return Registry->GetEntityLootTable(Id); };
			Context.Smelt = [Recipes](EItemType Item)
			{
				const FSmeltingRecipe* Recipe = Recipes->FindSmeltingRecipe(Item);
				return Recipe ? Recipe->Result.ItemType : EItemType::None;
			};
			MinCount = MAX_int32;
			MaxCount = 0;
			for (int32 i = 0; i < Trials && Table; i++)
			{
				TArray<FLootDrop> Drops;
				Table->GetRandomItems(Context, Drops);
				int32 ThisCount = 0;
				for (const FLootDrop& Drop : Drops)
				{
					Totals.FindOrAdd(Drop.Item) += Drop.Count;
					ThisCount += Drop.Item == Counted ? Drop.Count : 0;
				}
				MinCount = FMath::Min(MinCount, ThisCount);
				MaxCount = FMath::Max(MaxCount, ThisCount);
			}
		};
		const int32 Trials = 20000;
		const auto DescribeTotals = [&](const TMap<EItemType, int32>& Totals)
		{
			FString Text;
			for (const TPair<EItemType, int32>& Pair : Totals)
			{
				Text += FString::Printf(TEXT(" %s %.3f"), *NameOf(Pair.Key), (float)Pair.Value / Trials);
			}
			return Text;
		};

		TMap<EItemType, int32> Pig, PigOnFire, Sheep, Sheared, BlackSheep;
		int32 PigMin, PigMax, Min, Max, SheepMin, SheepMax, WoolMin, WoolMax;
		Roll(PigTable, FString(), false, false, Trials, Pig, PigMin, PigMax, EItemType::Porkchop);
		Roll(PigTable, FString(), false, true, Trials, PigOnFire, Min, Max, EItemType::CookedPorkchop);
		Roll(SheepTable, TEXT("white"), false, false, Trials, Sheep, SheepMin, SheepMax, EItemType::Mutton);
		Roll(SheepTable, TEXT("white"), false, false, Trials, Sheep, WoolMin, WoolMax, EItemType::WhiteWool);
		Roll(SheepTable, TEXT("white"), true, false, Trials, Sheared, Min, Max, EItemType::Mutton);
		Roll(SheepTable, TEXT("black"), false, false, Trials, BlackSheep, Min, Max, EItemType::BlackWool);
		Sheep.FindOrAdd(EItemType::Mutton) /= 2;
		Sheep.FindOrAdd(EItemType::WhiteWool) /= 2;

		const float PigMean = (float)Pig.FindRef(EItemType::Porkchop) / Trials;
		const float MuttonMean = (float)Sheep.FindRef(EItemType::Mutton) / Trials;
		Check(PigTable && Pig.Num() == 1 && PigMin == 1 && PigMax == 3 && FMath::Abs(PigMean - 2.f) < 0.03f,
			FString::Printf(TEXT("svinja: po smrti %d do %d svinjetine (1 do 3), prosjek%s (2.0)"), PigMin, PigMax, *DescribeTotals(Pig)));
		Check(PigOnFire.Num() == 1 && PigOnFire.Contains(EItemType::CookedPorkchop),
			FString::Printf(TEXT("svinja koja gori (furnace_smelt): prosjek%s (samo CookedPorkchop)"), *DescribeTotals(PigOnFire)));
		Check(SheepTable && Sheep.Num() == 2 && SheepMin == 1 && SheepMax == 2 && FMath::Abs(MuttonMean - 1.5f) < 0.03f && WoolMin == 1 && WoolMax == 1,
			FString::Printf(TEXT("bijela ovca: ovcetine %d do %d (1 do 2), vune %d do %d (1), prosjek%s (Mutton 1.5, WhiteWool 1.0)"),
				SheepMin, SheepMax, WoolMin, WoolMax, *DescribeTotals(Sheep)));
		Check(Sheared.Num() == 1 && Sheared.Contains(EItemType::Mutton) && BlackSheep.FindRef(EItemType::BlackWool) == Trials && !BlackSheep.Contains(EItemType::WhiteWool),
			FString::Printf(TEXT("ostrizena ovca:%s (bez vune); crna ovca:%s (BlackWool 1.0)"), *DescribeTotals(Sheared), *DescribeTotals(BlackSheep)));
	}

	// 10. Ubijena svinja i ovca iz igre ispustaju plijen iz tablice
	{
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TSubclassOf<AMobBase> PigClass, SheepClass;
		for (const FMobSpawnEntry& Entry : World->MobSpawns)
		{
			if (Entry.MobClass && Entry.MobClass->IsChildOf(APig::StaticClass()))
			{
				PigClass = Entry.MobClass;
			}
			if (Entry.MobClass && Entry.MobClass->IsChildOf(ASheep::StaticClass()))
			{
				SheepClass = Entry.MobClass;
			}
		}
		// Svinja jos nema Blueprint s modelom (BP_Pig): plijen se provjerava na samoj C++ klasi
		const bool bPigBlueprint = PigClass != nullptr;
		if (!PigClass)
		{
			PigClass = APig::StaticClass();
		}
		const auto KillAndCount = [&](TSubclassOf<AMobBase> Class, const FIntVector& Cell, FString& OutDescription)
		{
			TMap<EItemType, int32> Counts;
			AMobBase* Mob = Class ? World->GetWorld()->SpawnActor<AMobBase>(Class, World->GridToWorld(Cell.X, Cell.Y, Cell.Z), FRotator::ZeroRotator, SpawnParams) : nullptr;
			if (!Mob)
			{
				OutDescription = TEXT("NIJE STVORENO");
				return Counts;
			}
			TSet<AItemDrop*> Before;
			for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
			{
				Before.Add(*It);
			}
			const bool bDied = Mob->Hurt(FDamageSource::Generic(), 1000.f);
			for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
			{
				if (!Before.Contains(*It))
				{
					Counts.FindOrAdd(It->ItemType)++;
					It->Destroy();   // da ne padnu igracu u inventar
				}
			}
			OutDescription = bDied ? TEXT("ubijena:") : TEXT("NIJE UMRLA:");
			for (const TPair<EItemType, int32>& Pair : Counts)
			{
				OutDescription += FString::Printf(TEXT(" %s x%d"), *NameOf(Pair.Key), Pair.Value);
			}
			if (!bDied)
			{
				Counts.Empty();
			}
			return Counts;
		};
		FString PigText, SheepText;
		const TMap<EItemType, int32> PigDrops = KillAndCount(PigClass, Base + FIntVector(-1, 1, 2), PigText);
		const TMap<EItemType, int32> SheepDrops = KillAndCount(SheepClass, Base + FIntVector(-1, -1, 2), SheepText);
		const int32 Porkchops = PigDrops.FindRef(EItemType::Porkchop);
		const int32 Mutton = SheepDrops.FindRef(EItemType::Mutton);
		Check(PigDrops.Num() == 1 && Porkchops >= 1 && Porkchops <= 3 && SheepDrops.Num() == 2 && Mutton >= 1 && Mutton <= 2
			&& SheepDrops.FindRef(EItemType::WhiteWool) == 1,
			FString::Printf(TEXT("smrt u igri: svinja (%s) %s (Porkchop 1-3); ovca %s (Mutton 1-2, WhiteWool 1)"),
				bPigBlueprint ? TEXT("Blueprint") : TEXT("APig bez modela, BP_Pig ne postoji"), *PigText, *SheepText));
	}

	// 11. Izlozba kod spawna: po jedna visoka pec i dimilica
	{
		int32 BlastCount = 0;
		int32 SmokerCount = 0;
		if (const FVoxelChunk* Showcase = World->FindChunk(FIntPoint::ZeroValue))
		{
			for (const EBlockType Type : Showcase->Blocks)
			{
				BlastCount += Type == EBlockType::BlastFurnace ? 1 : 0;
				SmokerCount += Type == EBlockType::Smoker ? 1 : 0;
			}
		}
		Check(BlastCount == 1 && SmokerCount == 1, FString::Printf(TEXT("izlozba: visokih peci %d (1), dimilica %d (1)"), BlastCount, SmokerCount));
	}

	World->DestroyBlockAt(BlastPos, /*bDropItems=*/false);
	World->DestroyBlockAt(SmokerPos, /*bDropItems=*/false);
	for (const FIntVector& Block : Built)
	{
		World->DestroyBlockAt(Block, /*bDropItems=*/false);
	}

	Finish();
	return 1.0f;
}

#endif
