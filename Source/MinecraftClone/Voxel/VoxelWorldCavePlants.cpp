// Biljke koje rastu bez neba (Docs/PLAN_AllBlocks.md, korak 6, dio 6f): kakao (CocoaBlock), spiljske vrijeze
// (CaveVinesBlock, CaveVinesPlantBlock s GrowingPlantHeadBlock i GrowingPlantBodyBlock), bambus i mladica bambusa
// (BambooStalkBlock, BambooSaplingBlock), veliki kapljicasti list i stabljika (BigDripleafBlock, BigDripleafStemBlock)
// te mali kapljicasti list (SmallDripleafBlock). Prepisano iz bytecodea 1.21.11. Oslonac je u CanBlockSurvive,
// a ovdje su postavljanje, promjene vrste po susjedima (updateShape), nasumicni i odgodeni tickovi, kostano
// brasno, branje bobica i nagib lista pod likom. Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test je u
// Tests/CavePlantTest.cpp.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "Sound/SoundBase.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** GrowingPlantHeadBlock.MAX_AGE */
	constexpr int32 GCaveVinesMaxAge = 25;

	/** CaveVinesBlock: konstruktor zadaje growPerTickProbability 0.1, a getGrowIntoState bobice s 0.11 */
	constexpr double GCaveVinesGrowChance = 0.1;
	constexpr float GCaveVinesBerryChance = 0.11f;

	/** BambooStalkBlock.MAX_HEIGHT */
	constexpr int32 GBambooMaxHeight = 16;

	/** BigDripleafBlock.canEntityTilt: lik stoji iznad 11 / 16 bloka */
	constexpr double GDripleafTiltHeight = 0.6875;

	/** BigDripleafBlock.DELAY_UNTIL_NEXT_TILT_STATE: unstable 10, partial 10, full 100, none -1 (nema ticka) */
	int32 TiltDelay(const FString& Tilt)
	{
		return Tilt == TEXT("unstable") || Tilt == TEXT("partial") ? 10 : Tilt == TEXT("full") ? 100 : -1;
	}

	bool IsCaveVines(EBlockType Type)
	{
		return Type == EBlockType::CaveVines || Type == EBlockType::CaveVinesPlant;
	}
}

bool AVoxelWorld::GetCavePlantPlacement(const FBlockDefinition& Def, const FIntVector& Pos, const TArray<FIntVector>& Directions,
	const FIntVector& Horizontal, EBlockType& OutType, uint16& OutState)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return false;
	}
	const FIntVector Up(0, 0, 1);
	OutType = Def.BlockType;
	OutState = 0;
	switch (Def.Behavior)
	{
	case EBlockBehavior::Cocoa:
		// CocoaBlock.getStateForPlacement: prvi vodoravni smjer s popisa (najblizi pogledu, kliknuta stranica prva)
		// u kojem kakao opstaje; facing pokazuje prema deblu
		for (const FIntVector& Direction : Directions)
		{
			if (Direction.Z != 0)
			{
				continue;
			}
			const uint16 Candidate = Def.WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction));
			if (CanBlockSurvive(Def.BlockType, Candidate, Pos))
			{
				OutState = Candidate;
				return true;
			}
		}
		return false;

	case EBlockBehavior::CaveVines:
		// GrowingPlantBlock.getStateForPlacement: ispod je vrijeza -> tijelo; inace vrh s nasumicnom starosti
		// (GrowingPlantHeadBlock.getStateForPlacement: nextInt(25))
		if (IsCaveVines(GetBlockTypeAt(Pos - Up)))
		{
			OutType = EBlockType::CaveVinesPlant;
			return true;
		}
		OutState = Def.WithStatePropertyValue(0, TEXT("age"), FString::FromInt(BlockTickRandom.RandHelper(GCaveVinesMaxAge)));
		return true;

	case EBlockBehavior::Bamboo:
	{
		// BambooStalkBlock.getStateForPlacement: na mladici bambus starosti 0, na bambusu bambus starosti 1 ako je
		// donji star, ispod bambusa bambus njegove starosti, inace mladica; bez podloge nista
		const EBlockType Below = GetBlockTypeAt(Pos - Up);
		if (!Registry->HasBlockTag(Below, TEXT("bamboo_plantable_on")))
		{
			return false;
		}
		const auto Age = [this, &Def](const FIntVector& At) { return Def.GetStatePropertyValue(GetBlockStateAt(At), TEXT("age")); };
		if (Below == EBlockType::BambooSapling)
		{
			return true;
		}
		if (Below == Def.BlockType)
		{
			OutState = Def.WithStatePropertyValue(0, TEXT("age"), Age(Pos - Up) != TEXT("0") ? TEXT("1") : TEXT("0"));
			return true;
		}
		if (GetBlockTypeAt(Pos + Up) == Def.BlockType)
		{
			OutState = Def.WithStatePropertyValue(0, TEXT("age"), Age(Pos + Up));
			return true;
		}
		OutType = EBlockType::BambooSapling;
		return true;
	}

	case EBlockBehavior::BigDripleaf:
	{
		// BigDripleafBlock.getStateForPlacement: na listu ili stabljici preuzme njihov smjer, inace gleda prema igracu
		const EBlockType Below = GetBlockTypeAt(Pos - Up);
		const FBlockDefinition* BelowDef = Registry->GetBlockDefinition(Below);
		const bool bOnDripleaf = BelowDef && (BelowDef->Behavior == EBlockBehavior::BigDripleaf || BelowDef->Behavior == EBlockBehavior::BigDripleafStem);
		const FString Facing = bOnDripleaf ? BelowDef->GetStatePropertyValue(GetBlockStateAt(Pos - Up), TEXT("facing"))
			: FString(BlockFacing::NameFromDirection(Horizontal * -1));
		OutState = Def.WithStatePropertyValue(0, TEXT("facing"), Facing);
		return true;
	}

	default:
		return false;
	}
}

bool AVoxelWorld::UpdateCavePlantShape(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const FIntVector Up(0, 0, 1);
	const EBlockType Above = GetBlockTypeAt(Pos + Up);
	const EBlockType Below = GetBlockTypeAt(Pos - Up);
	const FString Berries = Def->GetStatePropertyValue(State, TEXT("berries"));
	switch (Def->Behavior)
	{
	case EBlockBehavior::CaveVines:
	{
		// GrowingPlantHeadBlock.updateShape: ispod je vrijeza -> tijelo s bobicama vrha (updateBodyAfterConvertedFromHead)
		if (!IsCaveVines(Below))
		{
			return false;
		}
		const FBlockDefinition* Body = Registry->GetBlockDefinition(EBlockType::CaveVinesPlant);
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::CaveVinesPlant, Body ? Body->WithStatePropertyValue(0, TEXT("berries"), Berries) : 0);
		return true;
	}

	case EBlockBehavior::CaveVinesPlant:
	{
		// GrowingPlantBodyBlock.updateShape: ispod nije vrijeza -> vrh nasumicne starosti s bobicama tijela
		// (updateHeadAfterConvertedFromBody)
		if (IsCaveVines(Below))
		{
			return false;
		}
		const FBlockDefinition* Head = Registry->GetBlockDefinition(EBlockType::CaveVines);
		uint16 HeadState = Head ? Head->WithStatePropertyValue(0, TEXT("age"), FString::FromInt(BlockTickRandom.RandHelper(GCaveVinesMaxAge))) : 0;
		HeadState = Head ? Head->WithStatePropertyValue(HeadState, TEXT("berries"), Berries) : 0;
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::CaveVines, HeadState);
		return true;
	}

	case EBlockBehavior::BambooSapling:
		// BambooSaplingBlock.updateShape: bambus iznad -> mladica postane bambus (zadano stanje)
		if (Above != EBlockType::Bamboo)
		{
			return false;
		}
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Bamboo, 0);
		return true;

	case EBlockBehavior::Bamboo:
	{
		// BambooStalkBlock.updateShape: bambus iznad je stariji -> ovaj odraste (state.cycle(AGE))
		const FString Age = Def->GetStatePropertyValue(State, TEXT("age"));
		if (Above != Type || Age != TEXT("0") || Def->GetStatePropertyValue(GetBlockStateAt(Pos + Up), TEXT("age")) == TEXT("0"))
		{
			return false;
		}
		if (SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("age"), TEXT("1"))))
		{
			NotifyNeighborsChanged(Pos);
		}
		return true;
	}

	case EBlockBehavior::BigDripleaf:
	{
		// BigDripleafBlock.updateShape: list iznad -> ovaj postane stabljika istog smjera (withPropertiesOf)
		if (Above != Type)
		{
			return false;
		}
		const FBlockDefinition* Stem = Registry->GetBlockDefinition(EBlockType::BigDripleafStem);
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::BigDripleafStem,
			Stem ? Stem->WithStatePropertyValue(0, TEXT("facing"), Def->GetStatePropertyValue(State, TEXT("facing"))) : 0);
		return true;
	}

	default:
		return false;
	}
}

void AVoxelWorld::TickCocoa(const FIntVector& Pos, uint16 State)
{
	// CocoaBlock.randomTick: level.random.nextInt(5) == 0 i age < 2 -> age + 1 (setBlock s flagom 2, bez obavijesti)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Cocoa) : nullptr;
	if (!Def || BlockTickRandom.RandHelper(5) != 0)
	{
		return;
	}
	const int32 Age = FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("age")));
	if (Age < 2)
	{
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("age"), FString::FromInt(Age + 1)));
	}
}

void AVoxelWorld::TickCaveVines(const FIntVector& Pos, uint16 State)
{
	// GrowingPlantHeadBlock.randomTick: age < 25 i nextDouble() < 0.1 -> u zrak ispod (canGrowInto: isAir) dode vrh
	// starosti age + 1 (getGrowIntoState: cycle), a CaveVinesBlock mu doda bobice s 0.11 (setBlockAndUpdate). Stari
	// vrh tada postane tijelo (updateShape).
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::CaveVines) : nullptr;
	if (!Def)
	{
		return;
	}
	const int32 Age = FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("age")));
	if (Age >= GCaveVinesMaxAge || BlockTickRandom.FRand() >= GCaveVinesGrowChance)
	{
		return;
	}
	const FIntVector Below = Pos - FIntVector(0, 0, 1);
	if (!IsValidZ(Below.Z) || GetBlockTypeAt(Below) != EBlockType::Air)
	{
		return;
	}
	uint16 Grown = Def->WithStatePropertyValue(State, TEXT("age"), FString::FromInt(Age + 1));
	Grown = Def->WithStatePropertyValue(Grown, TEXT("berries"), BlockTickRandom.FRand() < GCaveVinesBerryChance ? TEXT("true") : TEXT("false"));
	SetBlockType(Below.X, Below.Y, Below.Z, EBlockType::CaveVines, Grown);
}

void AVoxelWorld::PlayCavePlantSound(const FIntVector& Pos, FName Event)
{
	// Level.playSound s visinom Mth.randomBetween(random, 0.8, 1.2) (CaveVines.use, BigDripleafBlock.playTiltSound);
	// visina i glasnoca samplea iz sounds.json se mnoze s njom
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	float Volume = 1.f;
	float Pitch = 1.f;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, Volume, Pitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch * FMath::FRandRange(0.8f, 1.2f));
	}
}

bool AVoxelWorld::HarvestCaveVines(const FIntVector& Pos)
{
	// CaveVines.use: s bobicama plijen tablice harvest/cave_vine (Block.popResource), zvuk branja i berries=false
	// (setBlock s flagom 2); bez bobica PASS
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && IsCaveVines(Type) ? Registry->GetBlockDefinition(Type) : nullptr;
	const uint16 State = GetBlockStateAt(Pos);
	if (!Def || Def->GetStatePropertyValue(State, TEXT("berries")) != TEXT("true"))
	{
		return false;
	}
	if (const FLootTable* Table = Registry->GetHarvestLootTable(TEXT("cave_vine")))
	{
		FRandomStream Random(FMath::Rand());
		FLootContext Context;
		Context.Block = Type;
		Context.State = State;
		Context.BlockDef = Def;
		Context.bHasEntity = true;
		Context.Random = &Random;
		TArray<FLootDrop> Drops;
		Table->GetRandomItems(Context, Drops);
		const float Jitter = BlockSize * 0.25f;
		for (const FLootDrop& Drop : Drops)
		{
			for (int32 Index = 0; Index < Drop.Count; Index++)
			{
				AItemDrop::SpawnItemDrop(this, Drop.Item, GridToWorld(Pos.X, Pos.Y, Pos.Z)
					+ FVector(FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter)));
			}
		}
	}
	PlayCavePlantSound(Pos, TEXT("block.cave_vines.pick_berries"));
	SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("berries"), TEXT("false")));
	return true;
}

int32 AVoxelWorld::GetBambooHeight(const FIntVector& Pos, int32 Direction) const
{
	// getHeightAboveUpToMax / getHeightBelowUpToMax: i < 16 i blok na pos +- (i + 1) je bambus
	int32 Height = 0;
	while (Height < GBambooMaxHeight && GetBlockTypeAt(Pos + FIntVector(0, 0, Direction * (Height + 1))) == EBlockType::Bamboo)
	{
		Height++;
	}
	return Height;
}

void AVoxelWorld::GrowBamboo(const FIntVector& Pos, uint16 State, int32 Age)
{
	// BambooStalkBlock.growBamboo (Age je visina stabljike): lisce novog vrha je malo iznad bambusa bez lisca, a
	// veliko iznad bambusa s liscem; tada blok ispod dobije malo, a dva ispod nikakvo. Novi vrh je star ako je
	// ovaj star ili je dva ispod bambus; stage 1 (prestaje rasti) od visine 11 u cetvrtini slucajeva i na 15
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Bamboo) : nullptr;
	if (!Def)
	{
		return;
	}
	const FIntVector Up(0, 0, 1);
	const FIntVector Below = Pos - Up;
	const FIntVector Below2 = Pos - Up * 2;
	const bool bBelowBamboo = GetBlockTypeAt(Below) == EBlockType::Bamboo;
	const bool bBelow2Bamboo = GetBlockTypeAt(Below2) == EBlockType::Bamboo;
	const uint16 BelowState = GetBlockStateAt(Below);
	const uint16 Below2State = GetBlockStateAt(Below2);
	const TCHAR* Leaves = TEXT("none");
	if (Age >= 1)
	{
		if (!bBelowBamboo || Def->GetStatePropertyValue(BelowState, TEXT("leaves")) == TEXT("none"))
		{
			Leaves = TEXT("small");
		}
		else
		{
			Leaves = TEXT("large");
			if (bBelow2Bamboo)
			{
				// setBlock s flagom 3: stanje i obavijest susjedima
				if (SetBlockStateAt(Below, Def->WithStatePropertyValue(BelowState, TEXT("leaves"), TEXT("small"))))
				{
					NotifyNeighborsChanged(Below);
				}
				if (SetBlockStateAt(Below2, Def->WithStatePropertyValue(Below2State, TEXT("leaves"), TEXT("none"))))
				{
					NotifyNeighborsChanged(Below2);
				}
			}
		}
	}
	const bool bOld = Def->GetStatePropertyValue(State, TEXT("age")) == TEXT("1") || bBelow2Bamboo;
	const bool bMature = (Age >= 11 && BoneMealRandom.FRand() < 0.25f) || Age == 15;
	uint16 Grown = Def->WithStatePropertyValue(0, TEXT("age"), bOld ? TEXT("1") : TEXT("0"));
	Grown = Def->WithStatePropertyValue(Grown, TEXT("leaves"), Leaves);
	Grown = Def->WithStatePropertyValue(Grown, TEXT("stage"), bMature ? TEXT("1") : TEXT("0"));
	SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Bamboo, Grown);
}

bool AVoxelWorld::CanPlaceBigDripleafAt(const FIntVector& Pos) const
{
	// BigDripleafBlock.canPlaceAt -> canReplace: zrak, voda (nije blok u igri) ili mali kapljicasti list
	const EBlockType Type = GetBlockTypeAt(Pos);
	return IsValidZ(Pos.Z) && (Type == EBlockType::Air || Type == EBlockType::SmallDripleaf);
}

void AVoxelWorld::PlaceBigDripleafWithRandomHeight(const FIntVector& Pos, const FString& Facing)
{
	// BigDripleafBlock.placeWithRandomHeight: visina Mth.nextInt(random, 2, 5) koliko celija od Pos prema gore ima
	// mjesta, stabljike do predzadnje, list na vrhu (BigDripleafStemBlock.place i BigDripleafBlock.place, flag 3)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Leaf = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	const FBlockDefinition* Stem = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleafStem) : nullptr;
	if (!Leaf || !Stem)
	{
		return;
	}
	const int32 Wanted = BoneMealRandom.RandRange(2, 5);
	int32 Free = 0;
	while (Free < Wanted && CanPlaceBigDripleafAt(Pos + FIntVector(0, 0, Free)))
	{
		Free++;
	}
	const int32 TopZ = Pos.Z + Free - 1;
	FIntVector Cursor = Pos;
	for (; Cursor.Z < TopZ; Cursor.Z++)
	{
		SetBlockType(Cursor.X, Cursor.Y, Cursor.Z, EBlockType::BigDripleafStem, Stem->WithStatePropertyValue(0, TEXT("facing"), Facing));
	}
	SetBlockType(Cursor.X, Cursor.Y, Cursor.Z, EBlockType::BigDripleaf, Leaf->WithStatePropertyValue(0, TEXT("facing"), Facing));
}

bool AVoxelWorld::IsValidCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State) const
{
	const FIntVector Up(0, 0, 1);
	switch (Def.BoneMeal.Type)
	{
	case EBoneMealType::Cocoa:
		// CocoaBlock.isValidBonemealTarget: age < 2
		return FCString::Atoi(*Def.GetStatePropertyValue(State, TEXT("age"))) < 2;

	case EBoneMealType::CaveVines:
		// CaveVinesBlock i CaveVinesPlantBlock.isValidBonemealTarget: jos nema bobica
		return Def.GetStatePropertyValue(State, TEXT("berries")) != TEXT("true");

	case EBoneMealType::Bamboo:
	{
		// BambooStalkBlock.isValidBonemealTarget: stabljika niza od 16 i vrh jos raste (stage 0)
		const int32 Above = GetBambooHeight(Pos, 1);
		const int32 Below = GetBambooHeight(Pos, -1);
		return Above + Below + 1 < GBambooMaxHeight && Def.GetStatePropertyValue(GetBlockStateAt(Pos + Up * Above), TEXT("stage")) != TEXT("1");
	}

	case EBoneMealType::BambooSapling:
		// BambooSaplingBlock.isValidBonemealTarget: iznad je zrak
		return GetBlockTypeAt(Pos + Up) == EBlockType::Air;

	case EBoneMealType::BigDripleaf:
		// BigDripleafBlock.isValidBonemealTarget: list moze narasti u celiju iznad
		return CanPlaceBigDripleafAt(Pos + Up);

	case EBoneMealType::BigDripleafStem:
	{
		// BigDripleafStemBlock.isValidBonemealTarget: BlockUtil.getTopConnectedBlock - stabljikama gore do lista,
		// a list moze narasti iznad sebe
		FIntVector Top = Pos;
		while (GetBlockTypeAt(Top) == EBlockType::BigDripleafStem)
		{
			Top += Up;
		}
		return GetBlockTypeAt(Top) == EBlockType::BigDripleaf && CanPlaceBigDripleafAt(Top + Up);
	}

	case EBoneMealType::SmallDripleaf:
		// SmallDripleafBlock.isValidBonemealTarget: uvijek
		return true;

	default:
		return false;
	}
}

void AVoxelWorld::PerformCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	const FIntVector Up(0, 0, 1);
	switch (Def.BoneMeal.Type)
	{
	case EBoneMealType::Cocoa:
		// CocoaBlock.performBonemeal: age + 1 (flag 2)
		SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("age"),
			FString::FromInt(FCString::Atoi(*Def.GetStatePropertyValue(State, TEXT("age"))) + 1)));
		break;

	case EBoneMealType::CaveVines:
		// performBonemeal: berries = true (flag 2)
		SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("berries"), TEXT("true")));
		break;

	case EBoneMealType::Bamboo:
	{
		// BambooStalkBlock.performBonemeal: 1 + nextInt(2) puta vrh naraste, dok je stabljika ispod 16, vrh u
		// stage 0 i iznad vrha zrak
		int32 Above = GetBambooHeight(Pos, 1);
		int32 Height = Above + GetBambooHeight(Pos, -1) + 1;
		const int32 Times = 1 + BoneMealRandom.RandHelper(2);
		for (int32 Index = 0; Index < Times; Index++)
		{
			const FIntVector Top = Pos + Up * Above;
			const uint16 TopState = GetBlockStateAt(Top);
			if (Height >= GBambooMaxHeight || Def.GetStatePropertyValue(TopState, TEXT("stage")) == TEXT("1")
				|| !IsValidZ(Top.Z + 1) || GetBlockTypeAt(Top + Up) != EBlockType::Air)
			{
				return;
			}
			GrowBamboo(Top, TopState, Height);
			Above++;
			Height++;
		}
		break;
	}

	case EBoneMealType::BambooSapling:
	{
		// BambooSaplingBlock.growBamboo: iznad bambus s malim liscem (flag 3); mladica tada postane bambus (updateShape)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Bamboo = Registry ? Registry->GetBlockDefinition(EBlockType::Bamboo) : nullptr;
		if (Bamboo)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Bamboo, Bamboo->WithStatePropertyValue(0, TEXT("leaves"), TEXT("small")));
		}
		break;
	}

	case EBoneMealType::BigDripleaf:
	case EBoneMealType::BigDripleafStem:
	{
		// BigDripleafBlock.performBonemeal: list postane stabljika, a iznad nastane list istog smjera.
		// BigDripleafStemBlock.performBonemeal isto za list na vrhu stabljike
		FIntVector Top = Pos;
		while (GetBlockTypeAt(Top) == EBlockType::BigDripleafStem)
		{
			Top += Up;
		}
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Leaf = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
		const FBlockDefinition* Stem = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleafStem) : nullptr;
		if (!Leaf || !Stem || GetBlockTypeAt(Top) != EBlockType::BigDripleaf || !CanPlaceBigDripleafAt(Top + Up))
		{
			break;
		}
		const FString Facing = Leaf->GetStatePropertyValue(GetBlockStateAt(Top), TEXT("facing"));
		SetBlockType(Top.X, Top.Y, Top.Z, EBlockType::BigDripleafStem, Stem->WithStatePropertyValue(0, TEXT("facing"), Facing));
		SetBlockType(Top.X, Top.Y, Top.Z + 1, EBlockType::BigDripleaf, Leaf->WithStatePropertyValue(0, TEXT("facing"), Facing));
		break;
	}

	case EBoneMealType::SmallDripleaf:
	{
		// SmallDripleafBlock.performBonemeal: na donjoj polovici gornja postane zrak bez obavijesti (flag 18), pa
		// veliki list nasumicne visine od donje; na gornjoj isto za donju
		const FIntVector Lower = Def.GetStatePropertyValue(State, TEXT("half")) == TEXT("upper") ? Pos - Up : Pos;
		if (GetBlockTypeAt(Lower) != Def.BlockType)
		{
			break;
		}
		const FString Facing = Def.GetStatePropertyValue(GetBlockStateAt(Lower), TEXT("facing"));
		const FIntVector Upper = Lower + Up;
		if (GetBlockTypeAt(Upper) == Def.BlockType)
		{
			SetBlockData(Upper, EBlockType::Air, /*bMarkModified=*/true);
			UpdateLightForBlockChange(Upper, EBlockType::Air);
			RemoveBlockInstance(Upper);
			if (ABlock* Actor = Blocks.FindRef(Upper))
			{
				Blocks.Remove(Upper);
				Actor->Destroy();
			}
		}
		PlaceBigDripleafWithRandomHeight(Lower, Facing);
		break;
	}

	default:
		break;
	}
}

void AVoxelWorld::SetDripleafTilt(const FIntVector& Pos, uint16 State, const FString& Tilt, const TCHAR* Sound)
{
	// BigDripleafBlock.setTiltAndScheduleTick: nagib (setBlock s flagom 2), zvuk ako ga ima, tick za sljedeci nagib
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	if (!Def)
	{
		return;
	}
	SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("tilt"), Tilt));
	DripleafTiltLog.Add(MakeTuple(BlockTickCount, Pos, Tilt));
	if (Sound)
	{
		PlayCavePlantSound(Pos, Sound);
	}
	const int32 Delay = TiltDelay(Tilt);
	if (Delay > 0)
	{
		ScheduleBlockTick(Pos, Delay);
	}
}

void AVoxelWorld::TickBigDripleaf(const FIntVector& Pos, uint16 State)
{
	// BigDripleafBlock.tick (bez redstonea): unstable -> partial i partial -> full uz zvuk naginjanja, full -> none
	// (resetTilt: zvuk podizanja)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	if (!Def)
	{
		return;
	}
	const FString Tilt = Def->GetStatePropertyValue(State, TEXT("tilt"));
	if (Tilt == TEXT("unstable"))
	{
		SetDripleafTilt(Pos, State, TEXT("partial"), TEXT("block.big_dripleaf.tilt_down"));
	}
	else if (Tilt == TEXT("partial"))
	{
		SetDripleafTilt(Pos, State, TEXT("full"), TEXT("block.big_dripleaf.tilt_down"));
	}
	else if (Tilt == TEXT("full"))
	{
		SetDripleafTilt(Pos, State, TEXT("none"), TEXT("block.big_dripleaf.tilt_up"));
	}
}

void AVoxelWorld::TickDripleafEntities()
{
	// BigDripleafBlock.entityInside za svaki lik (Entity.checkInsideBlocks: celije koje dodiruje njegova kutija,
	// smanjena za 1e-5): list bez nagiba se pocne naginjati kad lik stoji na tlu i stopala su mu iznad 11 / 16
	// celije lista (canEntityTilt). Tick likova i tick blokova su u Minecraftu oba 20 u sekundi.
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	if (!Def || !GetWorld())
	{
		return;
	}
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UCharacterMovementComponent* Move = It->GetCharacterMovement();
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		if (!Move || !Capsule || !Move->IsMovingOnGround())
		{
			continue;
		}
		const FVector Location = It->GetActorLocation();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const double Deflate = 1e-5 * BlockSize;
		const FVector Min = Location - FVector(Radius, Radius, HalfHeight) + FVector(Deflate);
		const FVector Max = Location + FVector(Radius, Radius, HalfHeight) - FVector(Deflate);
		const FIntVector From = WorldToGrid(Min);
		const FIntVector To = WorldToGrid(Max);
		const double Feet = Location.Z - HalfHeight;
		for (int32 X = From.X; X <= To.X; X++)
		{
			for (int32 Y = From.Y; Y <= To.Y; Y++)
			{
				for (int32 Z = From.Z; Z <= To.Z; Z++)
				{
					const FIntVector Cell(X, Y, Z);
					if (GetBlockTypeAt(Cell) != EBlockType::BigDripleaf)
					{
						continue;
					}
					const uint16 State = GetBlockStateAt(Cell);
					const double CellBottom = GridToWorld(X, Y, Z).Z - BlockSize * 0.5;
					if (Def->GetStatePropertyValue(State, TEXT("tilt")) == TEXT("none") && (Feet - CellBottom) / BlockSize > GDripleafTiltHeight)
					{
						SetDripleafTilt(Cell, State, TEXT("unstable"), nullptr);
					}
				}
			}
		}
	}
}
