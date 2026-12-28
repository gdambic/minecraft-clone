// Kostano brasno (Docs/PLAN_AllBlocks.md, korak 6, dio 6c): BoneMealItem.useOn i growCrop, performBonemeal
// blokova koje igra ima (GrassBlock, TallGrassBlock, BushBlock, FireflyBushBlock, ShortDryGrassBlock,
// TallDryGrassBlock, TallFlowerBlock, MangroveLeavesBlock, MangrovePropaguleBlock, a u dijelu 6d
// BonemealableFeaturePlacerBlock s VegetationPatchFeature), iskre
// (BoneMealItem.addGrowthParticles, ParticleUtils) i voxel.bonemealtest. Prepisano iz bytecodea 1.21.11.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CaveGenerator.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** BoneMealItem.useOn: level.levelEvent(1505, pos, 15) - broj iskri */
	constexpr int32 GBoneMealParticleCount = 15;

	/** Direction.Plane.HORIZONTAL redom sjever, istok, jug, zapad (Minecraftov sjever je nas -Y) */
	const FIntVector GHorizontal[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };

	/**
	 * Sum cvijeca ravnice (configured_feature/flower_plain.json: noise_threshold_provider, seed 2345,
	 * firstOctave 0, amplitude [1.0], scale 0.005). Algoritam je Minecraftov NormalNoise (FVoxelNormalNoise),
	 * a permutacije dolaze iz FRandomStream kao kod spilja, pa su mrlje tulipana drugdje nego u Minecraftu.
	 */
	double PlainsFlowerNoise(const FIntVector& Pos)
	{
		static FVoxelNormalNoise Noise;
		static bool bReady = false;
		if (!bReady)
		{
			const double Amplitudes[] = { 1.0 };
			Noise.Init(2345, 0, Amplitudes);
			bReady = true;
		}
		// NoiseBasedStateProvider.getNoiseValue: (x, y, z) * scale; Minecraftov y je nas Z
		constexpr double Scale = 0.005;
		return Noise.Sample(Pos.X * Scale, Pos.Z * Scale, Pos.Y * Scale);
	}

	/** RandomSource.nextGaussian (Marsaglia, kao java.util.Random) */
	double NextGaussian(FRandomStream& Random)
	{
		double V1, V2, S;
		do
		{
			V1 = 2.0 * Random.FRand() - 1.0;
			V2 = 2.0 * Random.FRand() - 1.0;
			S = V1 * V1 + V2 * V2;
		}
		while (S >= 1.0 || S == 0.0);
		return V1 * FMath::Sqrt(-2.0 * FMath::Loge(S) / S);
	}
}

/**
 * voxel.bonemealtest - provjeri kostano brasno ([BONEMEAL] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBoneMealTestCmd(
	TEXT("voxel.bonemealtest"),
	TEXT("Provjeri dio 6c: kostano brasno na travi, biljkama i mangrovi, cvijece po biomu, iskre i recepte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunBoneMealTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

bool AVoxelWorld::ApplyBoneMeal(FIntVector Pos)
{
	// BoneMealItem.growCrop: blok koji nije valjana meta ne trosi brasno. isBonemealSuccess je true za
	// sve blokove s pravilom (samo sadnica i azaleja imaju 0.45, a one ga nemaju).
	const EBlockType Type = GetBlockTypeAt(Pos);
	const uint16 State = GetBlockStateAt(Pos);
	if (!IsValidBoneMealTarget(Pos, Type, State))
	{
		return false;
	}

	// Dogadaj 1505 posluzitelj salje odmah, a promjenu bloka tek na kraju ticka (ChunkHolder.broadcastChanges),
	// pa klijent iskre crta po bloku prije rasta
	SpawnBoneMealParticles(Pos, Type, State, GBoneMealParticleCount);
	PerformBoneMeal(Pos, Type, State);

	// LevelEventHandler 1505: SoundEvents.BONE_MEAL_USE, glasnoca i visina 1 (sampleu jos one iz sounds.json)
	if (UBlockRegistry* Registry = UBlockRegistry::Get(this))
	{
		float Volume = 1.f;
		float Pitch = 1.f;
		if (USoundBase* Sound = Registry->GetEventSound(TEXT("item.bone_meal.use"), Volume, Pitch))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
		}
	}
	return true;
}

bool AVoxelWorld::IsValidBoneMealTarget(const FIntVector& Pos, EBlockType Type, uint16 State) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const FBoneMealRule& Rule = Def->BoneMeal;
	const FIntVector Up(0, 0, 1);
	switch (Rule.Type)
	{
	case EBoneMealType::Grass:
		// GrassBlock: iznad je zrak
		return GetBlockTypeAt(Pos + Up) == EBlockType::Air;

	case EBoneMealType::Grow:
	{
		// TallGrassBlock: izrasla dvostruka biljka opstaje na mjestu i iznad je zrak; ShortDryGrassBlock uvijek
		const FBlockDefinition* Grown = Registry->GetBlockDefinition(Rule.Block);
		if (!Grown || Grown->Behavior != EBlockBehavior::DoublePlant)
		{
			return true;
		}
		return CanBlockSurvive(Rule.Block, Grown->WithStatePropertyValue(0, TEXT("half"), TEXT("lower")), Pos)
			&& GetBlockTypeAt(Pos + Up) == EBlockType::Air;
	}

	case EBoneMealType::Spread:
		// BonemealableBlock.hasSpreadableNeighbourPos: vodoravni susjed je zrak i blok ondje opstaje
		for (const FIntVector& Side : GHorizontal)
		{
			if (GetBlockTypeAt(Pos + Side) == EBlockType::Air && CanBlockSurvive(Rule.Block, 0, Pos + Side))
			{
				return true;
			}
		}
		return false;

	case EBoneMealType::Drop:
		return true;

	case EBoneMealType::Below:
		// MangroveLeavesBlock, RootedDirtBlock: ispod je zrak
		return GetBlockTypeAt(Pos - Up) == EBlockType::Air;

	case EBoneMealType::Age:
		// MangrovePropaguleBlock: viseca koja jos nije odrasla (age 4). Stojeca raste u stablo
		// (SaplingBlock), kojeg igra nema, pa brasno na njoj ne radi nista.
		return Def->GetStatePropertyValue(State, TEXT("hanging")) == TEXT("true")
			&& Def->GetStatePropertyValue(State, TEXT("age")) != TEXT("4");

	case EBoneMealType::Feature:
		// BonemealableFeaturePlacerBlock: iznad je zrak
		return GetBlockTypeAt(Pos + Up) == EBlockType::Air;

	case EBoneMealType::Segment:
		// FlowerBedBlock: uvijek
		return true;

	case EBoneMealType::Multiface:
		// GlowLichenBlock: iz neke stranice se lisaj moze prosiriti (MultifaceSpreader.canSpreadInAnyDirection)
		for (int32 Start = 0; Start < 6; Start++)
		{
			for (int32 Spread = 0; Spread < 6; Spread++)
			{
				FIntVector Target;
				int32 TargetFace = INDEX_NONE;
				if (GetMultifaceSpreadTarget(*Def, Pos, State, Start, Spread, Target, TargetFace))
				{
					return true;
				}
			}
		}
		return false;

	case EBoneMealType::HangingMoss:
		// HangingMossBlock: ispod vrha niza je zrak
		return GetBlockTypeAt(GetHangingMossTip(Pos) - Up) == EBlockType::Air;

	case EBoneMealType::MossyCarpet:
		// MossyCarpetBlock: tepih s dnom na koji stane tepih sa svim stranicama koje mogu nastati
		return Def->GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true") && GetMossyCarpetTopper(*Def, Pos, []() { return true; }) >= 0;

	case EBoneMealType::Cocoa:
	case EBoneMealType::CaveVines:
	case EBoneMealType::Bamboo:
	case EBoneMealType::BambooSapling:
	case EBoneMealType::BigDripleaf:
	case EBoneMealType::BigDripleafStem:
	case EBoneMealType::SmallDripleaf:
		return IsValidCavePlantBoneMeal(Pos, *Def, State);

	default:
		return false;
	}
}

void AVoxelWorld::PerformBoneMeal(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	const FBoneMealRule& Rule = Def->BoneMeal;
	const FIntVector Up(0, 0, 1);
	switch (Rule.Type)
	{
	case EBoneMealType::Grass:
		GrowGrassBoneMeal(Pos);
		break;

	case EBoneMealType::Grow:
	{
		// TallGrassBlock: DoublePlantBlock.placeAt (donja polovica pa gornja); ShortDryGrassBlock: setBlockAndUpdate
		const FBlockDefinition* Grown = Registry->GetBlockDefinition(Rule.Block);
		if (Grown && Grown->Behavior == EBlockBehavior::DoublePlant)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, Rule.Block, Grown->WithStatePropertyValue(0, TEXT("half"), TEXT("lower")));
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, Rule.Block, Grown->WithStatePropertyValue(0, TEXT("half"), TEXT("upper")));
		}
		else
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, Rule.Block);
		}
		break;
	}

	case EBoneMealType::Spread:
	{
		// findSpreadableNeighbourPos: smjerovi izmijesani (Direction.Plane.shuffledCopy), prvi slobodni
		TArray<FIntVector> Sides(GHorizontal, UE_ARRAY_COUNT(GHorizontal));
		for (int32 Index = Sides.Num() - 1; Index > 0; Index--)
		{
			Sides.Swap(Index, BoneMealRandom.RandHelper(Index + 1));
		}
		for (const FIntVector& Side : Sides)
		{
			if (GetBlockTypeAt(Pos + Side) == EBlockType::Air && CanBlockSurvive(Rule.Block, 0, Pos + Side))
			{
				SetBlockType(Pos.X + Side.X, Pos.Y + Side.Y, Pos.Z, Rule.Block);
				break;
			}
		}
		break;
	}

	case EBoneMealType::Drop:
	{
		// TallFlowerBlock: Block.popResource(level, pos, new ItemStack(this)) - pomak do 0.25 bloka po osi
		const float Jitter = BlockSize * 0.25f;
		AItemDrop::SpawnItemDrop(this, UInventoryComponent::BlockTypeToItemType(Type), GridToWorld(Pos.X, Pos.Y, Pos.Z)
			+ FVector(FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter)));
		break;
	}

	case EBoneMealType::Below:
	{
		// MangroveLeavesBlock: createNewHangingPropagule (hanging, age 0); RootedDirtBlock: viseci korijen
		const FBlockDefinition* Grown = Registry->GetBlockDefinition(Rule.Block);
		uint16 GrownState = 0;
		for (const TPair<FString, FString>& Property : Rule.Properties)
		{
			GrownState = Grown ? Grown->WithStatePropertyValue(GrownState, Property.Key, Property.Value) : 0;
		}
		SetBlockType(Pos.X, Pos.Y, Pos.Z - 1, Rule.Block, GrownState);
		break;
	}

	case EBoneMealType::Age:
	{
		// MangrovePropaguleBlock: state.cycle(AGE)
		const int32 Age = FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("age")));
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("age"), FString::FromInt(Age + 1)));
		break;
	}

	case EBoneMealType::Feature:
		// BonemealableFeaturePlacerBlock.performBonemeal: feature na bloku iznad
		PlaceVegetationPatch(Pos + Up, Rule.Feature);
		break;

	case EBoneMealType::Segment:
	{
		// FlowerBedBlock.performBonemeal: komad vise (setBlock bez obavijesti susjeda), na cetiri ispusti sebe
		const int32 Amount = FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("flower_amount")));
		if (Amount < 4)
		{
			SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("flower_amount"), FString::FromInt(Amount + 1)));
		}
		else
		{
			const float Jitter = BlockSize * 0.25f;
			AItemDrop::SpawnItemDrop(this, UInventoryComponent::BlockTypeToItemType(Type), GridToWorld(Pos.X, Pos.Y, Pos.Z)
				+ FVector(FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter)));
		}
		break;
	}

	case EBoneMealType::Multiface:
		// GlowLichenBlock.performBonemeal
		SpreadMultifaceRandomly(*Def, Pos, State);
		break;

	case EBoneMealType::HangingMoss:
	{
		// HangingMossBlock.performBonemeal: ispod vrha nova mahovina s tip=true (setBlockAndUpdate), stari vrh
		// to vise nije (updateShape)
		const FIntVector Below = GetHangingMossTip(Pos) - Up;
		if (GetBlockTypeAt(Below) == EBlockType::Air)
		{
			SetBlockType(Below.X, Below.Y, Below.Z, Type, Def->WithStatePropertyValue(0, TEXT("tip"), TEXT("true")));
		}
		break;
	}

	case EBoneMealType::MossyCarpet:
	{
		// MossyCarpetBlock.performBonemeal: tepih iznad sa svim stranicama koje mogu nastati
		const int32 Topper = GetMossyCarpetTopper(*Def, Pos, []() { return true; });
		if (Topper >= 0)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, Type, (uint16)Topper);
		}
		break;
	}

	case EBoneMealType::Cocoa:
	case EBoneMealType::CaveVines:
	case EBoneMealType::Bamboo:
	case EBoneMealType::BambooSapling:
	case EBoneMealType::BigDripleaf:
	case EBoneMealType::BigDripleafStem:
	case EBoneMealType::SmallDripleaf:
		PerformCavePlantBoneMeal(Pos, *Def, State);
		break;

	default:
		break;
	}
}

void AVoxelWorld::GrowGrassBoneMeal(const FIntVector& Pos)
{
	// GrassBlock.performBonemeal: 128 pokusaja. Pokusaj i krene iznad bloka i napravi i / 16 koraka
	// (x i z za -1..1, y za (nextInt(3) - 1) * nextInt(3) / 2); prekine se kad ispod nije travnati blok ili
	// je celija puna kocka. Na niskoj travi je 1 od 10 da i ona dobije brasno. U praznu celiju ide u 1 od 8
	// cvijet bioma, inace niska trava (placed_feature/grass_bonemeal: single_piece_of_grass).
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType GrassType = GetBlockTypeAt(Pos);
	const FIntVector Up(0, 0, 1);
	for (int32 Attempt = 0; Attempt < 128; Attempt++)
	{
		FIntVector Cell = Pos + Up;
		bool bBlocked = false;
		for (int32 Step = 0; Step < Attempt / 16; Step++)
		{
			const int32 DX = BoneMealRandom.RandHelper(3) - 1;
			const int32 DUp = (BoneMealRandom.RandHelper(3) - 1) * BoneMealRandom.RandHelper(3) / 2;
			const int32 DZ = BoneMealRandom.RandHelper(3) - 1;
			Cell += FIntVector(DX, DZ, DUp);
			if (GetBlockTypeAt(Cell - Up) != GrassType || IsCollisionFullBlock(Cell))
			{
				bBlocked = true;
				break;
			}
		}
		if (bBlocked)
		{
			continue;
		}

		const EBlockType Here = GetBlockTypeAt(Cell);
		if (Here == EBlockType::ShortGrass && BoneMealRandom.RandHelper(10) == 0)
		{
			const uint16 HereState = GetBlockStateAt(Cell);
			if (IsValidBoneMealTarget(Cell, Here, HereState))
			{
				PerformBoneMeal(Cell, Here, HereState);
			}
		}
		if (Here != EBlockType::Air)
		{
			continue;
		}

		if (BoneMealRandom.RandHelper(8) == 0)
		{
			const EBlockType Flower = PickBoneMealFlower(GetBiomeAt(Cell.X, Cell.Y).Name, Cell);
			if (Flower != EBlockType::Air)
			{
				PlaceFeatureBlock(Cell, Flower);
			}
		}
		else if (Registry && Registry->GetBlockDefinition(EBlockType::ShortGrass))
		{
			PlaceFeatureBlock(Cell, EBlockType::ShortGrass);
		}
	}
}

EBlockType AVoxelWorld::PickBoneMealFlower(FName Biome, const FIntVector& Pos)
{
	// BiomeGenerationSettings.getFlowerFeatures bioma iz jara (worldgen/biome/<biom>.json): ravnica ima
	// flower_plain, pustinja i ocean flower_default, kameni vrhovi nijedan. Iz popisa se uzme nextInt(size).
	if (Biome == TEXT("Plains"))
	{
		BoneMealRandom.RandHelper(1);  // nextInt(size) popisa od jednog cvijeca
		// NoiseThresholdProvider: sum ispod -0.8 - tulipan; inace 0.33333334 jedan od pet "high", inace maslacak
		static const EBlockType Low[] = { EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip };
		static const EBlockType High[] = { EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower };
		if (PlainsFlowerNoise(Pos) < -0.8)
		{
			return Low[BoneMealRandom.RandHelper(UE_ARRAY_COUNT(Low))];
		}
		if (BoneMealRandom.FRand() < 0.33333334f)
		{
			return High[BoneMealRandom.RandHelper(UE_ARRAY_COUNT(High))];
		}
		return EBlockType::Dandelion;
	}
	if (Biome == TEXT("Desert") || Biome == TEXT("Ocean"))
	{
		// flower_default: weighted_state_provider, mak tezine 2 i maslacak tezine 1
		BoneMealRandom.RandHelper(1);  // nextInt(size) popisa od jednog cvijeca
		return BoneMealRandom.RandHelper(3) < 2 ? EBlockType::Poppy : EBlockType::Dandelion;
	}
	return EBlockType::Air;
}

bool AVoxelWorld::PlaceFeatureBlock(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	// SimpleBlockFeature.place: blok samo gdje opstaje; dvostruka biljka samo ako je iznad zrak (placeAt), blijedi
	// tepih kao MossyCarpetBlock.placeAt
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !CanBlockSurvive(Type, State, Pos))
	{
		return false;
	}
	if (Def->Behavior == EBlockBehavior::MossyCarpet)
	{
		// MossyCarpetBlock.placeAt: tepih sa stranicama, na njemu tepih sa stranicama po 50 %, pa stranice tepiha
		// ispod jos jednom (iznad je sada tepih bez dna)
		const uint16 Placed = GetFacesUpdatedState(*Def, Pos, State, /*bCreateSides=*/true);
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, Placed);
		const int32 Topper = GetMossyCarpetTopper(*Def, Pos, [this]() { return BoneMealRandom.RandHelper(2) != 0; });
		if (Topper >= 0)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, Type, (uint16)Topper);
			SetBlockStateAt(Pos, GetFacesUpdatedState(*Def, Pos, Placed, /*bCreateSides=*/true));
		}
		return true;
	}
	if (Def->Behavior == EBlockBehavior::DoublePlant)
	{
		if (GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) != EBlockType::Air)
		{
			return false;
		}
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, Def->WithStatePropertyValue(State, TEXT("half"), TEXT("lower")));
		SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, Type, Def->WithStatePropertyValue(State, TEXT("half"), TEXT("upper")));
		return true;
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
	return true;
}

TArray<FIntVector> AVoxelWorld::PlaceVegetationPatch(const FIntVector& Origin, const FBoneMealFeature& Feature)
{
	// Prepisano iz bytecodea VegetationPatchFeature (place, placeGroundPatch, placeGround, distributeVegetation)
	// za povrsinu floor: smjer povrsine je dolje, suprotni gore
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	FRandomStream& Random = BoneMealRandom;
	const FIntVector Down(0, 0, -1);
	const FIntVector Up(0, 0, 1);
	// IntProvider.sample: stalna vrijednost ne trosi slucajnost, uniform je nextIntBetweenInclusive
	const auto Sample = [&Random](const FIntPoint& Range)
	{
		return Range.X == Range.Y ? Range.X : Range.X + Random.RandHelper(Range.Y - Range.X + 1);
	};
	const auto IsAir = [this](const FIntVector& Pos) { return GetBlockTypeAt(Pos) == EBlockType::Air; };

	TArray<FIntVector> Surface;
	if (!Registry)
	{
		return Surface;
	}
	const int32 RadiusX = Sample(Feature.XZRadius) + 1;
	const int32 RadiusY = Sample(Feature.XZRadius) + 1;
	for (int32 X = -RadiusX; X <= RadiusX; X++)
	{
		const bool bXEdge = X == -RadiusX || X == RadiusX;
		for (int32 Y = -RadiusY; Y <= RadiusY; Y++)
		{
			const bool bYEdge = Y == -RadiusY || Y == RadiusY;
			const bool bCorner = bXEdge && bYEdge;
			const bool bEdgeNotCorner = (bXEdge || bYEdge) && !bCorner;
			// Kutovi nikad, ostali rubni stupci uz extraEdgeColumnChance
			if (bCorner || (bEdgeNotCorner && (Feature.ExtraEdgeColumnChance == 0.f || Random.FRand() > Feature.ExtraEdgeColumnChance)))
			{
				continue;
			}
			// Stupac: niz kroz zrak do tla, pa gore kroz puno do zraka, najvise verticalRange koraka svaki put
			FIntVector Pos = Origin + FIntVector(X, Y, 0);
			for (int32 Step = 0; IsAir(Pos) && Step < Feature.VerticalRange; Step++)
			{
				Pos += Down;
			}
			for (int32 Step = 0; !IsAir(Pos) && Step < Feature.VerticalRange; Step++)
			{
				Pos += Up;
			}
			const FIntVector Below = Pos + Down;
			if (!IsAir(Pos) || !IsFaceSturdy(Below, Up))
			{
				continue;
			}
			const int32 Depth = Sample(Feature.Depth)
				+ (Feature.ExtraBottomBlockChance > 0.f && Random.FRand() < Feature.ExtraBottomBlockChance ? 1 : 0);

			// placeGround: podloga prema dolje; vec postavljena podloga se preskace, a blok koji se ne smije
			// zamijeniti prekida (uspjeh ako je barem jedan sloj prosao)
			FIntVector Ground = Below;
			bool bPlaced = true;
			for (int32 Layer = 0; Layer < Depth; Layer++)
			{
				const EBlockType Existing = GetBlockTypeAt(Ground);
				if (Existing == Feature.Ground)
				{
					continue;
				}
				if (!Registry->HasBlockTag(Existing, FName(*Feature.ReplaceableTag)))
				{
					bPlaced = Layer != 0;
					break;
				}
				SetBlockType(Ground.X, Ground.Y, Ground.Z, Feature.Ground);
				Ground += Down;
			}
			if (bPlaced)
			{
				Surface.Add(Below);
			}
		}
	}

	// distributeVegetation: simple_block iznad podloge, biljka po tezini (weighted_state_provider)
	int32 TotalWeight = 0;
	for (const FBoneMealVegetation& Plant : Feature.Vegetation)
	{
		TotalWeight += Plant.Weight;
	}
	for (const FIntVector& Pos : Surface)
	{
		if (Feature.VegetationChance <= 0.f || Random.FRand() >= Feature.VegetationChance || TotalWeight <= 0)
		{
			continue;
		}
		int32 Pick = Random.RandHelper(TotalWeight);
		const FBoneMealVegetation* Chosen = nullptr;
		for (const FBoneMealVegetation& Plant : Feature.Vegetation)
		{
			Pick -= Plant.Weight;
			if (Pick < 0)
			{
				Chosen = &Plant;
				break;
			}
		}
		if (!Chosen || Chosen->Block == EBlockType::Air)
		{
			continue;
		}
		const FBlockDefinition* PlantDef = Registry->GetBlockDefinition(Chosen->Block);
		uint16 State = 0;
		for (const TPair<FString, FString>& Property : Chosen->Properties)
		{
			State = PlantDef ? PlantDef->WithStatePropertyValue(State, Property.Key, Property.Value) : 0;
		}
		PlaceFeatureBlock(Pos + Up, Chosen->Block, State);
	}
	return Surface;
}

bool AVoxelWorld::IsCollisionFullBlock(const FIntVector& Pos) const
{
	// Kolizija po stanju (iz dumpa) je puna kocka ako jedna kutija pokriva celiju; blok bez modela s
	// kolizijom je kocka; blok s modelom (dvostruka ploca) gleda obris svog modela
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->bHasCollision)
	{
		return false;
	}
	const auto IsFull = [](const FBox& Box, double Half)
	{
		return Box.Min.GetMax() <= -Half + 1e-3 && Box.Max.GetMin() >= Half - 1e-3;
	};
	const uint16 State = GetBlockStateAt(Pos);
	if (Def->StateCollision.IsValidIndex(State))
	{
		for (const FBox& Box : Def->StateCollision[State])
		{
			if (IsFull(Box, 0.5))
			{
				return true;
			}
		}
		return false;
	}
	if (Def->Models.Num() == 0)
	{
		return true;
	}
	return IsFull(GetModelShape(*Def, Def->GetStateModel(State)), BlockSize * 0.5);
}

void AVoxelWorld::SpawnBoneMealParticles(const FIntVector& Pos, EBlockType Type, uint16 State, int32 Count)
{
	// BoneMealItem.addGrowthParticles: NEIGHBOR_SPREADER (travnati blok) iznad bloka 3 * Count iskri u
	// kvadru 6 x 1 x 6, samo nad blokom koji nije zrak; GROWER (ostali) Count iskri u celiji, do vrha
	// obrisa (spawnParticleInBlock). getParticlePos: travnati blok iznad, lisce mangrove i korijen ispod.
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || Def->BoneMeal.Type == EBoneMealType::None)
	{
		return;
	}
	const bool bSpreader = Def->BoneMeal.Type == EBoneMealType::Grass || Def->BoneMeal.Type == EBoneMealType::Feature;
	const FIntVector Cell = bSpreader ? Pos + FIntVector(0, 0, 1)
		: Def->BoneMeal.Type == EBoneMealType::Below ? Pos - FIntVector(0, 0, 1) : Pos;

	double Spread = 3.0;
	double Height = 1.0;
	bool bAllowInAir = false;
	int32 Particles = Count * 3;
	if (!bSpreader)
	{
		// spawnParticleInBlock: visina je 1 nad zrakom, inace vrh obrisa bloka (Minecraftov getShape.max(Y))
		Spread = 0.5;
		bAllowInAir = true;
		Particles = Count;
		const EBlockType CellType = GetBlockTypeAt(Cell);
		if (CellType != EBlockType::Air)
		{
			const FBox Shape = GetBlockOutlineBox(CellType, Cell == Pos ? State : GetBlockStateAt(Cell));
			Height = Shape.Max.Z / BlockSize + 0.5;
		}
	}

	// ParticleUtils.spawnParticles: brzina nextGaussian * 0.02 po osi; x i z od kuta celije + 0.5 - spread
	// do + 0.5 + spread, y od dna celije do + height. Minecraftov kut celije je nase srediste - 0.5.
	for (int32 Index = 0; Index < Particles; Index++)
	{
		const double VX = NextGaussian(ParticleRandom) * 0.02;
		const double VUp = NextGaussian(ParticleRandom) * 0.02;
		const double VZ = NextGaussian(ParticleRandom) * 0.02;
		// Redom kao u Minecraftu: x, y (nas Z), z (nas Y)
		const double X = Cell.X - Spread + ParticleRandom.FRand() * Spread * 2.0;
		const double Z = Cell.Z - 0.5 + ParticleRandom.FRand() * Height;
		const double Y = Cell.Y - Spread + ParticleRandom.FRand() * Spread * 2.0;
		const FVector At(X, Y, Z);
		if (!bAllowInAir)
		{
			const FIntVector Containing(FMath::FloorToInt(At.X + 0.5), FMath::FloorToInt(At.Y + 0.5), FMath::FloorToInt(At.Z + 0.5));
			if (GetBlockTypeAt(Containing - FIntVector(0, 0, 1)) == EBlockType::Air)
			{
				continue;
			}
		}
		SpawnBlockParticle(2, At, FVector(VX, VZ, VUp));
	}
}

// === voxel.bonemealtest ===

float AVoxelWorld::RunBoneMealTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[BONEMEAL] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BONEMEAL] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto BlockName = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};
	EnsureParticleComponents();
	const auto ResetParticles = [this]()
	{
		for (TArray<FBlockParticle>& Particles : BlockParticles)
		{
			Particles.Reset();
		}
	};
	BoneMealRandom.Initialize(6203);

	// 1. Podaci: pravilo brasna po klasi bloka; dvostruke trave, cvijece, sadnice i azaleja ga nemaju; korijen
	//    (RootedDirt) pusti viseci korijen (dio 6e)
	{
		struct FExpected { EBlockType Type; EBoneMealType Rule; EBlockType Block; };
		const FExpected Expected[] = {
			{ EBlockType::Grass, EBoneMealType::Grass, EBlockType::Air },
			{ EBlockType::ShortGrass, EBoneMealType::Grow, EBlockType::TallGrass },
			{ EBlockType::Fern, EBoneMealType::Grow, EBlockType::LargeFern },
			{ EBlockType::ShortDryGrass, EBoneMealType::Grow, EBlockType::TallDryGrass },
			{ EBlockType::Bush, EBoneMealType::Spread, EBlockType::Bush },
			{ EBlockType::FireflyBush, EBoneMealType::Spread, EBlockType::FireflyBush },
			{ EBlockType::TallDryGrass, EBoneMealType::Spread, EBlockType::ShortDryGrass },
			{ EBlockType::Sunflower, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::Lilac, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::RoseBush, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::Peony, EBoneMealType::Drop, EBlockType::Air },
			{ EBlockType::MangroveLeaves, EBoneMealType::Below, EBlockType::MangrovePropagule },
			{ EBlockType::MangrovePropagule, EBoneMealType::Age, EBlockType::Air },
			{ EBlockType::TallGrass, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::LargeFern, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::PitcherPlant, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::Poppy, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::DeadBush, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::OakSapling, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::Azalea, EBoneMealType::None, EBlockType::Air },
			{ EBlockType::RootedDirt, EBoneMealType::Below, EBlockType::HangingRoots },
			{ EBlockType::Dirt, EBoneMealType::None, EBlockType::Air },
		};
		TArray<FString> Wrong;
		int32 WithRule = 0;
		for (const FExpected& Case : Expected)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Case.Type);
			if (!Def || Def->BoneMeal.Type != Case.Rule || (Case.Block != EBlockType::Air && Def->BoneMeal.Block != Case.Block))
			{
				Wrong.Add(BlockName(Case.Type));
			}
			WithRule += Case.Rule != EBoneMealType::None ? 1 : 0;
		}
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: pravilo brasna za %d blokova, bez pravila %d, krivih %d%s%s"),
			WithRule, (int32)UE_ARRAY_COUNT(Expected) - WithRule, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Predmeti, recepti i zvuk: kost daje 3 brasna, blok kosti 9, devet brasna blok kosti, brasno bijelu boju
	{
		const EItemType N = EItemType::None, M = EItemType::BoneMeal;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString FromBone = Made({ EItemType::Bone, N, N, N }, 2);
		const FString FromBlock = Made({ N, EItemType::BoneBlock, N, N }, 2);
		const FString ToBlock = Made({ M, M, M, M, M, M, M, M, M }, 3);
		const FString ToDye = Made({ N, N, M, N }, 2);
		float Volume = 0.f;
		float Pitch = 0.f;
		const bool bSound = Registry->GetEventSound(TEXT("item.bone_meal.use"), Volume, Pitch) != nullptr;
		const bool bItems = Registry->GetItemDefinition(EItemType::BoneMeal) && Registry->GetItemDefinition(EItemType::Bone);
		Check(bItems && FromBone == TEXT("BoneMeal x3") && FromBlock == TEXT("BoneMeal x9") && ToBlock == TEXT("BoneBlock x1")
			&& ToDye == TEXT("WhiteDye x1") && bSound,
			FString::Printf(TEXT("predmeti %s; recepti: kost %s (BoneMeal x3), blok kosti %s (BoneMeal x9), 9 brasna %s (BoneBlock x1), brasno %s (WhiteDye x1); zvuk item.bone_meal.use %s"),
				bItems ? TEXT("postoje") : TEXT("NEMA"), *FromBone, *FromBlock, *ToBlock, *ToDye, bSound ? TEXT("ima") : TEXT("NEMA")));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	TArray<FIntVector> Built;
	const auto Set = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [this, &Built]()
	{
		// Odozgo prema dolje i sve sto je izraslo iznad sagradenog (visoka trava, sadnica ispod lisca)
		TSet<FIntVector> Cells;
		for (const FIntVector& Pos : Built)
		{
			for (int32 DZ = -1; DZ <= 2; DZ++)
			{
				Cells.Add(Pos + FIntVector(0, 0, DZ));
			}
		}
		TArray<FIntVector> Sorted = Cells.Array();
		Sorted.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Sorted)
		{
			if (GetBlockTypeAt(Pos) != EBlockType::Air)
			{
				SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		Built.Reset();
	};
	const auto Plant = [&](const FIntVector& Pos, EBlockType Ground, EBlockType Type, uint16 State = 0)
	{
		Set(Pos, Ground);
		Set(Pos + Up, Type, State);
	};

	// 3. Niska trava i paprat narastu u visoku travu i veliku paprat (obje polovice); 15 iskri u celiji do vrha
	//    obrisa niske trave (13 px); visoka trava nije meta; niska trava pod blokom nije meta i brasno ostaje
	{
		const FIntVector Pos = Base;
		Plant(Pos, EBlockType::Grass, EBlockType::ShortGrass);
		Plant(Pos + East * 2, EBlockType::Grass, EBlockType::Fern);
		Plant(Pos + East * 4, EBlockType::Grass, EBlockType::ShortGrass);
		Set(Pos + East * 4 + Up * 2, EBlockType::Stone);
		ResetParticles();
		const bool bGrass = ApplyBoneMeal(Pos + Up);
		int32 Outside = 0;
		for (const FBlockParticle& Particle : BlockParticles[2])
		{
			const FVector Local = Particle.Position - FVector(Pos + Up);
			// Obris niske trave iz dumpa: [2, 0, 2, 14, 13, 14]
			Outside += FMath::Abs(Local.X) > 0.5 || FMath::Abs(Local.Y) > 0.5 || Local.Z < -0.5 || Local.Z > -0.5 + 13.0 / 16.0 + 1e-6 ? 1 : 0;
		}
		const int32 GrowerParticles = BlockParticles[2].Num();
		const FString Grass = BlockName(GetBlockTypeAt(Pos + Up)) + TEXT(" ") + Property(Pos + Up, TEXT("half")) + TEXT("/")
			+ BlockName(GetBlockTypeAt(Pos + Up * 2)) + TEXT(" ") + Property(Pos + Up * 2, TEXT("half"));
		const bool bFern = ApplyBoneMeal(Pos + East * 2 + Up);
		const bool bFernGrown = GetBlockTypeAt(Pos + East * 2 + Up) == EBlockType::LargeFern && GetBlockTypeAt(Pos + East * 2 + Up * 2) == EBlockType::LargeFern;
		const bool bTallAgain = ApplyBoneMeal(Pos + Up);
		const bool bCovered = ApplyBoneMeal(Pos + East * 4 + Up);
		const bool bCoveredStays = GetBlockTypeAt(Pos + East * 4 + Up) == EBlockType::ShortGrass;
		Check(bGrass && Grass == TEXT("TallGrass lower/TallGrass upper") && GrowerParticles == 15 && Outside == 0 && bFern && bFernGrown
			&& !bTallAgain && !bCovered && bCoveredStays,
			FString::Printf(TEXT("niska trava: %s, postala %s; iskri %d (15), izvan celije i obrisa %d (0); paprat %s; visoka trava %s; pod kamenom %s, ostala %s"),
				bGrass ? TEXT("brasno potroseno") : TEXT("NIJE POTROSENO"), *Grass, GrowerParticles, Outside,
				bFernGrown ? TEXT("velika paprat") : TEXT("NIJE NARASLA"), bTallAgain ? TEXT("POTROSILA") : TEXT("nije meta"),
				bCovered ? TEXT("POTROSILA") : TEXT("nije meta"), bCoveredStays ? TEXT("niska trava") : TEXT("NESTALA")));
		ClearAll();
	}

	// 4. Grm i grm s krijesnicama se sire na slobodnog susjeda gdje opstaju (zemlja ispod); bez takvog nisu meta.
	//    Niska suha trava naraste u visoku (bez uvjeta), visoka suha trava siri nisku na pijesak
	{
		const FIntVector Pos = Base + North * 3;
		Plant(Pos, EBlockType::Grass, EBlockType::Bush);
		Set(Pos + East, EBlockType::Grass);
		const bool bSpread = ApplyBoneMeal(Pos + Up);
		const bool bNewBush = GetBlockTypeAt(Pos + East + Up) == EBlockType::Bush;
		const bool bSecond = ApplyBoneMeal(Pos + Up);
		const bool bFull = ApplyBoneMeal(Pos + East + Up);

		const FIntVector Firefly = Pos + East * 4;
		Plant(Firefly, EBlockType::Dirt, EBlockType::FireflyBush);
		Set(Firefly - North, EBlockType::Dirt);
		const bool bFirefly = ApplyBoneMeal(Firefly + Up) && GetBlockTypeAt(Firefly - North + Up) == EBlockType::FireflyBush;

		const FIntVector Dry = Pos + East * 8;
		Plant(Dry, EBlockType::Sand, EBlockType::ShortDryGrass);
		const bool bShortDry = ApplyBoneMeal(Dry + Up) && GetBlockTypeAt(Dry + Up) == EBlockType::TallDryGrass;
		Set(Dry + East, EBlockType::Sand);
		const bool bTallDry = ApplyBoneMeal(Dry + Up) && GetBlockTypeAt(Dry + East + Up) == EBlockType::ShortDryGrass
			&& GetBlockTypeAt(Dry + Up) == EBlockType::TallDryGrass;
		Check(bSpread && bNewBush && !bSecond && !bFull && bFirefly && bShortDry && bTallDry,
			FString::Printf(TEXT("sirenje: grm %s, novi grm %s; drugi put %s, novi grm %s; krijesnice %s; niska suha trava %s; visoka suha trava %s"),
				bSpread ? TEXT("potrosio") : TEXT("NIJE POTROSIO"), bNewBush ? TEXT("na susjedu sa zemljom") : TEXT("NEMA"),
				bSecond ? TEXT("POTROSIO") : TEXT("nije meta (nema susjeda sa zemljom)"), bFull ? TEXT("POTROSIO") : TEXT("nije meta"),
				bFirefly ? TEXT("rasirene") : TEXT("NISU"), bShortDry ? TEXT("postala visoka") : TEXT("NIJE"),
				bTallDry ? TEXT("rasirila nisku") : TEXT("NIJE")));
		ClearAll();
	}

	// 5. Dvostruko cvijece ispusti svoj predmet, za klik na bilo koju polovicu, i ostane
	{
		const FIntVector Pos = Base + North * 6;
		Set(Pos, EBlockType::Grass);
		const FVector LookDown(0.3, 0.1, -0.95);
		const bool bPlaced = PlaceItemAt(Pos + Up, EItemType::Sunflower, Up, LookDown);
		Built.Add(Pos + Up);
		NewDrops();
		const bool bLower = ApplyBoneMeal(Pos + Up);
		const bool bUpper = ApplyBoneMeal(Pos + Up * 2);
		const TMap<EItemType, int32> Drops = NewDrops();
		const bool bStays = GetBlockTypeAt(Pos + Up) == EBlockType::Sunflower && GetBlockTypeAt(Pos + Up * 2) == EBlockType::Sunflower;
		Check(bPlaced && bLower && bUpper && Drops.FindRef(EItemType::Sunflower) == 2 && Drops.Num() == 1 && bStays,
			FString::Printf(TEXT("suncokret: donja %s, gornja %s, ispalo suncokreta %d (2), drugog %d (0), suncokret %s"),
				bLower ? TEXT("potrosila") : TEXT("NE"), bUpper ? TEXT("potrosila") : TEXT("NE"), Drops.FindRef(EItemType::Sunflower),
				Drops.Num() - (Drops.Contains(EItemType::Sunflower) ? 1 : 0), bStays ? TEXT("ostao") : TEXT("NESTAO")));
		ClearAll();
	}

	// 6. Mangrova: lisce nad zrakom pusti visecu sadnicu (age 0), koja brasnom odraste do 4; iskre su ispod
	//    lisca. Stojeca sadnica mangrove, hrastova sadnica i azaleja nisu mete (stablo); korijen pusti viseci korijen
	{
		const FIntVector Leaves = Base + North * 9 + Up * 4;
		Set(Leaves, EBlockType::MangroveLeaves);
		ResetParticles();
		const bool bHung = ApplyBoneMeal(Leaves);
		const FIntVector Hanging = Leaves - Up;
		int32 Outside = 0;
		for (const FBlockParticle& Particle : BlockParticles[2])
		{
			const FVector Local = Particle.Position - FVector(Hanging);
			Outside += FMath::Abs(Local.X) > 0.5 || FMath::Abs(Local.Y) > 0.5 || FMath::Abs(Local.Z) > 0.5 ? 1 : 0;
		}
		const int32 LeafParticles = BlockParticles[2].Num();
		const FString Start = BlockName(GetBlockTypeAt(Hanging)) + TEXT(" hanging=") + Property(Hanging, TEXT("hanging")) + TEXT(" age=") + Property(Hanging, TEXT("age"));
		int32 Grown = 0;
		while (Grown < 6 && ApplyBoneMeal(Hanging))
		{
			Grown++;
		}
		const FString Age = Property(Hanging, TEXT("age"));
		const bool bLeavesAgain = ApplyBoneMeal(Leaves);

		const FIntVector Ground = Base + North * 9;
		const FBlockDefinition* Propagule = Registry->GetBlockDefinition(EBlockType::MangrovePropagule);
		Plant(Ground, EBlockType::Grass, EBlockType::MangrovePropagule, Propagule ? Propagule->WithStatePropertyValue(0, TEXT("age"), TEXT("4")) : 0);
		Plant(Ground + East * 2, EBlockType::Grass, EBlockType::OakSapling);
		Plant(Ground + East * 4, EBlockType::Grass, EBlockType::Azalea);
		Set(Ground + East * 6 + Up * 2, EBlockType::RootedDirt);
		const bool bTrees = ApplyBoneMeal(Ground + Up) || ApplyBoneMeal(Ground + East * 2 + Up) || ApplyBoneMeal(Ground + East * 4 + Up);
		const bool bRoots = ApplyBoneMeal(Ground + East * 6 + Up * 2) && GetBlockTypeAt(Ground + East * 6 + Up) == EBlockType::HangingRoots
			&& !ApplyBoneMeal(Ground + East * 6 + Up * 2);
		Check(bHung && Start == TEXT("MangrovePropagule hanging=true age=0") && LeafParticles == 15 && Outside == 0 && Grown == 4 && Age == TEXT("4")
			&& !bLeavesAgain && !bTrees && bRoots,
			FString::Printf(TEXT("mangrova: lisce %s, ispod %s; iskri %d (15) u celiji ispod, izvan %d (0); odrasla %d puta (4), age %s (4); lisce iznad sadnice %s; stojeca, hrastova sadnica i azaleja %s; korijen pustio viseci korijen, pa nije meta %s"),
				bHung ? TEXT("potrosilo") : TEXT("NE"), *Start, LeafParticles, Outside, Grown, *Age,
				bLeavesAgain ? TEXT("POTROSILO") : TEXT("nije meta"), bTrees ? TEXT("NEKA POTROSILA") : TEXT("nisu mete"), bRoots ? TEXT("da") : TEXT("NE")));
		ClearAll();
	}

	// 7. Travnati blok: polje 15 x 15; brasno u sredini stvara nisku travu i cvijece bioma samo na travnatom bloku
	//    do 7 blokova od sredine; 45 iskri iznad, u kvadru 6 x 1 x 6; ponovljeno brasno pretvara dio niske trave
	//    u visoku. Travnati blok s blokom iznad nije meta.
	{
		const FIntVector Center = Base + North * 22;
		for (int32 DX = -7; DX <= 7; DX++)
		{
			for (int32 DY = -7; DY <= 7; DY++)
			{
				Set(Center + FIntVector(DX, DY, 0), EBlockType::Grass);
			}
		}
		const FName Biome = GetBiomeAt(Center.X, Center.Y).Name;
		const TSet<EBlockType> Allowed = Biome == TEXT("Plains")
			? TSet<EBlockType>{ EBlockType::Dandelion, EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower,
				EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip }
			: Biome == TEXT("StonyPeaks") ? TSet<EBlockType>{} : TSet<EBlockType>{ EBlockType::Poppy, EBlockType::Dandelion };

		ResetParticles();
		const bool bUsed = ApplyBoneMeal(Center);
		int32 Outside = 0;
		for (const FBlockParticle& Particle : BlockParticles[2])
		{
			const FVector Local = Particle.Position - FVector(Center + Up);
			Outside += FMath::Abs(Local.X) > 3.0 || FMath::Abs(Local.Y) > 3.0 || Local.Z < -0.5 || Local.Z > 0.5 ? 1 : 0;
		}
		const int32 SpreaderParticles = BlockParticles[2].Num();
		int32 MinLife = MAX_int32, MaxLife = 0;
		for (const FBlockParticle& Particle : BlockParticles[2])
		{
			MinLife = FMath::Min(MinLife, Particle.Lifetime);
			MaxLife = FMath::Max(MaxLife, Particle.Lifetime);
		}

		const auto Count = [&](int32& Short, int32& Flowers, int32& Tall, TArray<FString>& Bad)
		{
			Short = Flowers = Tall = 0;
			for (int32 DX = -8; DX <= 8; DX++)
			{
				for (int32 DY = -8; DY <= 8; DY++)
				{
					for (int32 DZ = 1; DZ <= 3; DZ++)
					{
						const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
						const EBlockType Type = GetBlockTypeAt(Pos);
						if (Type == EBlockType::Air)
						{
							continue;
						}
						const bool bOnField = FMath::Abs(DX) <= 7 && FMath::Abs(DY) <= 7;
						if (Type == EBlockType::ShortGrass && DZ == 1 && bOnField)
						{
							Short++;
						}
						else if (Allowed.Contains(Type) && DZ == 1 && bOnField)
						{
							Flowers++;
						}
						else if (Type == EBlockType::TallGrass && bOnField && (DZ == 1 || DZ == 2))
						{
							Tall += DZ == 1 ? 1 : 0;
						}
						else
						{
							Bad.Add(FString::Printf(TEXT("%s (%d,%d,%d)"), *BlockName(Type), DX, DY, DZ));
						}
					}
				}
			}
		};
		int32 Short = 0, Flowers = 0, Tall = 0;
		TArray<FString> Bad;
		Count(Short, Flowers, Tall, Bad);
		for (int32 Round = 0; Round < 4; Round++)
		{
			ApplyBoneMeal(Center + FIntVector(Round * 2 - 3, 2 - Round, 0));
		}
		int32 Short2 = 0, Flowers2 = 0, Tall2 = 0;
		Count(Short2, Flowers2, Tall2, Bad);
		Set(Center + FIntVector(7, 7, 1), EBlockType::Stone);
		const bool bCovered = ApplyBoneMeal(Center + FIntVector(7, 7, 0));
		Check(bUsed && SpreaderParticles == 45 && Outside == 0 && MinLife >= 20 && MaxLife <= 100 && Short > 0 && Bad.Num() == 0
			&& (Allowed.Num() == 0 ? Flowers2 == 0 : Flowers2 > 0) && Tall2 > 0 && !bCovered,
			FString::Printf(TEXT("travnati blok (biom %s): prvo brasno niske trave %d, cvijeca %d; nakon jos 4 niske %d, cvijeca %d, visoke trave %d; drugdje %d%s; iskri %d (45), izvan kvadra %d (0), trajanje %d..%d tickova (20..100); pod kamenom %s"),
				*Biome.ToString(), Short, Flowers, Short2, Flowers2, Tall2, Bad.Num(), Bad.Num() ? *(TEXT(": ") + FString::Join(Bad, TEXT(", "))) : TEXT(""),
				SpreaderParticles, Outside, MinLife, MaxLife, bCovered ? TEXT("POTROSIO") : TEXT("nije meta")));
		ResetParticles();

		// Prosjek 50 brasna na cistom polju prema simulaciji istog algoritma (20000 ponavljanja): niske trave
		// 17.7 (sd 3.1), cvijeca 2.87 (sd 1.63) u biomu s cvijecem, inace 0; dopusteno odstupanje oko 3.4 sd prosjeka
		SetBlockType(Center.X + 7, Center.Y + 7, Center.Z + 1, EBlockType::Air);
		constexpr int32 Runs = 50;
		int32 ShortSum = 0, FlowerSum = 0;
		for (int32 Run = 0; Run < Runs; Run++)
		{
			for (int32 DX = -7; DX <= 7; DX++)
			{
				for (int32 DY = -7; DY <= 7; DY++)
				{
					for (int32 DZ = 2; DZ >= 1; DZ--)
					{
						const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
						if (GetBlockTypeAt(Pos) != EBlockType::Air)
						{
							SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
						}
					}
				}
			}
			ApplyBoneMeal(Center);
			TArray<FString> Ignored;
			Count(Short, Flowers, Tall, Ignored);
			ShortSum += Short;
			FlowerSum += Flowers;
		}
		ResetParticles();
		const double ShortMean = (double)ShortSum / Runs;
		const double FlowerMean = (double)FlowerSum / Runs;
		const double FlowerExpected = Allowed.Num() > 0 ? 2.87 : 0.0;
		Check(FMath::Abs(ShortMean - 17.7) < 1.5 && FMath::Abs(FlowerMean - FlowerExpected) < 0.8,
			FString::Printf(TEXT("travnati blok, prosjek %d brasna: niske trave %.2f (17.7 +- 1.5), cvijeca %.2f (%.2f +- 0.8)"),
				Runs, ShortMean, FlowerMean, FlowerExpected));
		ClearAll();
		for (int32 DX = -8; DX <= 8; DX++)
		{
			for (int32 DY = -8; DY <= 8; DY++)
			{
				for (int32 DZ = 3; DZ >= 1; DZ--)
				{
					const FIntVector Pos = Center + FIntVector(DX, DY, DZ);
					if (GetBlockTypeAt(Pos) != EBlockType::Air)
					{
						SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
					}
				}
			}
		}
		for (int32 DX = -7; DX <= 7; DX++)
		{
			for (int32 DY = -7; DY <= 7; DY++)
			{
				SetBlockType(Center.X + DX, Center.Y + DY, Center.Z, EBlockType::Air);
			}
		}
	}

	// 8. Cvijece po biomu: pustinja i ocean mak i maslacak 2 : 1; kameni vrhovi nista; ravnica po sumu - ispod
	//    -0.8 tulipani, inace 1/3 jedan od cetiri "high" cvijeta, ostalo maslacak
	{
		int32 Poppies = 0, Dandelions = 0, Other = 0;
		for (int32 Run = 0; Run < 30000; Run++)
		{
			const EBlockType Flower = PickBoneMealFlower(Run % 2 ? TEXT("Desert") : TEXT("Ocean"), FIntVector(Run, 0, 64));
			Poppies += Flower == EBlockType::Poppy ? 1 : 0;
			Dandelions += Flower == EBlockType::Dandelion ? 1 : 0;
			Other += Flower != EBlockType::Poppy && Flower != EBlockType::Dandelion ? 1 : 0;
		}
		const bool bPeaks = PickBoneMealFlower(TEXT("StonyPeaks"), FIntVector(0, 0, 64)) == EBlockType::Air;

		const TSet<EBlockType> Low = { EBlockType::OrangeTulip, EBlockType::RedTulip, EBlockType::PinkTulip, EBlockType::WhiteTulip };
		const TSet<EBlockType> High = { EBlockType::Poppy, EBlockType::AzureBluet, EBlockType::OxeyeDaisy, EBlockType::Cornflower };
		int32 LowCount = 0, HighCount = 0, Default = 0, Wrong = 0;
		TMap<EBlockType, int32> HighKinds;
		for (int32 X = -3000; X < 3000; X += 15)
		{
			for (int32 Y = -3000; Y < 3000; Y += 15)
			{
				const FIntVector Pos(X, Y, 64);
				const EBlockType Flower = PickBoneMealFlower(TEXT("Plains"), Pos);
				if (PlainsFlowerNoise(Pos) < -0.8)
				{
					LowCount += Low.Contains(Flower) ? 1 : 0;
					Wrong += Low.Contains(Flower) ? 0 : 1;
				}
				else if (High.Contains(Flower))
				{
					HighCount++;
					HighKinds.FindOrAdd(Flower)++;
				}
				else
				{
					Default += Flower == EBlockType::Dandelion ? 1 : 0;
					Wrong += Flower == EBlockType::Dandelion ? 0 : 1;
				}
			}
		}
		const float PoppyShare = Poppies / 30000.f;
		const float HighShare = (float)HighCount / FMath::Max(HighCount + Default, 1);
		Check(FMath::Abs(PoppyShare - 2.f / 3.f) < 0.015f && Other == 0 && bPeaks && Wrong == 0 && LowCount > 0
			&& FMath::Abs(HighShare - 1.f / 3.f) < 0.015f && HighKinds.Num() == 4,
			FString::Printf(TEXT("cvijece: pustinja i ocean mak %.3f (0.667), maslacak %d, drugo %d (0); kameni vrhovi %s; ravnica: tulipana %d (sum ispod -0.8), od ostalih 'high' %.3f (0.333) u %d vrste (4), maslacak %d, krivih %d (0)"),
				PoppyShare, Dandelions, Other, bPeaks ? TEXT("nista") : TEXT("CVIJET"), LowCount, HighShare, HighKinds.Num(), Default, Wrong));
	}

	// 9. Iskre: materijal MI_ParticleGlint, instance prate broj iskri, brzina se smanjuje 0.99 po ticku
	{
		ResetParticles();
		SpawnBlockParticle(2, FVector(Base), FVector::ZeroVector);
		const FVector Before = BlockParticles[2][0].Velocity;
		StepBlockParticles();
		const FVector After = BlockParticles[2][0].Velocity;
		UpdateBlockParticleVisuals(0.f);
		UInstancedStaticMeshComponent* ISM = ParticleComponents[2];
		const int32 Instances = ISM ? ISM->GetInstanceCount() : -1;
		const FString Material = ISM && ISM->GetMaterial(0) ? ISM->GetMaterial(0)->GetName() : FString(TEXT("NEMA"));
		ResetParticles();
		UpdateBlockParticleVisuals(0.f);
		const int32 InstancesAfter = ISM ? ISM->GetInstanceCount() : -1;
		Check(Instances == 1 && InstancesAfter == 0 && Material == TEXT("MI_ParticleGlint") && After.Equals(Before * 0.99, 1e-9)
			&& Before.Size() < 0.01,
			FString::Printf(TEXT("iskre: instanci %d (1), nakon brisanja %d (0), materijal %s, brzina %.5f -> %.5f (x0.99)"),
				Instances, InstancesAfter, *Material, Before.Size(), After.Size()));
	}

	NewDrops();
	UE_LOG(LogVoxelBlocks, Warning, TEXT("[BONEMEAL] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
