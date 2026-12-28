// Bakar (Docs/PLAN_AllBlocks.md, dio 9a): oksidacija u nasumicnom ticku (ChangeOverTimeBlock.changeOverTime),
// struganje oksidacije i skidanje voska sjekirom (AxeItem.evaluateNewBlockState), vosak od saca
// (HoneycombItem.useOn) i cestice voska i struganja (ParticleUtils.spawnParticlesOnBlockFaces, GlowParticle),
// prepisano iz bytecodea 1.21.11. Bakreni oblici (dio 9b) koriste postojeca ponasanja; pravila druge polovice vrata
// i bakrene skrinje su u ChangeCopperBlock i VoxelWorldContainers.cpp. Ovdje su voxel.coppertest i voxel.coppershapetest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "ToolData.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ChangeOverTimeBlock.changeOverTime: vjerojatnost da blok u nasumicnom ticku uopce pogleda susjede */
	constexpr float WeatheringTickChance = 0.05688889f;

	/** ChangeOverTimeBlock.SCAN_DISTANCE: susjedi do te Manhattanove udaljenosti */
	constexpr int32 WeatheringScanDistance = 4;

	/**
	 * Boja cestice (GlowParticle WaxOnProvider, WaxOffProvider, ScrapeProvider: setColor). Minecraft je mnozi u
	 * prikaznom prostoru, a nas materijal u linearnom, pa se pretvara kao boja spore.
	 */
	FLinearColor DisplayColor(float R, float G, float B)
	{
		return FLinearColor(FMath::Pow(R, 2.2f), FMath::Pow(G, 2.2f), FMath::Pow(B, 2.2f));
	}
}

/**
 * voxel.coppertest - provjeri dio 9a ([COPPER] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelCopperTestCmd(
	TEXT("voxel.coppertest"),
	TEXT("Provjeri dio 9a: bakrene blokove, oksidaciju, struganje i vosak, cestice i recepte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunCopperTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

int32 AVoxelWorld::GetCopperAge(EBlockType Type) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Def->WeatheringAge < 0 && Def->UnwaxedBlock != EBlockType::Air)
	{
		Def = Registry->GetBlockDefinition(Def->UnwaxedBlock);
	}
	return Def ? Def->WeatheringAge : -1;
}

void AVoxelWorld::ChangeCopperBlock(const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* NewDef = Registry ? Registry->GetBlockDefinition(NewType) : nullptr;
	if (!NewDef)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);

	// Sadrzaj bakrene skrinje ostaje (CopperChestBlock.shouldChangedStateKeepBlockEntity: nova vrsta u copper_chests)
	if (Def.Behavior == EBlockBehavior::Chest && Registry->HasBlockTag(NewType, TEXT("copper_chests")))
	{
		if (FBlockEntity* Entity = BlockEntities.Find(Pos))
		{
			Entity->Type = NewType;
		}
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, NewType, NewDef->WithPropertiesOf(Def, State));
	if (Def.Behavior == EBlockBehavior::Chest)
	{
		SyncChestPartner(Pos);
	}
}

void AVoxelWorld::TickWeathering(const FIntVector& Pos, const FBlockDefinition& Def)
{
	// ChangeOverTimeBlock.changeOverTime: s vjerojatnoscu 0.0569 getNextState, pa setBlockAndUpdate
	if (Def.WeatheringNext == EBlockType::Air || BlockTickRandom.FRand() >= WeatheringTickChance)
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}

	// getNextState: blokovi koji oksidiraju (ChangeOverTimeBlock istog enuma, s voskom nisu) do Manhattanove udaljenosti 4.
	// Manje oksidiran susjed zaustavlja promjenu; inace vjerojatnost raste s udjelom vise oksidiranih:
	// ((vise + 1) / (vise + isti + 1))^2 * getChanceModifier
	int32 Same = 0;
	int32 Older = 0;
	for (int32 DX = -WeatheringScanDistance; DX <= WeatheringScanDistance; DX++)
	{
		for (int32 DY = -WeatheringScanDistance; DY <= WeatheringScanDistance; DY++)
		{
			for (int32 DZ = -WeatheringScanDistance; DZ <= WeatheringScanDistance; DZ++)
			{
				const int32 Distance = FMath::Abs(DX) + FMath::Abs(DY) + FMath::Abs(DZ);
				if (Distance == 0 || Distance > WeatheringScanDistance)
				{
					continue;
				}
				const EBlockType Type = GetBlockTypeAt(Pos + FIntVector(DX, DY, DZ));
				const FBlockDefinition* Near = Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
				if (!Near || Near->WeatheringAge < 0)
				{
					continue;
				}
				if (Near->WeatheringAge < Def.WeatheringAge)
				{
					return;
				}
				(Near->WeatheringAge > Def.WeatheringAge ? Older : Same)++;
			}
		}
	}
	const float Ratio = (Older + 1.f) / (Older + Same + 1.f);
	if (BlockTickRandom.FRand() < Ratio * Ratio * Def.WeatheringChance)
	{
		ChangeCopperBlock(Pos, Def, Def.WeatheringNext);
	}
}

bool AVoxelWorld::UseAxeOnCopper(const FIntVector& Pos, EItemType Item)
{
	// AxeItem.evaluateNewBlockState, nakon guljenja: prethodni stupanj oksidacije (item.axe.scrape, dogadaj 3005),
	// inace inacica bez voska (item.axe.wax_off, dogadaj 3004)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def || !UToolDataLibrary::IsCorrectTool(Item, EToolClass::Axe))
	{
		return false;
	}
	if (Def->WeatheringPrevious != EBlockType::Air)
	{
		ChangeCopperBlock(Pos, *Def, Def->WeatheringPrevious);
		PlayEventSoundAt(Pos, TEXT("item.axe.scrape"));
		SpawnCopperParticles(Pos, ECopperParticle::Scrape);
		return true;
	}
	if (Def->UnwaxedBlock != EBlockType::Air)
	{
		ChangeCopperBlock(Pos, *Def, Def->UnwaxedBlock);
		PlayEventSoundAt(Pos, TEXT("item.axe.wax_off"));
		SpawnCopperParticles(Pos, ECopperParticle::WaxOff);
		return true;
	}
	return false;
}

bool AVoxelWorld::ApplyHoneycomb(FIntVector Pos)
{
	// HoneycombItem.useOn: blok iz WAXABLES postane inacica s voskom (withPropertiesOf), dogadaj 3003 (cestice WAX_ON i
	// item.honeycomb.wax_on); bez toga PASS i sace se ne trosi
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def || Def->WaxedBlock == EBlockType::Air)
	{
		return false;
	}
	ChangeCopperBlock(Pos, *Def, Def->WaxedBlock);
	SpawnCopperParticles(Pos, ECopperParticle::WaxOn);
	PlayEventSoundAt(Pos, TEXT("item.honeycomb.wax_on"));
	return true;
}

void AVoxelWorld::SpawnCopperParticles(const FIntVector& Pos, ECopperParticle Kind)
{
	// ParticleUtils.spawnParticlesOnBlockFaces: na svakoj od sest stranica UniformInt(3, 5) cestica. spawnParticleOnFace:
	// srediste + 0.55 po normali stranice, po ostalim osima nasumicno -0.5..0.5; brzina (getRandomSpeedRanges, tri
	// vrijednosti -0.5..0.5) samo po osima stranice
	static const FIntVector Faces[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
	for (const FIntVector& Face : Faces)
	{
		const int32 Count = ParticleRandom.RandRange(3, 5);
		for (int32 Index = 0; Index < Count; Index++)
		{
			const FVector Speed(ParticleRandom.FRandRange(-0.5f, 0.5f), ParticleRandom.FRandRange(-0.5f, 0.5f), ParticleRandom.FRandRange(-0.5f, 0.5f));
			FVector Position(Pos);
			FVector Velocity = FVector::ZeroVector;
			for (int32 Axis = 0; Axis < 3; Axis++)
			{
				if (Face[Axis] == 0)
				{
					Position[Axis] += ParticleRandom.FRandRange(-0.5f, 0.5f);
					Velocity[Axis] = Speed[Axis];
				}
				else
				{
					Position[Axis] += Face[Axis] * 0.55;
				}
			}
			SpawnGlowParticle(Kind, Position, Velocity);
		}
	}
}

void AVoxelWorld::SpawnGlowParticle(ECopperParticle Kind, const FVector& Position, const FVector& Speed)
{
	// GlowParticle: SingleQuadParticle s trenjem 0.96, velicinom * 0.75, bez sudara; Particle(level, x, y, z, 0, 0, 0)
	// izvuce nasumicnu brzinu koju provider zamijeni (setParticleSpeed). Vosak: vodoravno * 0.01 / 2, okomito * 0.01;
	// struganje sve * 0.01. Trajanje 10 + nextInt(30) tickova. Boja po vrsti, struganje jedna od dvije.
	EnsureParticleComponents();
	RandomParticleVelocity(FVector::ZeroVector);
	FBlockParticle Particle;
	Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * 0.5f + 0.5f) * 2.f * 0.75f;
	Particle.Position = Position;
	Particle.PreviousPosition = Position;
	Particle.Friction = 0.96f;
	Particle.Gravity = 0.f;
	Particle.bCollides = false;
	if (Kind == ECopperParticle::Scrape)
	{
		Particle.Color = ParticleRandom.FRand() < 0.5f ? DisplayColor(0.29f, 0.58f, 0.51f) : DisplayColor(0.43f, 0.77f, 0.62f);
		Particle.Velocity = Speed * 0.01;
	}
	else
	{
		Particle.Color = Kind == ECopperParticle::WaxOn ? DisplayColor(0.91f, 0.55f, 0.08f) : DisplayColor(1.f, 0.9f, 1.f);
		Particle.Velocity = FVector(Speed.X * 0.01 / 2.0, Speed.Y * 0.01 / 2.0, Speed.Z * 0.01);
	}
	Particle.Lifetime = 10 + ParticleRandom.RandHelper(30);
	BlockParticles[GlowParticleKind].Add(Particle);
}

// === voxel.coppertest ===

float AVoxelWorld::RunCopperTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[COPPER] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[COPPER] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Name = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Def = [Registry](EBlockType Type) { return Registry->GetBlockDefinition(Type); };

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
				Expect(Block->ToolClass == EToolClass::Pickaxe && Block->bRequiresTool && Block->RequiredToolTier == EToolTier::Stone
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
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 40, WorldMaxZ - 12));
	TArray<FIntVector> Built;
	const auto Set = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [this, &Built]()
	{
		for (const FIntVector& Pos : Built)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};
	// Udio promjena u Trials nasumicnih tickova; blok se nakon svake promjene vrati
	const auto Rate = [this](const FIntVector& Pos, EBlockType Type, uint16 State, int32 Trials)
	{
		int32 Changed = 0;
		for (int32 Trial = 0; Trial < Trials; Trial++)
		{
			RunRandomBlockTick(Pos, Type, State);
			if (GetBlockTypeAt(Pos) != Type)
			{
				Changed++;
				SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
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
			for (int32 Trial = 0; Trial < 2000 && GetBlockTypeAt(Pos) == EBlockType::CopperBlock; Trial++)
			{
				RunRandomBlockTick(Pos, EBlockType::CopperBlock, 0);
			}
			return GetBlockTypeAt(Pos) == EBlockType::ExposedCopper;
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
		const uint16 Top = Slab->WithStatePropertyValue(0, TEXT("type"), TEXT("top"));
		const uint16 Facing = Stairs->WithStatePropertyValue(Stairs->WithStatePropertyValue(0, TEXT("facing"), TEXT("east")), TEXT("half"), TEXT("top"));
		const FIntVector A = Base, B = Base + FIntVector(6, 0, 0);
		Set(A, EBlockType::CutCopperSlab, Top);
		Set(B, EBlockType::ExposedCutCopperStairs, Facing);
		for (int32 Trial = 0; Trial < 4000 && GetBlockTypeAt(A) == EBlockType::CutCopperSlab; Trial++)
		{
			RunRandomBlockTick(A, EBlockType::CutCopperSlab, Top);
		}
		const FBlockDefinition* SlabNow = Def(GetBlockTypeAt(A));
		const FString SlabText = Name(GetBlockTypeAt(A)) + TEXT(" ") + (SlabNow ? SlabNow->GetStatePropertyValue(GetBlockStateAt(A), TEXT("type")) : FString());
		UseAxeOnCopper(B, EItemType::IronAxe);
		const FBlockDefinition* StairsNow = Def(GetBlockTypeAt(B));
		const FString StairsText = Name(GetBlockTypeAt(B)) + TEXT(" ") + (StairsNow ? StairsNow->GetStatePropertyValue(GetBlockStateAt(B), TEXT("facing"))
			+ TEXT(",") + StairsNow->GetStatePropertyValue(GetBlockStateAt(B), TEXT("half")) : FString());
		ClearAll();
		Check(SlabText == TEXT("ExposedCutCopperSlab top") && StairsText == TEXT("CutCopperStairs east,top"),
			FString::Printf(TEXT("stanje: ploca nakon oksidacije %s (ExposedCutCopperSlab top), stepenice nakon struganja %s (CutCopperStairs east,top)"),
				*SlabText, *StairsText));
	}

	// 6. Sjekira: ostruze stupanj (item.axe.scrape, cestice), s voskom skine vosak (item.axe.wax_off) i ne struze;
	//    neoksidirani bez voska i krampa ne rade nista
	{
		const FIntVector Pos = Base;
		const int32 ParticlesBefore = BlockParticles[GlowParticleKind].Num();
		Set(Pos, EBlockType::OxidizedCopper);
		const bool bScrape = UseAxeOnCopper(Pos, EItemType::StoneAxe);
		const FString AfterScrape = Name(GetBlockTypeAt(Pos));
		const FName ScrapeSound = LastEventSound;
		const int32 ScrapeParticles = BlockParticles[GlowParticleKind].Num() - ParticlesBefore;
		Set(Pos, EBlockType::WaxedWeatheredCopperGrate);
		const bool bWaxOff = UseAxeOnCopper(Pos, EItemType::DiamondAxe);
		const FString AfterWaxOff = Name(GetBlockTypeAt(Pos));
		const FName WaxOffSound = LastEventSound;
		Set(Pos, EBlockType::CopperBlock);
		const bool bFresh = UseAxeOnCopper(Pos, EItemType::IronAxe) || UseItemOnBlock(Pos, EItemType::IronAxe);
		Set(Pos, EBlockType::ExposedCopper);
		const bool bPickaxe = UseItemOnBlock(Pos, EItemType::IronPickaxe);
		// Kroz UseItemOnBlock, kao desni klik igraca
		const bool bThroughUse = UseItemOnBlock(Pos, EItemType::WoodenAxe) && GetBlockTypeAt(Pos) == EBlockType::CopperBlock;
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
		Set(Pos, EBlockType::WeatheredCutCopperSlab, Def(EBlockType::WeatheredCutCopperSlab)->WithStatePropertyValue(0, TEXT("type"), TEXT("double")));
		const int32 ParticlesBefore = BlockParticles[GlowParticleKind].Num();
		const bool bWax = ApplyHoneycomb(Pos);
		const FBlockDefinition* Now = Def(GetBlockTypeAt(Pos));
		const FString After = Name(GetBlockTypeAt(Pos)) + TEXT(" ") + (Now ? Now->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("type")) : FString());
		const FName Sound = LastEventSound;
		const int32 Particles = BlockParticles[GlowParticleKind].Num() - ParticlesBefore;
		const bool bAgain = ApplyHoneycomb(Pos);
		Set(Pos + FIntVector(0, 0, 1), EBlockType::Stone);
		const bool bStone = ApplyHoneycomb(Pos + FIntVector(0, 0, 1));
		ClearAll();
		Check(bWax && After == TEXT("WaxedWeatheredCutCopperSlab double") && Sound == TEXT("item.honeycomb.wax_on") && Particles >= 18 && Particles <= 30
			&& !bAgain && !bStone,
			FString::Printf(TEXT("sace: %s (WaxedWeatheredCutCopperSlab double), zvuk %s, cestica %d, ponovno %s, na kamenu %s"),
				*After, *Sound.ToString(), Particles, bAgain ? TEXT("DA") : TEXT("ne"), bStone ? TEXT("DA") : TEXT("ne")));
	}

	// 8. Cestice: polozaj 0.55 od sredista po normali stranice, brzina samo uz stranicu, trajanje 10..39 tickova
	{
		TArray<FBlockParticle>& Glow = BlockParticles[GlowParticleKind];
		const int32 Start = Glow.Num();
		const FIntVector Pos = Base;
		SpawnCopperParticles(Pos, ECopperParticle::WaxOff);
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

	UE_LOG(LogVoxelBlocks, Log, TEXT("[COPPER] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

/**
 * voxel.coppershapetest - provjeri dio 9b ([COPPERSHAPE] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelCopperShapeTestCmd(
	TEXT("voxel.coppershapetest"),
	TEXT("Provjeri dio 9b: bakrena vrata, poklopce, resetke, lance, fenjere, skrinje i baklju."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunCopperShapeTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunCopperShapeTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[COPPERSHAPE] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[COPPERSHAPE] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Name = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Def = [Registry](EBlockType Type) { return Registry->GetBlockDefinition(Type); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Prop)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return D ? D->GetStatePropertyValue(GetBlockStateAt(Pos), Prop) : FString(TEXT("-"));
	};

	// 1. Podaci: sest oblika u cetiri stupnja i s voskom (48 blokova) s ponasanjem osnovnog bloka, lanci oksidacije,
	//    baklja sa svjetlom 14 i zelenim plamenom, bakreni grumen, zvuk skrinje po stupnju
	{
		TArray<FString> Wrong;
		struct FShape { const TCHAR* Family; EBlockBehavior Behavior; };
		static const FShape Shapes[] = {
			{ TEXT("CopperDoor"), EBlockBehavior::Door }, { TEXT("CopperTrapdoor"), EBlockBehavior::Trapdoor },
			{ TEXT("CopperBars"), EBlockBehavior::Pane }, { TEXT("CopperChain"), EBlockBehavior::Pillar },
			{ TEXT("CopperLantern"), EBlockBehavior::Lantern }, { TEXT("CopperChest"), EBlockBehavior::Chest } };
		static const TCHAR* Stages[] = { TEXT(""), TEXT("Exposed"), TEXT("Weathered"), TEXT("Oxidized") };
		int32 Count = 0;
		for (const FShape& Shape : Shapes)
		{
			EBlockType Previous = EBlockType::Air;
			for (int32 Age = 0; Age < 4; Age++)
			{
				const FString Base = FString(Stages[Age]) + Shape.Family;
				const int64 Value = BlockEnum->GetValueByNameString(Base);
				const int64 WaxedValue = BlockEnum->GetValueByNameString(TEXT("Waxed") + Base);
				const FBlockDefinition* Block = Value != INDEX_NONE ? Def((EBlockType)Value) : nullptr;
				const FBlockDefinition* Waxed = WaxedValue != INDEX_NONE ? Def((EBlockType)WaxedValue) : nullptr;
				if (!Block || !Waxed)
				{
					Wrong.Add(Base + TEXT(" ne postoji"));
					continue;
				}
				Count += 2;
				if (Block->Behavior != Shape.Behavior || Waxed->Behavior != Shape.Behavior || Block->WeatheringAge != Age
					|| Block->WeatheringPrevious != Previous || Block->WaxedBlock != Waxed->BlockType || Waxed->UnwaxedBlock != Block->BlockType)
				{
					Wrong.Add(Base);
				}
				Previous = Block->BlockType;
			}
		}
		const FBlockDefinition* Torch = Def(EBlockType::CopperTorch);
		const FBlockDefinition* WallTorch = Def(EBlockType::CopperWallTorch);
		if (!Torch || !WallTorch || Torch->Behavior != EBlockBehavior::Torch || WallTorch->Behavior != EBlockBehavior::WallTorch
			|| Torch->GetStateLightLevel(0) != 14 || Torch->FlameParticle != TEXT("copper_fire_flame") || WallTorch->FlameParticle != TEXT("copper_fire_flame"))
		{
			Wrong.Add(TEXT("CopperTorch"));
		}
		const FItemDefinition* TorchItem = Registry->GetItemDefinition(EItemType::CopperTorch);
		if (!TorchItem || TorchItem->WallBlock != EBlockType::CopperWallTorch || !Registry->GetItemDefinition(EItemType::CopperNugget))
		{
			Wrong.Add(TEXT("predmeti CopperTorch, CopperNugget"));
		}
		if (!Def(EBlockType::CopperDoor)->bOpenByHand || !Def(EBlockType::WaxedOxidizedCopperTrapdoor)->bOpenByHand)
		{
			Wrong.Add(TEXT("bakrena vrata se otvaraju rukom"));
		}
		float Volume = 1.f, Pitch = 1.f;
		const bool bChestSounds = Registry->GetUseSound(EBlockType::OxidizedCopperChest, true, Volume, Pitch) != nullptr
			&& Registry->GetUseSound(EBlockType::WaxedCopperChest, false, Volume, Pitch) != nullptr;
		if (!bChestSounds)
		{
			Wrong.Add(TEXT("zvuk bakrene skrinje"));
		}
		Check(Wrong.Num() == 0 && Count == 48, FString::Printf(TEXT("podaci: blokova %d (48) uz baklju, krivih %d%s%s"),
			Count, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti iz jara
	{
		const EItemType N = EItemType::None, I = EItemType::CopperIngot, G = EItemType::CopperNugget;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Door = Made({ I, I, N, I, I, N, I, I, N }, 3);
		const FString Trapdoor = Made({ I, I, I, I }, 2);
		const FString Bars = Made({ I, I, I, I, I, I, N, N, N }, 3);
		const FString Chain = Made({ N, G, N, N, I, N, N, G, N }, 3);
		const FString Torch = Made({ G, N, N, EItemType::Charcoal, N, N, EItemType::Stick, N, N }, 3);
		const FString Lantern = Made({ G, G, G, G, EItemType::CopperTorch, G, G, G, G }, 3);
		const FString Chest = Made({ I, I, I, I, EItemType::Chest, I, I, I, I }, 3);
		const FString Nugget = Made({ I, N, N, N }, 2);
		Check(Door == TEXT("CopperDoor x3") && Trapdoor == TEXT("CopperTrapdoor x1") && Bars == TEXT("CopperBars x16") && Chain == TEXT("CopperChain x1")
			&& Torch == TEXT("CopperTorch x4") && Lantern == TEXT("CopperLantern x1") && Chest == TEXT("CopperChest x1") && Nugget == TEXT("CopperNugget x9"),
			FString::Printf(TEXT("recepti: vrata %s, poklopac %s, resetke %s, lanac %s, baklja %s, fenjer %s, skrinja %s, grumen %s"),
				*Door, *Trapdoor, *Bars, *Chain, *Torch, *Lantern, *Chest, *Nugget));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 40, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1);
	TArray<FIntVector> Built;
	const auto Set = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [this, &Built]()
	{
		Built.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Built)
		{
			RemoveBlockEntityAt(Pos, /*bDropContents=*/false);
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};
	// Nasumicni tickovi dok se blok ne promijeni (najvise Trials)
	const auto TickUntilChanged = [this](const FIntVector& Pos, int32 Trials)
	{
		const EBlockType Start = GetBlockTypeAt(Pos);
		for (int32 Trial = 0; Trial < Trials && GetBlockTypeAt(Pos) == Start; Trial++)
		{
			RunRandomBlockTick(Pos, Start, GetBlockStateAt(Pos));
		}
		return GetBlockTypeAt(Pos) != Start;
	};
	const auto DoorText = [&](const FIntVector& Lower)
	{
		return Name(GetBlockTypeAt(Lower)) + TEXT("/") + Name(GetBlockTypeAt(Lower + Up)) + TEXT(" ") + Property(Lower, TEXT("facing")) + TEXT(",")
			+ Property(Lower + Up, TEXT("facing")) + TEXT(" ") + Property(Lower, TEXT("hinge")) + TEXT(",") + Property(Lower + Up, TEXT("hinge"))
			+ TEXT(" ") + Property(Lower, TEXT("open")) + TEXT(",") + Property(Lower + Up, TEXT("open"));
	};

	// 3. Vrata: oksidira samo donja polovica, gornja je slijedi (DoorBlock.updateShape); sjekira i sace na bilo kojoj
	//    polovici mijenjaju obje; otvaraju se rukom i s voskom
	{
		const FIntVector Floor = Base;
		const FIntVector Lower = Floor + Up;
		Set(Floor, EBlockType::Stone);
		const FBlockDefinition* Door = Def(EBlockType::CopperDoor);
		uint16 State = Door->WithStatePropertyValue(0, TEXT("facing"), TEXT("east"));
		State = Door->WithStatePropertyValue(State, TEXT("hinge"), TEXT("right"));
		State = Door->WithStatePropertyValue(State, TEXT("open"), TEXT("true"));
		Set(Lower, EBlockType::CopperDoor, Door->WithStatePropertyValue(State, TEXT("half"), TEXT("lower")));
		Set(Lower + Up, EBlockType::CopperDoor, Door->WithStatePropertyValue(State, TEXT("half"), TEXT("upper")));
		const bool bUpperTicks = TickUntilChanged(Lower + Up, 4000);
		const bool bLowerTicks = TickUntilChanged(Lower, 20000);
		const FString Weathered = DoorText(Lower);
		UseItemOnBlock(Lower + Up, EItemType::IronAxe);
		const FString Scraped = DoorText(Lower);
		ApplyHoneycomb(Lower);
		const FString Waxed = DoorText(Lower);
		const bool bOpens = UseBlockAt(Lower) && Property(Lower, TEXT("open")) == TEXT("false") && Property(Lower + Up, TEXT("open")) == TEXT("false");
		ClearAll();
		Check(!bUpperTicks && bLowerTicks && Weathered == TEXT("ExposedCopperDoor/ExposedCopperDoor east,east right,right true,true")
			&& Scraped == TEXT("CopperDoor/CopperDoor east,east right,right true,true")
			&& Waxed == TEXT("WaxedCopperDoor/WaxedCopperDoor east,east right,right true,true") && bOpens,
			FString::Printf(TEXT("vrata: gornja sama %s, donja %s -> %s; sjekira na gornjoj -> %s; sace na donjoj -> %s; otvaranje rukom %s"),
				bUpperTicks ? TEXT("PROMIJENJENA") : TEXT("ista"), bLowerTicks ? TEXT("oksidira") : TEXT("NE"), *Weathered, *Scraped, *Waxed,
				bOpens ? TEXT("da") : TEXT("NE")));
	}

	// 4. Skrinje: bakrena se spaja sa svakom bakrenom; nova polovica postane manje oksidirana (bez voska ako ga ima samo
	//    jedna), a druga polovica isti blok sa sadrzajem; oksidira samo lijeva ili jednostruka polovica i samo zatvorena
	{
		const FIntVector A = Base;
		const FIntVector B = Base + FIntVector(1, 0, 0);
		const FVector Look(0.f, 1.f, -0.3f);
		Set(A + FIntVector(0, 0, -1), EBlockType::Stone);
		Set(B + FIntVector(0, 0, -1), EBlockType::Stone);
		const bool bFirst = PlaceItemAt(A, EItemType::OxidizedCopperChest, Up, Look);
		Built.Add(A);
		if (FBlockEntity* Entity = GetBlockEntity(A))
		{
			Entity->Slots[5].ItemType = EItemType::Diamond;
			Entity->Slots[5].Quantity = 7;
		}
		const bool bSecond = PlaceItemAt(B, EItemType::WaxedCopperChest, Up, Look);
		Built.Add(B);
		const FString Placed = Name(GetBlockTypeAt(A)) + TEXT(" ") + Property(A, TEXT("type")) + TEXT(" + ") + Name(GetBlockTypeAt(B)) + TEXT(" ") + Property(B, TEXT("type"));
		const FBlockEntity* Kept = GetBlockEntity(A, /*bCreate=*/false);
		const bool bContents = Kept && Kept->Slots.IsValidIndex(5) && Kept->Slots[5].ItemType == EItemType::Diamond && Kept->Slots[5].Quantity == 7;
		TArray<FIntVector> Positions;
		const bool bDouble = GetContainerPositions(A, Positions) && Positions.Num() == 2;

		const FIntVector Right = Property(A, TEXT("type")) == TEXT("right") ? A : B;
		const FIntVector Left = Right == A ? B : A;
		const bool bRightTicks = TickUntilChanged(Right, 4000);
		StartOpenContainer(Positions);
		const bool bOpenTicks = TickUntilChanged(Left, 4000);
		StopOpenContainer(Positions);
		const bool bLeftTicks = TickUntilChanged(Left, 20000);
		const FString Weathered = Name(GetBlockTypeAt(Left)) + TEXT(" + ") + Name(GetBlockTypeAt(Right));
		const FBlockEntity* After = GetBlockEntity(A, /*bCreate=*/false);
		const bool bContentsAfter = After && After->Slots[5].ItemType == EItemType::Diamond && After->Slots[5].Quantity == 7;
		ApplyHoneycomb(Right);
		const FString Waxed = Name(GetBlockTypeAt(Left)) + TEXT(" + ") + Name(GetBlockTypeAt(Right));
		UseItemOnBlock(Left, EItemType::StoneAxe);
		const FString Unwaxed = Name(GetBlockTypeAt(Left)) + TEXT(" + ") + Name(GetBlockTypeAt(Right)) + TEXT(" ") + Property(Left, TEXT("type"));
		ClearAll();
		Check(bFirst && bSecond && Placed.StartsWith(TEXT("CopperChest")) && Placed.Contains(TEXT("+ CopperChest")) && bDouble && bContents
			&& !bRightTicks && !bOpenTicks && bLeftTicks && Weathered == TEXT("ExposedCopperChest + ExposedCopperChest") && bContentsAfter
			&& Waxed == TEXT("WaxedExposedCopperChest + WaxedExposedCopperChest") && Unwaxed == TEXT("ExposedCopperChest + ExposedCopperChest left"),
			FString::Printf(TEXT("skrinje: oksidirana pa s voskom -> %s, dvostruka %s, sadrzaj %s; desna sama %s, otvorena %s, lijeva -> %s, sadrzaj %s; sace -> %s; sjekira -> %s"),
				*Placed, bDouble ? TEXT("da") : TEXT("NE"), bContents ? TEXT("ostao") : TEXT("NESTAO"), bRightTicks ? TEXT("OKSIDIRA") : TEXT("ne"),
				bOpenTicks ? TEXT("OKSIDIRA") : TEXT("ne"), *Weathered, bContentsAfter ? TEXT("ostao") : TEXT("NESTAO"), *Waxed, *Unwaxed));
	}

	// 5. Lanac, fenjer i resetka zadrze stanje pri oksidaciji (os, viseci, spoj)
	{
		// Dalje od 4 jedan od drugoga, da manje oksidiran susjed ne zaustavi promjenu
		const FIntVector P1 = Base, P2 = Base + FIntVector(6, 0, 0), P3 = Base + FIntVector(12, 0, 0);
		Set(P1, EBlockType::CopperChain, Def(EBlockType::CopperChain)->WithStatePropertyValue(0, TEXT("axis"), TEXT("x")));
		Set(P2, EBlockType::WeatheredCopperLantern, Def(EBlockType::WeatheredCopperLantern)->WithStatePropertyValue(0, TEXT("hanging"), TEXT("true")));
		Set(P3, EBlockType::ExposedCopperBars, Def(EBlockType::ExposedCopperBars)->WithStatePropertyValue(0, TEXT("east"), TEXT("true")));
		const bool bChain = TickUntilChanged(P1, 20000);
		const bool bLantern = TickUntilChanged(P2, 20000);
		const bool bBars = TickUntilChanged(P3, 20000);
		const FString Text = Name(GetBlockTypeAt(P1)) + TEXT(" ") + Property(P1, TEXT("axis")) + TEXT(", ") + Name(GetBlockTypeAt(P2)) + TEXT(" ")
			+ Property(P2, TEXT("hanging")) + TEXT(", ") + Name(GetBlockTypeAt(P3)) + TEXT(" ") + Property(P3, TEXT("east"));
		ClearAll();
		Check(bChain && bLantern && bBars && Text == TEXT("ExposedCopperChain x, OxidizedCopperLantern true, WeatheredCopperBars true"),
			FString::Printf(TEXT("oksidacija oblika: %s (ExposedCopperChain x, OxidizedCopperLantern true, WeatheredCopperBars true)"), *Text));
	}

	// 6. Bakrena baklja: na pod i na zid, svjetlo 14, dim i zeleni plamen (TorchBlock.animateTick s flameParticle)
	{
		const FIntVector Floor = Base;
		const FIntVector Wall = Base + FIntVector(3, 0, 0);
		Set(Floor, EBlockType::Stone);
		Set(Wall, EBlockType::Stone);
		const bool bFloor = PlaceItemAt(Floor + Up, EItemType::CopperTorch, Up, FVector(0.f, 1.f, -0.9f));
		Built.Add(Floor + Up);
		const bool bWall = PlaceItemAt(Wall + FIntVector(-1, 0, 0), EItemType::CopperTorch, FIntVector(-1, 0, 0), FVector(1.f, 0.f, -0.1f));
		Built.Add(Wall + FIntVector(-1, 0, 0));
		const FString Placed = Name(GetBlockTypeAt(Floor + Up)) + TEXT(", ") + Name(GetBlockTypeAt(Wall + FIntVector(-1, 0, 0))) + TEXT(" ")
			+ Property(Wall + FIntVector(-1, 0, 0), TEXT("facing"));
		const int32 Light = GetBlockLightAt(Floor + Up);
		const int32 FlameBefore = BlockParticles[0].Num();
		const int32 CopperBefore = BlockParticles[CopperFlameParticleKind].Num();
		const int32 SmokeBefore = BlockParticles[SmokeParticleKind].Num();
		AnimateBlock(Floor + Up);
		AnimateBlock(Wall + FIntVector(-1, 0, 0));
		const int32 Flames = BlockParticles[0].Num() - FlameBefore;
		const int32 CopperFlames = BlockParticles[CopperFlameParticleKind].Num() - CopperBefore;
		const int32 Smoke = BlockParticles[SmokeParticleKind].Num() - SmokeBefore;
		ClearAll();
		Check(bFloor && bWall && Placed == TEXT("CopperTorch, CopperWallTorch west") && Light == 14 && Flames == 0 && CopperFlames == 2 && Smoke == 2,
			FString::Printf(TEXT("baklja: %s (CopperTorch, CopperWallTorch west), svjetlo %d (14), zeleni plamen %d (2), obicni %d (0), dim %d (2)"),
				*Placed, Light, CopperFlames, Flames, Smoke));
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[COPPERSHAPE] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
