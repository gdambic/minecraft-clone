// voxel.coppertest: bakar (Docs/PLAN_AllBlocks.md, korak 9, dio 9a) - podaci, recepti, oksidacija sama i uz susjede,
// stanje nakon promjene, sjekira, sace i cestice voska ([COPPER] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FCopperTest : public FVoxelTest
{
public:
	FCopperTest() : FVoxelTest(TEXT("[COPPER]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FCopperTest> GCopperTestCommand(
	TEXT("voxel.coppertest"),
	TEXT("Provjeri dio 9a: bakrene blokove, oksidaciju, struganje i vosak, cestice i recepte."));

float FCopperTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Name = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Def = [this](EBlockType Type) { return Registry->GetBlockDefinition(Type); };

	// 1. Podaci iz dumpa: 49 blokova dijela 9a, lanci oksidacije i voska u oba smjera, stupanj i faktor vjerojatnosti,
	//    nasumicni tick samo dok postoji sljedeci stupanj, resetka s izrezanim pikselima koja propusta svjetlo, sace u izlozbi
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const FString& What) { if (!bOk) { Wrong.Add(What); } };
		static const TCHAR* Families[] = { TEXT("Copper"), TEXT("CutCopper"), TEXT("ChiseledCopper"), TEXT("CopperGrate"),
			TEXT("CutCopperSlab"), TEXT("CutCopperStairs") };
		static const TCHAR* Stages[] = { TEXT(""), TEXT("Exposed"), TEXT("Weathered"), TEXT("Oxidized") };
		int32 Count = 0;
		for (const TCHAR* Family : Families)
		{
			EBlockType Previous = EBlockType::Air;
			for (int32 Age = 0; Age < 4; Age++)
			{
				// Neoksidirani bakreni blok je copper_block, ostali exposed_copper itd.
				const FString Base = Age == 0 && FCString::Strcmp(Family, TEXT("Copper")) == 0 ? FString(TEXT("CopperBlock")) : FString(Stages[Age]) + Family;
				const FString WaxedName = TEXT("Waxed") + Base;
				const int64 Value = BlockEnum->GetValueByNameString(Base);
				const int64 WaxedValue = BlockEnum->GetValueByNameString(WaxedName);
				const FBlockDefinition* Block = Value != INDEX_NONE ? Def((EBlockType)Value) : nullptr;
				const FBlockDefinition* Waxed = WaxedValue != INDEX_NONE ? Def((EBlockType)WaxedValue) : nullptr;
				if (!Block || !Waxed)
				{
					Wrong.Add(Base + TEXT(" ili ") + WaxedName + TEXT(" ne postoji"));
					continue;
				}
				Count += 2;
				Expect(Block->WeatheringAge == Age && FMath::IsNearlyEqual(Block->WeatheringChance, Age == 0 ? 0.75f : 1.f), Base + TEXT(" stupanj"));
				Expect(Block->WeatheringPrevious == Previous && (Age == 3) == (Block->WeatheringNext == EBlockType::Air), Base + TEXT(" lanac"));
				Expect(Block->bRandomTicks == (Age < 3), Base + TEXT(" nasumicni tick"));
				Expect(Block->WaxedBlock == Waxed->BlockType && Waxed->UnwaxedBlock == Block->BlockType && Waxed->WeatheringAge < 0
					&& !Waxed->bRandomTicks && Waxed->WaxedBlock == EBlockType::Air, Base + TEXT(" vosak"));
				Expect(Registry->HasBlockTag(Block->BlockType, TEXT("mineable/pickaxe")) && Block->bRequiresTool && (Registry->HasBlockTag(Block->BlockType, TEXT("incorrect_for_wooden_tool")) && !Registry->HasBlockTag(Block->BlockType, TEXT("incorrect_for_stone_tool")))
					&& FMath::IsNearlyEqual(Block->TimeToDestroy, 4.5f), Base + TEXT(" kopanje"));
				Previous = Block->BlockType;
			}
		}
		const FBlockDefinition* Grate = Def(EBlockType::CopperGrate);
		Expect(Grate && !Grate->bFullCube && !Grate->bBlocksLight && Grate->bHasCollision, TEXT("CopperGrate oblik i svjetlo"));
		const FBlockDefinition* Raw = Def(EBlockType::RawCopperBlock);
		Expect(Raw && Raw->WeatheringAge < 0 && FMath::IsNearlyEqual(Raw->TimeToDestroy, 7.5f), TEXT("RawCopperBlock"));
		const FItemDefinition* Honeycomb = Registry->GetItemDefinition(EItemType::Honeycomb);
		Expect(Honeycomb && Honeycomb->bShowcase, TEXT("Honeycomb u izlozbi"));
		Expect(Registry->GetRandomBlockSound(EBlockType::CopperGrate, EBlockSoundEvent::Place) != nullptr, TEXT("zvuk resetke"));
		Check(Wrong.Num() == 0 && Count == 48, FString::Printf(TEXT("podaci: bakrenih blokova %d (48), krivih %d%s%s"),
			Count, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti iz jara: blok od devet poluga, rezani bakar od cetiri bloka, resetka, ploca, stepenice, blok sirovog
	//    bakra, vosak od saca (bezoblicni) i rezac kamena
	{
		const EItemType N = EItemType::None, C = EItemType::CopperBlock, I = EItemType::CopperIngot, K = EItemType::CutCopper;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Block = Made({ I, I, I, I, I, I, I, I, I }, 3);
		const FString Ingots = Made({ C, N, N, N }, 2);
		const FString Cut = Made({ C, C, C, C }, 2);
		const FString Grate = Made({ N, C, N, C, N, C, N, C, N }, 3);
		const FString Slab = Made({ K, K, K, N, N, N, N, N, N }, 3);
		const FString Stairs = Made({ K, N, N, K, K, N, K, K, K }, 3);
		const FString Raw = Made({ EItemType::RawCopper, EItemType::RawCopper, EItemType::RawCopper, EItemType::RawCopper, EItemType::RawCopper,
			EItemType::RawCopper, EItemType::RawCopper, EItemType::RawCopper, EItemType::RawCopper }, 3);
		const FString Waxed = Made({ EItemType::ExposedCutCopperStairs, EItemType::Honeycomb, N, N }, 2);
		TArray<const FStonecutterRecipe*> Cutting;
		Recipes->GetStonecutterRecipes(EItemType::CopperBlock, Cutting);
		FString CutResults;
		for (const FStonecutterRecipe* Recipe : Cutting)
		{
			CutResults += (CutResults.IsEmpty() ? TEXT("") : TEXT(",")) + FString::Printf(TEXT("%s x%d"),
				*StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count);
		}
		Check(Block == TEXT("CopperBlock x1") && Ingots == TEXT("CopperIngot x9") && Cut == TEXT("CutCopper x4") && Grate == TEXT("CopperGrate x4")
			&& Slab == TEXT("CutCopperSlab x6") && Stairs == TEXT("CutCopperStairs x4") && Raw == TEXT("RawCopperBlock x1")
			&& Waxed == TEXT("WaxedExposedCutCopperStairs x1") && Cutting.Num() >= 5,
			FString::Printf(TEXT("recepti: blok %s, poluge %s, rezani %s, resetka %s, ploca %s, stepenice %s, sirovi %s, vosak %s, rezac kamena [%s]"),
				*Block, *Ingots, *Cut, *Grate, *Slab, *Stairs, *Raw, *Waxed, *CutResults));
	}

	// Poligon visoko iznad igraca: zrak okolo, da susjedi iz svijeta ne mijenjaju vjerojatnost
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 40, WorldMaxZ - 12));
	TArray<FIntVector> Built;
	const auto Set = [World, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [World, &Built]()
	{
		for (const FIntVector& Pos : Built)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};
	// Udio promjena u Trials nasumicnih tickova; blok se nakon svake promjene vrati
	const auto Rate = [World](const FIntVector& Pos, EBlockType Type, uint16 State, int32 Trials)
	{
		int32 Changed = 0;
		for (int32 Trial = 0; Trial < Trials; Trial++)
		{
			World->RunRandomBlockTick(Pos, Type, State);
			if (World->GetBlockTypeAt(Pos) != Type)
			{
				Changed++;
				World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
			}
		}
		return (double)Changed / Trials;
	};
	constexpr int32 Trials = 40000;
	// Standardna devijacija udjela je sqrt(p (1 - p) / N); dopusteno 4 devijacije
	const auto Near = [](double Measured, double Expected) { return FMath::Abs(Measured - Expected) <= 4.0 * FMath::Sqrt(Expected * (1.0 - Expected) / Trials) + 1e-9; };

	// 3. Oksidacija bez susjeda: 0.0569 * 0.75 = 0.0427 za neoksidirani, 0.0569 za ostale; oksidirani se ne mijenja
	{
		const FIntVector Pos = Base;
		Set(Pos, EBlockType::CopperBlock);
		const double Fresh = Rate(Pos, EBlockType::CopperBlock, 0, Trials);
		const bool bBecameExposed = [&]()
		{
			for (int32 Trial = 0; Trial < 2000 && World->GetBlockTypeAt(Pos) == EBlockType::CopperBlock; Trial++)
			{
				World->RunRandomBlockTick(Pos, EBlockType::CopperBlock, 0);
			}
			return World->GetBlockTypeAt(Pos) == EBlockType::ExposedCopper;
		}();
		Set(Pos, EBlockType::WeatheredCutCopper);
		const double Weathered = Rate(Pos, EBlockType::WeatheredCutCopper, 0, Trials);
		Set(Pos, EBlockType::OxidizedCopper);
		const double Oxidized = Rate(Pos, EBlockType::OxidizedCopper, 0, 2000);
		Set(Pos, EBlockType::WaxedCopperBlock);
		const double WaxedRate = Rate(Pos, EBlockType::WaxedCopperBlock, 0, 2000);
		Check(Near(Fresh, 0.05688889 * 0.75) && bBecameExposed && Near(Weathered, 0.05688889) && Oxidized == 0.0 && WaxedRate == 0.0,
			FString::Printf(TEXT("oksidacija sama: bakar %.4f (0.0427) i postane ExposedCopper %s, istrosen %.4f (0.0569), oksidiran %.4f (0), s voskom %.4f (0)"),
				Fresh, bBecameExposed ? TEXT("da") : TEXT("ne"), Weathered, Oxidized, WaxedRate));
		ClearAll();
	}

	// 4. Susjedi (getNextState): manje oksidiran susjed do udaljenosti 4 zaustavlja promjenu; na udaljenosti 5 ne broji se;
	//    blok s voskom ne broji se; dva vise oksidirana i jedan isti: ((2 + 1) / (2 + 1 + 1))^2 = 0.5625
	{
		const FIntVector Pos = Base;
		Set(Pos, EBlockType::ExposedCopper);
		Set(Pos + FIntVector(2, 1, 1), EBlockType::CutCopperSlab);
		const double Blocked = Rate(Pos, EBlockType::ExposedCopper, 0, 4000);
		ClearAll();
		Set(Pos, EBlockType::ExposedCopper);
		Set(Pos + FIntVector(2, 2, 1), EBlockType::CopperBlock);
		Set(Pos + FIntVector(-1, 0, 0), EBlockType::WaxedCopperBlock);
		const double Far = Rate(Pos, EBlockType::ExposedCopper, 0, Trials);
		ClearAll();
		Set(Pos, EBlockType::ExposedCopper);
		Set(Pos + FIntVector(1, 0, 0), EBlockType::WeatheredCopper);
		Set(Pos + FIntVector(0, 0, 3), EBlockType::OxidizedCutCopperStairs);
		Set(Pos + FIntVector(0, -2, 0), EBlockType::ExposedCopperGrate);
		const double Mixed = Rate(Pos, EBlockType::ExposedCopper, 0, Trials);
		ClearAll();
		Check(Blocked == 0.0 && Near(Far, 0.05688889) && Near(Mixed, 0.05688889 * 0.5625),
			FString::Printf(TEXT("oksidacija uz susjede: manje oksidiran na udaljenosti 4 %.4f (0), na udaljenosti 5 i vosak %.4f (0.0569), dva starija i jedan isti %.4f (0.0320)"),
				Blocked, Far, Mixed));
	}

	// 5. Stanje prezivi promjenu (withPropertiesOf): gornja ploca ostaje gornja, stepenice zadrze smjer
	{
		const FBlockDefinition* Slab = Def(EBlockType::CutCopperSlab);
		const FBlockDefinition* Stairs = Def(EBlockType::ExposedCutCopperStairs);
		const uint16 Top = Slab->SetValue(0, BSP::SlabType, ESlabType::Top);
		const uint16 Facing = Stairs->SetValue(Stairs->SetValue(0, BSP::Facing, FIntVector(1, 0, 0)), BSP::Half, EHalf::Top);
		const FIntVector A = Base, B = Base + FIntVector(6, 0, 0);
		Set(A, EBlockType::CutCopperSlab, Top);
		Set(B, EBlockType::ExposedCutCopperStairs, Facing);
		for (int32 Trial = 0; Trial < 4000 && World->GetBlockTypeAt(A) == EBlockType::CutCopperSlab; Trial++)
		{
			World->RunRandomBlockTick(A, EBlockType::CutCopperSlab, Top);
		}
		const FBlockDefinition* SlabNow = Def(World->GetBlockTypeAt(A));
		const FString SlabText = Name(World->GetBlockTypeAt(A)) + TEXT(" ") + (SlabNow ? SlabNow->GetValueName(World->GetBlockStateAt(A), BSP::SlabType) : FString());
		ItemUseOn(B, EItemType::IronAxe);
		const FBlockDefinition* StairsNow = Def(World->GetBlockTypeAt(B));
		const FString StairsText = Name(World->GetBlockTypeAt(B)) + TEXT(" ") + (StairsNow ? StairsNow->GetValueName(World->GetBlockStateAt(B), BSP::Facing)
			+ TEXT(",") + StairsNow->GetValueName(World->GetBlockStateAt(B), BSP::Half) : FString());
		ClearAll();
		Check(SlabText == TEXT("ExposedCutCopperSlab top") && StairsText == TEXT("CutCopperStairs east,top"),
			FString::Printf(TEXT("stanje: ploca nakon oksidacije %s (ExposedCutCopperSlab top), stepenice nakon struganja %s (CutCopperStairs east,top)"),
				*SlabText, *StairsText));
	}

	// 6. Sjekira: ostruze stupanj (item.axe.scrape, cestice), s voskom skine vosak (item.axe.wax_off) i ne struze;
	//    neoksidirani bez voska i krampa ne rade nista
	{
		const FIntVector Pos = Base;
		const int32 ParticlesBefore = World->Particles->GetParticles(GlowParticleKind).Num();
		Set(Pos, EBlockType::OxidizedCopper);
		const bool bScrape = ItemUseOn(Pos, EItemType::StoneAxe);
		const FString AfterScrape = Name(World->GetBlockTypeAt(Pos));
		const FName ScrapeSound = World->LastEventSound;
		const int32 ScrapeParticles = World->Particles->GetParticles(GlowParticleKind).Num() - ParticlesBefore;
		Set(Pos, EBlockType::WaxedWeatheredCopperGrate);
		const bool bWaxOff = ItemUseOn(Pos, EItemType::DiamondAxe);
		const FString AfterWaxOff = Name(World->GetBlockTypeAt(Pos));
		const FName WaxOffSound = World->LastEventSound;
		Set(Pos, EBlockType::CopperBlock);
		const bool bFresh = ItemUseOn(Pos, EItemType::IronAxe);
		Set(Pos, EBlockType::ExposedCopper);
		const bool bPickaxe = ItemUseOn(Pos, EItemType::IronPickaxe);
		// Kroz ponasanje sjekire, kao desni klik igraca
		const bool bThroughUse = ItemUseOn(Pos, EItemType::WoodenAxe) && World->GetBlockTypeAt(Pos) == EBlockType::CopperBlock;
		ClearAll();
		Check(bScrape && AfterScrape == TEXT("WeatheredCopper") && ScrapeSound == TEXT("item.axe.scrape") && ScrapeParticles >= 18 && ScrapeParticles <= 30
			&& bWaxOff && AfterWaxOff == TEXT("WeatheredCopperGrate") && WaxOffSound == TEXT("item.axe.wax_off") && !bFresh && !bPickaxe && bThroughUse,
			FString::Printf(TEXT("sjekira: oksidirani -> %s (%s, cestica %d, 18..30), s voskom -> %s (%s), neoksidirani %s, krampa %s, desni klik %s"),
				*AfterScrape, *ScrapeSound.ToString(), ScrapeParticles, *AfterWaxOff, *WaxOffSound.ToString(), bFresh ? TEXT("PROMIJENJEN") : TEXT("isti"),
				bPickaxe ? TEXT("PROMIJENILA") : TEXT("nista"), bThroughUse ? TEXT("ostruze") : TEXT("NE")));
	}

	// 7. Sace: bakar dobije vosak (item.honeycomb.wax_on, cestice), blok s voskom i kamen ne primaju; vosak zaustavlja oksidaciju
	{
		const FIntVector Pos = Base;
		Set(Pos, EBlockType::WeatheredCutCopperSlab, Def(EBlockType::WeatheredCutCopperSlab)->SetValue(0, BSP::SlabType, ESlabType::Double));
		const int32 ParticlesBefore = World->Particles->GetParticles(GlowParticleKind).Num();
		const bool bWax = ItemUseOn(Pos, EItemType::Honeycomb);
		const FBlockDefinition* Now = Def(World->GetBlockTypeAt(Pos));
		const FString After = Name(World->GetBlockTypeAt(Pos)) + TEXT(" ") + (Now ? Now->GetValueName(World->GetBlockStateAt(Pos), BSP::SlabType) : FString());
		const FName Sound = World->LastEventSound;
		const int32 Particles = World->Particles->GetParticles(GlowParticleKind).Num() - ParticlesBefore;
		const bool bAgain = ItemUseOn(Pos, EItemType::Honeycomb);
		Set(Pos + FIntVector(0, 0, 1), EBlockType::Stone);
		const bool bStone = ItemUseOn(Pos + FIntVector(0, 0, 1), EItemType::Honeycomb);
		ClearAll();
		Check(bWax && After == TEXT("WaxedWeatheredCutCopperSlab double") && Sound == TEXT("item.honeycomb.wax_on") && Particles >= 18 && Particles <= 30
			&& !bAgain && !bStone,
			FString::Printf(TEXT("sace: %s (WaxedWeatheredCutCopperSlab double), zvuk %s, cestica %d, ponovno %s, na kamenu %s"),
				*After, *Sound.ToString(), Particles, bAgain ? TEXT("DA") : TEXT("ne"), bStone ? TEXT("DA") : TEXT("ne")));
	}

	// 8. Cestice: polozaj 0.55 od sredista po normali stranice, brzina samo uz stranicu, trajanje 10..39 tickova
	{
		TArray<FBlockParticle>& Glow = World->Particles->GetParticles(GlowParticleKind);
		const int32 Start = Glow.Num();
		const FIntVector Pos = Base;
		World->SpawnCopperParticles(Pos, ECopperParticle::WaxOff);
		int32 Bad = 0;
		for (int32 Index = Start; Index < Glow.Num(); Index++)
		{
			const FVector Offset = Glow[Index].Position - FVector(Pos);
			const FVector Abs = Offset.GetAbs();
			const int32 OnFace = (FMath::IsNearlyEqual(Abs.X, 0.55, 1e-4) ? 1 : 0) + (FMath::IsNearlyEqual(Abs.Y, 0.55, 1e-4) ? 1 : 0)
				+ (FMath::IsNearlyEqual(Abs.Z, 0.55, 1e-4) ? 1 : 0);
			const int32 NormalAxis = FMath::IsNearlyEqual(Abs.X, 0.55, 1e-4) ? 0 : FMath::IsNearlyEqual(Abs.Y, 0.55, 1e-4) ? 1 : 2;
			const bool bLife = Glow[Index].Lifetime >= 10 && Glow[Index].Lifetime <= 39;
			const bool bSpeed = Glow[Index].Velocity[NormalAxis] == 0.0 && FMath::Abs(Glow[Index].Velocity.Z) <= 0.005 + 1e-6
				&& FMath::Abs(Glow[Index].Velocity.X) <= 0.0025 + 1e-6;
			Bad += OnFace == 1 && Abs.GetMax() <= 0.55 + 1e-4 && bLife && bSpeed ? 0 : 1;
		}
		Check(Glow.Num() - Start >= 18 && Bad == 0, FString::Printf(TEXT("cestice voska: %d (18..30), krivih %d"), Glow.Num() - Start, Bad));
	}

	Finish();
	return 0.5f;
}

#endif
