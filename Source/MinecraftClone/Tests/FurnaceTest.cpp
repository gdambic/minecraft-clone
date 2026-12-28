// voxel.furnacetest: pec (Docs/PLAN_Furnace.md) - recept, postavljanje, kopanje, taljenje, gorivo, pravila polja,
// chunk izvan memorije, ispadanje sadrzaja i izlozba ([FURNACE] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FFurnaceTest : public FVoxelTest
{
public:
	FFurnaceTest() : FVoxelTest(TEXT("[FURNACE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FFurnaceTest> GFurnaceTestCommand(
	TEXT("voxel.furnacetest"),
	TEXT("Provjeri recept peci, postavljanje, taljenje, gorivo, pravila polja i ispadanje sadrzaja."));

float FFurnaceTest::Run(const TArray<FString>& Args)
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
			if (World->GetFuelBurnTime(Case.Item) != Case.Ticks)
			{
				Wrong++;
				Detail += FString::Printf(TEXT(" %s=%d(%d)"), *NameOf(Case.Item), World->GetFuelBurnTime(Case.Item), Case.Ticks);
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
		Check(Wrong == 0 && !World->CanSmeltItem(EItemType::Dirt) && !World->CanSmeltItem(EItemType::Coal),
			FString::Printf(TEXT("recepti taljenja: provjereno %d, krivih %d (0)%s; zemlja i ugljen se ne tale"),
				(int32)UE_ARRAY_COUNT(Cases), Wrong, *Detail));
		Check(Registry->GetItemIconTexture(EItemType::Furnace) != nullptr && Registry->GetItemIconTexture(EItemType::Charcoal) != nullptr,
			FString::Printf(TEXT("ikone: pec %s, drveni ugljen %s"),
				Registry->GetItemIconTexture(EItemType::Furnace) ? TEXT("postoji") : TEXT("NEDOSTAJE"),
				Registry->GetItemIconTexture(EItemType::Charcoal) ? TEXT("postoji") : TEXT("NEDOSTAJE")));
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

	const FBlockDefinition* FurnaceDef = Registry->GetBlockDefinition(EBlockType::Furnace);
	const auto Describe = [&](const FIntVector& Pos)
	{
		const EBlockType Type = World->GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		const uint16 State = World->GetBlockStateAt(Pos);
		return StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type)
			+ (Def ? TEXT(" facing=") + Def->GetValueName(State, BSP::Facing) + TEXT(" lit=") + Def->GetValueName(State, BSP::Lit) : FString());
	};
	const auto InstanceFloat = [World](const FIntVector& Pos, EBlockType Type, int32 FloatIndex)
	{
		const FVoxelChunk* Chunk = World->FindChunk(GridToChunk(Pos));
		const FChunkInstanceSet* Set = Chunk ? Chunk->InstanceSets.Find(Type) : nullptr;
		const int32* Index = Set && Set->Component ? Set->GridToInstance.Find(Pos) : nullptr;
		return Index && Set->Component->PerInstanceSMCustomData.IsValidIndex(*Index * AVoxelWorld::NumBlockCustomFloats + FloatIndex)
			? Set->Component->PerInstanceSMCustomData[*Index * AVoxelWorld::NumBlockCustomFloats + FloatIndex] : -1.f;
	};

	// 4. Postavljanje: prednja stranica gleda prema igracu (suprotno od smjera pogleda)
	const FIntVector Pos = Base + FIntVector(0, 0, 1);
	const FIntVector Other = Base + FIntVector(1, 1, 1);
	const bool bPlaced = World->PlaceItemAt(Pos, EItemType::Furnace, FIntVector(0, 0, 1), FVector(0.9f, 0.1f, -0.4f));
	const bool bOtherPlaced = World->PlaceItemAt(Other, EItemType::Furnace, FIntVector(0, 0, 1), FVector(0.2f, -0.9f, -0.3f));
	const FString OtherDescription = Describe(Other);
	World->DestroyBlockAt(Other, /*bDropItems=*/false);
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

	FBlockEntity* Data = World->GetFurnaceData(Pos);
	if (!Data || !FurnaceDef)
	{
		Check(false, TEXT("pec nema podatke - ostatak testa preskocen"));
		for (const FIntVector& Block : Built)
		{
			World->DestroyBlockAt(Block, /*bDropItems=*/false);
		}
		Finish();
		return 1.0f;
	}
	const auto Step = [&](int32 Ticks)
	{
		for (int32 i = 0; i < Ticks; i++)
		{
			World->StepFurnace(Pos, *Data);
		}
		World->FlushLightDirty();
	};
	const auto Fill = [&](EItemType Input, int32 InputCount, EItemType Fuel, int32 FuelCount, EItemType Result, int32 ResultCount)
	{
		Data->Slots[0] = FInventorySlot();
		Data->Slots[1] = FInventorySlot();
		Data->Slots[2] = FInventorySlot();
		if (InputCount > 0) { Data->Slots[0].ItemType = Input; Data->Slots[0].Quantity = InputCount; }
		if (FuelCount > 0) { Data->Slots[1].ItemType = Fuel; Data->Slots[1].Quantity = FuelCount; }
		if (ResultCount > 0) { Data->Slots[2].ItemType = Result; Data->Slots[2].Quantity = ResultCount; }
		World->ResetFurnaceCooking(Pos);
	};
	const FIntVector Front = Pos + FIntVector(-1, 0, 0);

	// 6. Tri sirova zeljeza i jedan ugljen: prvi tick pali vatru i trosi ugljen
	Fill(EItemType::RawIron, 3, EItemType::Coal, 1, None, 0);
	Step(1);
	Check(Data->Furnace.IsLit() && Data->Furnace.LitTimeRemaining == 1600 && Data->Slots[1].IsEmpty() && Data->Furnace.CookingTimer == 1
		&& Describe(Pos) == TEXT("Furnace facing=west lit=true") && World->GetBlockLightAt(Pos) == 13 && World->GetBlockLightAt(Front) == 12
		&& InstanceFloat(Pos, EBlockType::Furnace, AVoxelWorld::VariantCustomFloat) == 1.f,
		FString::Printf(TEXT("paljenje: gori jos %d (1600), goriva u polju %d (0), napredak %d (1), %s, svjetlo peci %d (13) i ispred nje %d (12), izgled %.0f (1)"),
			Data->Furnace.LitTimeRemaining, Data->Slots[1].Quantity, Data->Furnace.CookingTimer, *Describe(Pos), World->GetBlockLightAt(Pos), World->GetBlockLightAt(Front),
			InstanceFloat(Pos, EBlockType::Furnace, AVoxelWorld::VariantCustomFloat)));

	// Pec gleda na zapad, pa je njezina prednja stranica (-Y u prostoru instance) okrenuta celiji s razinom 12
	const float LitFrontFace = InstanceFloat(Pos, EBlockType::Furnace, 3 + 4);   // -Y u prostoru instance = prednja stranica
	Check(FMath::IsNearlyEqual(LitFrontFace, 1.5f * 0.8f / (4.f - 3.f * 0.8f), 0.001f),
		FString::Printf(TEXT("prednja stranica peci nosi svjetlinu celije ispred sebe: %.4f (0.7500, razina 12)"), LitFrontFace));

	// Dim i plamen: po jedna cestica svake vrste na prednjoj (zapadnoj) stranici, do 6 piksela iznad dna celije
	{
		const int32 FlamesBefore = World->BlockParticles[0].Num();
		const int32 SmokeBefore = World->BlockParticles[1].Num();
		const bool bAnimated = World->AnimateBlock(Pos);
		const int32 NewFlames = World->BlockParticles[0].Num() - FlamesBefore;
		const int32 NewSmoke = World->BlockParticles[1].Num() - SmokeBefore;
		const FVector Where = NewSmoke == 1 ? World->BlockParticles[1].Last().Position : FVector::ZeroVector;
		const bool bPlace = FMath::IsNearlyEqual(Where.X, Pos.X - 0.52, 0.001) && FMath::Abs(Where.Y - Pos.Y) <= 0.3001
			&& Where.Z >= Pos.Z - 0.5001 && Where.Z <= Pos.Z - 0.5 + 0.3751;
		Check(bAnimated && NewFlames == 1 && NewSmoke == 1 && bPlace,
			FString::Printf(TEXT("cestice dok gori: plamena %d (1), dima %d (1), dim na X %.2f (%.2f), Y %+.2f od sredine (do 0.30), %.2f iznad dna (0 do 0.375)"),
				NewFlames, NewSmoke, Where.X, Pos.X - 0.52, Where.Y - Pos.Y, Where.Z - (Pos.Z - 0.5)));
		World->BlockParticles[0].SetNum(FlamesBefore);
		World->BlockParticles[1].SetNum(SmokeBefore);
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
	const bool bAnimatedUnlit = World->AnimateBlock(Pos);
	Check(bLitAt1600 && !Data->Furnace.IsLit() && Describe(Pos) == TEXT("Furnace facing=west lit=false") && World->GetBlockLightAt(Pos) == 0
		&& World->GetBlockLightAt(Front) == 0 && InstanceFloat(Pos, EBlockType::Furnace, AVoxelWorld::VariantCustomFloat) == 0.f && !bAnimatedUnlit,
		FString::Printf(TEXT("dogorijevanje: u 1600. ticku %s, u 1601. %s, %s, svjetlo %d i %d (0 i 0), izgled %.0f (0)"),
			bLitAt1600 ? TEXT("gori") : TEXT("NE gori"), Data->Furnace.IsLit() ? TEXT("GORI") : TEXT("ugasena"), *Describe(Pos),
			World->GetBlockLightAt(Pos), World->GetBlockLightAt(Front), InstanceFloat(Pos, EBlockType::Furnace, AVoxelWorld::VariantCustomFloat)));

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
		Inventory->OpenFurnace(World, Pos);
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
		World->UnloadChunk(FurnaceChunk);
		const int32 SteppedWhileUnloaded = World->StepLoadedFurnaces();
		const bool bFrozen = World->BlockEntities.Contains(Pos) && World->BlockEntities[Pos].Furnace.CookingTimer == Snapshot.Furnace.CookingTimer
			&& World->BlockEntities[Pos].Furnace.LitTimeRemaining == Snapshot.Furnace.LitTimeRemaining && World->GetFurnaceData(Pos) == nullptr;
		World->ApplyChunkVisuals(World->LoadChunkData(FurnaceChunk));
		World->FlushLightDirty();
		Data = World->GetFurnaceData(Pos);
		const bool bSame = Data && Data->Furnace.CookingTimer == Snapshot.Furnace.CookingTimer && Data->Furnace.LitTimeRemaining == Snapshot.Furnace.LitTimeRemaining
			&& Data->Slots[0].Quantity == Snapshot.Slots[0].Quantity && Data->Slots[1].Quantity == Snapshot.Slots[1].Quantity;
		const FString After = Describe(Pos);
		const int32 LightAfter = World->GetBlockLightAt(Pos);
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
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Before.Add(*It);
		}
		World->DestroyBlockAt(Pos, /*bDropItems=*/true);
		World->FlushLightDirty();
		int32 Dropped = 0;
		int32 FurnaceDrops = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (!Before.Contains(*It))
			{
				Dropped++;
				FurnaceDrops += It->ItemType == EItemType::Furnace ? 1 : 0;
				It->Destroy();   // da ne padnu igracu u inventar
			}
		}
		Check(Dropped == Expected && FurnaceDrops == 1 && !World->BlockEntities.Contains(Pos) && World->GetBlockTypeAt(Pos) == EBlockType::Air
			&& World->GetBlockLightAt(Pos) == 0 && World->GetBlockLightAt(Front) == 0,
			FString::Printf(TEXT("razbijanje: ispalo predmeta %d (%d), od toga peci %d (1); podaci %s, svjetlo %d (0)"),
				Dropped, Expected, FurnaceDrops, World->BlockEntities.Contains(Pos) ? TEXT("OSTALI") : TEXT("obrisani"), World->GetBlockLightAt(Pos)));
	}

	// 14. Izlozba kod spawna: jedna pec, okrenuta prema jugu (prema mjestu na kojem igrac pocinje)
	{
		int32 Count = 0;
		FString Facing;
		if (const FVoxelChunk* Showcase = World->FindChunk(FIntPoint::ZeroValue))
		{
			for (int32 Index = 0; Index < Showcase->Blocks.Num(); Index++)
			{
				if (Showcase->Blocks[Index] == EBlockType::Furnace && Showcase->States.IsValidIndex(Index))
				{
					Count++;
					Facing = BSP::GetValueName(BSP::Facing, FurnaceDef->GetValue(Showcase->States[Index], BSP::Facing));
				}
			}
		}
		Check(Count == 1 && Facing == TEXT("south"), FString::Printf(TEXT("izlozba: peci %d (1), gleda na %s (south)"), Count, *Facing));
	}

	for (const FIntVector& Block : Built)
	{
		World->DestroyBlockAt(Block, /*bDropItems=*/false);
	}

	Finish();
	return 1.0f;
}

#endif
