// Kostano brasno (Docs/PLAN_AllBlocks.md, korak 6, dio 6c): BoneMealItem.useOn i growCrop, performBonemeal
// blokova koje igra ima (GrassBlock, TallGrassBlock, BushBlock, FireflyBushBlock, ShortDryGrassBlock,
// TallDryGrassBlock, TallFlowerBlock, MangroveLeavesBlock, MangrovePropaguleBlock, a u dijelu 6d
// BonemealableFeaturePlacerBlock s VegetationPatchFeature), iskre
// (BoneMealItem.addGrowthParticles, ParticleUtils). Prepisano iz bytecodea 1.21.11.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test je u Tests/BoneMealTest.cpp.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CaveGenerator.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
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
