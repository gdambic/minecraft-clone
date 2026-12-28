// Biljke koje rastu bez neba (Docs/PLAN_AllBlocks.md, korak 6, dio 6f): kakao (CocoaBlock), spiljske vrijeze
// (CaveVinesBlock, CaveVinesPlantBlock s GrowingPlantHeadBlock i GrowingPlantBodyBlock), bambus i mladica bambusa
// (BambooStalkBlock, BambooSaplingBlock), veliki kapljicasti list i stabljika (BigDripleafBlock, BigDripleafStemBlock)
// te mali kapljicasti list (SmallDripleafBlock). Prepisano iz bytecodea 1.21.11. Oslonac je u CanBlockSurvive,
// a ovdje su postavljanje, promjene vrste po susjedima (updateShape), nasumicni i odgodeni tickovi, kostano
// brasno, branje bobica, nagib lista pod likom i voxel.caveplanttest. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "Components/CapsuleComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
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

/**
 * voxel.caveplanttest - provjeri dio 6f ([CAVEPLANT] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelCavePlantTestCmd(
	TEXT("voxel.caveplanttest"),
	TEXT("Provjeri dio 6f: kakao, spiljske vrijeze, bambus, veliki i mali kapljicasti list."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunCavePlantTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunCavePlantTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const UBlockMiningComponent* Mining = Player ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Player || !Registry || !Recipes || !Mining)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[CAVEPLANT] test: nema igraca, registryja, recepata ili kopanja"));
		return 0.f;
	}

	TSharedRef<int32> Failures = MakeShared<int32>(0);
	const TFunction<void(bool, const FString&)> Check = [Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[CAVEPLANT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		*Failures += bOk ? 0 : 1;
	};
	const auto Def = [Registry](EBlockType Type) { return Registry->GetBlockDefinition(Type); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return D ? D->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	const auto StateOf = [Registry](EBlockType Type, const TArray<TPair<FString, FString>>& Values)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(Type);
		uint16 State = 0;
		for (const TPair<FString, FString>& Value : Values)
		{
			State = D ? D->WithStatePropertyValue(State, Value.Key, Value.Value) : 0;
		}
		return State;
	};
	const auto Name = [this](const FIntVector& Pos) { return StaticEnum<EBlockType>()->GetNameStringByValue((int64)GetBlockTypeAt(Pos)); };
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
	const FVector LookDown(0.2f, 0.3f, -0.93f);
	const FVector LookUp(0.2f, 0.3f, 0.93f);
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0), South(0, 1, 0);

	// 1. Podaci: osam blokova, ponasanje po klasi, broj stanja (bez waterlogged), brasno, predmeti koji ih postavljaju,
	//    svjetlo bobica, penjalice, kolizija bambusa i lista po nagibu, zvukovi
	{
		TArray<FString> Wrong;
		const auto Expect = [&](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const struct { EBlockType Type; EBlockBehavior Behavior; int32 States; EBoneMealType BoneMeal; EItemType Item; } Expected[] = {
			{ EBlockType::Cocoa, EBlockBehavior::Cocoa, 12, EBoneMealType::Cocoa, EItemType::CocoaBeans },
			{ EBlockType::CaveVines, EBlockBehavior::CaveVines, 52, EBoneMealType::CaveVines, EItemType::GlowBerries },
			{ EBlockType::CaveVinesPlant, EBlockBehavior::CaveVinesPlant, 2, EBoneMealType::CaveVines, EItemType::None },
			{ EBlockType::Bamboo, EBlockBehavior::Bamboo, 12, EBoneMealType::Bamboo, EItemType::Bamboo },
			{ EBlockType::BambooSapling, EBlockBehavior::BambooSapling, 1, EBoneMealType::BambooSapling, EItemType::None },
			{ EBlockType::BigDripleaf, EBlockBehavior::BigDripleaf, 16, EBoneMealType::BigDripleaf, EItemType::BigDripleaf },
			{ EBlockType::BigDripleafStem, EBlockBehavior::BigDripleafStem, 4, EBoneMealType::BigDripleafStem, EItemType::None },
			{ EBlockType::SmallDripleaf, EBlockBehavior::DoublePlant, 8, EBoneMealType::SmallDripleaf, EItemType::SmallDripleaf },
		};
		for (const auto& E : Expected)
		{
			const FBlockDefinition* D = Def(E.Type);
			const FBlockDefinition* ByItem = E.Item != EItemType::None ? Registry->GetBlockForItem(E.Item) : nullptr;
			Expect(D && D->Behavior == E.Behavior && D->GetNumStates() == E.States && D->BoneMeal.Type == E.BoneMeal && D->Models.Num() > 0
				&& D->PlaceableFromItem == E.Item && (E.Item == EItemType::None || (ByItem && ByItem->BlockType == E.Type)),
				*StaticEnum<EBlockType>()->GetNameStringByValue((int64)E.Type));
		}
		const FBlockDefinition* Vines = Def(EBlockType::CaveVines);
		const FBlockDefinition* Plant = Def(EBlockType::CaveVinesPlant);
		const uint16 Lit = StateOf(EBlockType::CaveVines, { { TEXT("berries"), TEXT("true") }, { TEXT("age"), TEXT("7") } });
		Expect(Vines && Plant && Vines->GetStateLightLevel(Lit) == 14 && Vines->GetStateLightLevel(0) == 0
			&& Plant->GetStateLightLevel(StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } })) == 14 && Plant->GetStateLightLevel(0) == 0,
			TEXT("svjetlo bobica 14"));
		Expect(Registry->HasBlockTag(EBlockType::CaveVines, TEXT("climbable")) && Registry->HasBlockTag(EBlockType::CaveVinesPlant, TEXT("climbable")),
			TEXT("vrijeze penjalice"));
		// Kolizija bambusa Block.column(3, 0, 16); lista po nagibu: none i unstable 11-15 piksela, partial 11-13, full nista
		const FBlockDefinition* Bamboo = Def(EBlockType::Bamboo);
		const bool bBambooBox = Bamboo && Bamboo->StateCollision.Num() == 12 && Bamboo->StateCollision[0].Num() == 1
			&& FMath::IsNearlyEqual(Bamboo->StateCollision[0][0].GetSize().X, 3.0 / 16.0, 1e-4) && FMath::IsNearlyEqual(Bamboo->StateCollision[0][0].GetSize().Z, 1.0, 1e-4);
		Expect(bBambooBox, TEXT("kolizija bambusa"));
		const auto LeafTop = [&](const TCHAR* Tilt)
		{
			const FBlockDefinition* Leaf = Def(EBlockType::BigDripleaf);
			const uint16 State = StateOf(EBlockType::BigDripleaf, { { TEXT("tilt"), Tilt } });
			if (!Leaf || !Leaf->StateCollision.IsValidIndex(State))
			{
				return -1.0;
			}
			return Leaf->StateCollision[State].Num() == 0 ? 0.0 : (Leaf->StateCollision[State][0].Max.Z + 0.5) * 16.0;
		};
		Expect(FMath::IsNearlyEqual(LeafTop(TEXT("none")), 15.0, 1e-3) && FMath::IsNearlyEqual(LeafTop(TEXT("unstable")), 15.0, 1e-3)
			&& FMath::IsNearlyEqual(LeafTop(TEXT("partial")), 13.0, 1e-3) && LeafTop(TEXT("full")) == 0.0, TEXT("kolizija lista po nagibu"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.cave_vines.pick_berries"), Volume, Pitch) && Registry->GetEventSound(TEXT("block.big_dripleaf.tilt_down"), Volume, Pitch)
			&& Registry->GetEventSound(TEXT("block.big_dripleaf.tilt_up"), Volume, Pitch), TEXT("zvukovi branja i nagiba"));
		const FItemDefinition* BambooItem = Registry->GetItemDefinition(EItemType::Bamboo);
		Expect(BambooItem && BambooItem->BurnTime == 50, TEXT("bambus gori 50 tickova"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 8 blokova (ponasanje, stanja, brasno, predmet), bobice svjetlo 14, vrijeze penjalice, kolizija bambusa 3 piksela, list po nagibu 15/15/13/nista, zvukovi, gorivo; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti: zrna kakaa u smedu boju, dva bambusa u stap, devet bambusa u blok bambusa
	{
		const EItemType N = EItemType::None;
		const EItemType B = EItemType::Bamboo;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Dye = Made({ EItemType::CocoaBeans, N, N, N }, 2);
		const FString Stick = Made({ B, N, B, N }, 2);
		const FString Block = Made({ B, B, B, B, B, B, B, B, B }, 3);
		Check(Dye == TEXT("BrownDye x1") && Stick == TEXT("Stick x1") && Block == TEXT("BambooBlock x1"),
			FString::Printf(TEXT("recepti: zrna kakaa %s (BrownDye x1), 2 bambusa %s (Stick x1), 9 bambusa %s (BambooBlock x1)"), *Dye, *Stick, *Block));
	}

	// 3. Plijen po tablicama iz jara: zreli kakao 3 zrna, vrijeze samo s bobicama, mali list samo skarama,
	//    stabljika daje list, mladica bambus
	{
		FRandomStream Random(17);
		const auto Count = [this, &Random](EBlockType Type, uint16 State, EItemType Tool, EItemType Item)
		{
			TArray<FLootDrop> Out;
			GetBlockDrops(Type, State, Tool, Out, &Random);
			int32 Total = 0;
			for (const FLootDrop& Drop : Out)
			{
				Total += Drop.Item == Item ? Drop.Count : 100;
			}
			return Total;
		};
		const int32 Cocoa0 = Count(EBlockType::Cocoa, 0, EItemType::None, EItemType::CocoaBeans);
		const int32 Cocoa2 = Count(EBlockType::Cocoa, StateOf(EBlockType::Cocoa, { { TEXT("age"), TEXT("2") } }), EItemType::None, EItemType::CocoaBeans);
		const int32 VinesLit = Count(EBlockType::CaveVines, StateOf(EBlockType::CaveVines, { { TEXT("berries"), TEXT("true") } }), EItemType::None, EItemType::GlowBerries);
		const int32 VinesBare = Count(EBlockType::CaveVines, 0, EItemType::None, EItemType::GlowBerries);
		const int32 PlantLit = Count(EBlockType::CaveVinesPlant, StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } }), EItemType::None, EItemType::GlowBerries);
		const int32 PlantBare = Count(EBlockType::CaveVinesPlant, 0, EItemType::None, EItemType::GlowBerries);
		const int32 SmallHand = Count(EBlockType::SmallDripleaf, 0, EItemType::None, EItemType::SmallDripleaf);
		const int32 SmallShears = Count(EBlockType::SmallDripleaf, 0, EItemType::Shears, EItemType::SmallDripleaf);
		const int32 Stem = Count(EBlockType::BigDripleafStem, 0, EItemType::None, EItemType::BigDripleaf);
		const int32 Leaf = Count(EBlockType::BigDripleaf, 0, EItemType::None, EItemType::BigDripleaf);
		const int32 Sapling = Count(EBlockType::BambooSapling, 0, EItemType::None, EItemType::Bamboo);
		const int32 Stalk = Count(EBlockType::Bamboo, 0, EItemType::None, EItemType::Bamboo);
		Check(Cocoa0 == 1 && Cocoa2 == 3 && VinesLit == 1 && VinesBare == 0 && PlantLit == 1 && PlantBare == 0 && SmallHand == 0 && SmallShears == 1
			&& Stem == 1 && Leaf == 1 && Sapling == 1 && Stalk == 1,
			FString::Printf(TEXT("plijen: kakao %d/%d (1/3), vrh vrijeze s bobicama %d bez %d (1/0), tijelo %d/%d (1/0), mali list rukom %d skarama %d (0/1), stabljika %d list %d (1/1), mladica %d bambus %d (1/1)"),
				Cocoa0, Cocoa2, VinesLit, VinesBare, PlantLit, PlantBare, SmallHand, SmallShears, Stem, Leaf, Sapling, Stalk));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 24));
	const auto Set = [this](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
	};
	const auto Steps = [this](int32 Count)
	{
		for (int32 Index = 0; Index < Count; Index++)
		{
			StepBlockTick();
		}
	};

	// 4. Kakao: postavlja se samo na deblo prasume i gleda prema njemu; nasumicnim tickom u 1 od 5 tickova
	//    odraste (2000 pokusaja), brasno ga dize do 2, mac ga kopa 1.5 puta brze, bez debla otpadne s 3 zrna
	{
		const FIntVector Log = Base;
		const FIntVector Oak = Base + North * 3;
		Set(Log, EBlockType::JungleLog);
		Set(Oak, EBlockType::OakLog);
		const bool bPlaced = PlaceItemAt(Log + East, EItemType::CocoaBeans, East, FVector(-1.f, 0.f, 0.f));
		const FString Facing = Property(Log + East, TEXT("facing"));
		const bool bOnOak = PlaceItemAt(Oak + East, EItemType::CocoaBeans, East, FVector(-1.f, 0.f, 0.f));
		const bool bOnTop = PlaceItemAt(Log + Up, EItemType::CocoaBeans, Up, LookDown);
		Check(bPlaced && GetBlockTypeAt(Log + East) == EBlockType::Cocoa && Facing == TEXT("west") && !bOnOak && !bOnTop,
			FString::Printf(TEXT("kakao: na bok debla prasume %s, gleda %s (west), na hrast %s, na vrh debla %s"),
				bPlaced ? TEXT("da") : TEXT("NE"), *Facing, bOnOak ? TEXT("DA") : TEXT("ne"), bOnTop ? TEXT("DA") : TEXT("ne")));

		const FBlockDefinition* Cocoa = Def(EBlockType::Cocoa);
		const uint16 Young = Cocoa->WithStatePropertyValue(GetBlockStateAt(Log + East), TEXT("age"), TEXT("0"));
		BlockTickRandom.Initialize(606);
		int32 Grown = 0;
		for (int32 Attempt = 0; Attempt < 2000; Attempt++)
		{
			SetBlockStateAt(Log + East, Young);
			TickCocoa(Log + East, Young);
			Grown += Property(Log + East, TEXT("age")) == TEXT("1") ? 1 : 0;
		}
		SetBlockStateAt(Log + East, Young);
		const float HandTime = Mining->GetBreakTime(Log + East, EItemType::None);
		const float SwordTime = Mining->GetBreakTime(Log + East, EItemType::IronSword);
		const bool bMeal1 = ApplyBoneMeal(Log + East);
		const bool bMeal2 = ApplyBoneMeal(Log + East);
		const bool bMeal3 = ApplyBoneMeal(Log + East);
		const FString Age = Property(Log + East, TEXT("age"));
		Check(Grown >= 340 && Grown <= 460 && bMeal1 && bMeal2 && !bMeal3 && Age == TEXT("2")
			&& FMath::IsNearlyEqual(HandTime, 0.30f, 0.001f) && FMath::IsNearlyEqual(SwordTime, 0.20f, 0.001f),
			FString::Printf(TEXT("kakao raste: nasumicni tick %d od 2000 (400 +- 60), brasno %d%d%d (110) do dobi %s (2), kopanje rukom %.2f s (0.30) macem %.2f s (0.20)"),
				Grown, bMeal1, bMeal2, bMeal3, *Age, HandTime, SwordTime));

		NewDrops();
		DestroyBlockAt(Log, /*bDropItems=*/false);
		const TMap<EItemType, int32> Drops = NewDrops();
		const int32 Beans = Drops.FindRef(EItemType::CocoaBeans);
		Check(GetBlockTypeAt(Log + East) == EBlockType::Air && Beans == 3,
			FString::Printf(TEXT("kakao bez debla: %s, ispalo zrna %d (3)"), *Name(Log + East), Beans));
	}

	// 5. Spiljske vrijeze: bobice se postavljaju pod cvrstu donju stranicu i pod vrijezu (gornja tada postane tijelo);
	//    vrh raste prema dolje s 0.1 po nasumicnom ticku i bobicama u 0.11 novih; brasno daje bobice, bobice
	//    svijetle 14 i beru se desnim klikom; tijelo bez vrijeze ispod postane vrh, a vrijeze bez oslonca padaju
	//    jedna po jedna, tick po tick
	{
		const FIntVector Ceiling = Base + East * 5 + Up * 8;
		Set(Ceiling, EBlockType::Stone);
		Set(Ceiling - Up * 8, EBlockType::Stone);
		const bool bFirst = PlaceItemAt(Ceiling - Up, EItemType::GlowBerries, Up * -1, LookUp);
		const bool bSecond = PlaceItemAt(Ceiling - Up * 2, EItemType::GlowBerries, Up * -1, LookUp);
		const bool bFloor = PlaceItemAt(Ceiling - Up * 7, EItemType::GlowBerries, Up, LookDown);
		Check(bFirst && bSecond && !bFloor && Name(Ceiling - Up) == TEXT("CaveVinesPlant") && Name(Ceiling - Up * 2) == TEXT("CaveVines"),
			FString::Printf(TEXT("vrijeze: pod kamenom %s, ispod vrijeze %s, na podu %s; gore %s (CaveVinesPlant), dolje %s (CaveVines)"),
				bFirst ? TEXT("da") : TEXT("NE"), bSecond ? TEXT("da") : TEXT("NE"), bFloor ? TEXT("DA") : TEXT("ne"), *Name(Ceiling - Up), *Name(Ceiling - Up * 2)));

		// Rast: vrh na Ceiling - 2, starost 0; svaki pokusaj iznova
		const FIntVector Head = Ceiling - Up * 2;
		const uint16 Fresh = StateOf(EBlockType::CaveVines, { { TEXT("age"), TEXT("0") }, { TEXT("berries"), TEXT("false") } });
		BlockTickRandom.Initialize(707);
		int32 Grown = 0;
		int32 WithBerries = 0;
		bool bChainOk = true;
		for (int32 Attempt = 0; Attempt < 2000; Attempt++)
		{
			SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Fresh);
			TickCaveVines(Head, Fresh);
			if (GetBlockTypeAt(Head - Up) == EBlockType::CaveVines)
			{
				Grown++;
				WithBerries += Property(Head - Up, TEXT("berries")) == TEXT("true") ? 1 : 0;
				bChainOk &= Property(Head - Up, TEXT("age")) == TEXT("1") && Name(Head) == TEXT("CaveVinesPlant");
				SetBlockType(Head.X, Head.Y, Head.Z - 1, EBlockType::Air);
			}
		}
		const uint16 Old = StateOf(EBlockType::CaveVines, { { TEXT("age"), TEXT("25") } });
		SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Old);
		for (int32 Attempt = 0; Attempt < 200; Attempt++)
		{
			TickCaveVines(Head, Old);
		}
		const bool bOldStill = GetBlockTypeAt(Head - Up) == EBlockType::Air;
		Check(Grown >= 155 && Grown <= 245 && WithBerries >= 8 && WithBerries <= 40 && bChainOk && bOldStill,
			FString::Printf(TEXT("rast vrijeze: naraslo %d od 2000 (200 +- 45), s bobicama %d (22 +- 14), novi vrh dobi 1 i stari postao tijelo %s, dob 25 ne raste %s"),
				Grown, WithBerries, bChainOk ? TEXT("da") : TEXT("NE"), bOldStill ? TEXT("da") : TEXT("NE")));

		// Brasno, svjetlo i branje
		SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Fresh);
		NewDrops();
		const bool bMeal = ApplyBoneMeal(Head);
		const int32 Light = GetBlockLightAt(Head);
		const bool bMealAgain = ApplyBoneMeal(Head);
		const bool bPicked = UseBlockAt(Head, LookUp);
		const int32 Berries = NewDrops().FindRef(EItemType::GlowBerries);
		const bool bPickedAgain = UseBlockAt(Head, LookUp);
		const int32 LightAfter = GetBlockLightAt(Head);
		Check(bMeal && !bMealAgain && Light == 14 && bPicked && Berries == 1 && !bPickedAgain && Property(Head, TEXT("berries")) == TEXT("false") && LightAfter == 0,
			FString::Printf(TEXT("bobice: brasno %s, ponovno %s, svjetlo %d (14), branje %s ispalo %d (1), ponovno %s, svjetlo poslije %d (0)"),
				bMeal ? TEXT("da") : TEXT("NE"), bMealAgain ? TEXT("DA") : TEXT("ne"), Light, bPicked ? TEXT("da") : TEXT("NE"), Berries,
				bPickedAgain ? TEXT("DA") : TEXT("ne"), LightAfter));

		// Tijelo s bobicama kad vrh ispod nestane postane vrh i zadrzi bobice
		SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - 1, EBlockType::CaveVinesPlant, StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } }));
		DestroyBlockAt(Head, /*bDropItems=*/false);
		const bool bBecameHead = Name(Ceiling - Up) == TEXT("CaveVines") && Property(Ceiling - Up, TEXT("berries")) == TEXT("true");

		// Lanac od cetiri ispod kamena: lom gornjeg -> ostali padaju tick po tick
		const uint16 Body = StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("false") } });
		for (int32 Index = 1; Index <= 3; Index++)
		{
			SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - Index, EBlockType::CaveVinesPlant, Body);
		}
		SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - 4, EBlockType::CaveVines, Fresh);
		DestroyBlockAt(Ceiling - Up, /*bDropItems=*/false);
		FString Left;
		for (int32 Step = 0; Step < 4; Step++)
		{
			int32 Count = 0;
			for (int32 Index = 2; Index <= 4; Index++)
			{
				Count += IsCaveVines(GetBlockTypeAt(Ceiling - Up * Index)) ? 1 : 0;
			}
			Left += FString::Printf(TEXT("%s%d"), Left.IsEmpty() ? TEXT("") : TEXT(" "), Count);
			Steps(1);
		}
		NewDrops();
		Check(bBecameHead && Left == TEXT("3 2 1 0"),
			FString::Printf(TEXT("vrijeze: tijelo bez vrha postalo vrh s bobicama %s; bez oslonca po ticku ostaje %s (3 2 1 0)"),
				bBecameHead ? TEXT("da") : TEXT("NE"), *Left));
	}

	// 6. Bambus: na podlozi mladica, na kamenu nista; brasno na mladici stvori bambus iznad (mladica postane bambus),
	//    brasno na bambusu raste do stage 1 (visina 12-16) s liscem odozgo veliko, veliko, malo; mac ga lomi
	//    odmah; bez podloge pada blok po blok i svaki ispusti bambus
	{
		const FIntVector Ground = Base + East * 10;
		Set(Ground, EBlockType::Grass);
		Set(Ground + North * 2, EBlockType::Stone);
		const bool bSapling = PlaceItemAt(Ground + Up, EItemType::Bamboo, Up, LookDown);
		const bool bOnStone = PlaceItemAt(Ground + North * 2 + Up, EItemType::Bamboo, Up, LookDown);
		const FString Planted = Name(Ground + Up);
		const bool bMeal = ApplyBoneMeal(Ground + Up);
		const FString AfterMeal = Name(Ground + Up) + TEXT("/") + Name(Ground + Up * 2) + TEXT(":") + Property(Ground + Up * 2, TEXT("leaves"));
		Check(bSapling && Planted == TEXT("BambooSapling") && !bOnStone && bMeal && AfterMeal == TEXT("Bamboo/Bamboo:small"),
			FString::Printf(TEXT("bambus: na travi %s (BambooSapling), na kamenu %s, brasno na mladici %s -> %s (Bamboo/Bamboo:small)"),
				*Planted, bOnStone ? TEXT("DA") : TEXT("ne"), bMeal ? TEXT("da") : TEXT("NE"), *AfterMeal));

		// Predmet bambusa na vrh bambusa postavi bambus, ne mladicu
		const bool bStacked = PlaceItemAt(Ground + Up * 3, EItemType::Bamboo, Up, LookDown);
		const FString Stacked = Name(Ground + Up * 3);
		DestroyBlockAt(Ground + Up * 3, /*bDropItems=*/false);

		BoneMealRandom.Initialize(808);
		int32 Meals = 0;
		while (Meals < 40 && ApplyBoneMeal(Ground + Up))
		{
			Meals++;
		}
		const int32 Height = GetBambooHeight(Ground + Up, 1) + 1;
		const FIntVector Top = Ground + Up * Height;
		FString Leaves;
		bool bAllOld = true;
		for (int32 Index = 0; Index < Height; Index++)
		{
			const FString Leaf = Property(Top - Up * Index, TEXT("leaves"));
			Leaves += Index < 3 ? Leaf.Left(1) : (Leaf == TEXT("none") ? TEXT("") : TEXT("?"));
			bAllOld &= Property(Top - Up * Index, TEXT("age")) == TEXT("1");
		}
		const FString TopStage = Property(Top, TEXT("stage"));
		Check(bStacked && Stacked == TEXT("Bamboo") && Height >= 12 && Height <= 16 && (TopStage == TEXT("1") || Height == 16)
			&& Leaves == TEXT("lls") && bAllOld && !ApplyBoneMeal(Top),
			FString::Printf(TEXT("bambus raste: na bambus %s (Bamboo), %d brasna -> visina %d (12-16), vrh stage %s, lisce odozgo %s (lls), svi stari %s"),
				*Stacked, Meals, Height, *TopStage, *Leaves, bAllOld ? TEXT("da") : TEXT("NE")));

		const float Sword = Mining->GetBreakTime(Ground + Up, EItemType::IronSword);
		const float Axe = Mining->GetBreakTime(Ground + Up, EItemType::WoodenAxe);
		const float Hand = Mining->GetBreakTime(Ground + Up, EItemType::None);
		NewDrops();
		DestroyBlockAt(Ground + Up, /*bDropItems=*/false);
		Steps(Height + 2);
		int32 Left = 0;
		for (int32 Index = 1; Index <= Height; Index++)
		{
			Left += GetBlockTypeAt(Ground + Up * Index) == EBlockType::Bamboo ? 1 : 0;
		}
		const int32 Dropped = NewDrops().FindRef(EItemType::Bamboo);
		Check(Sword == 0.f && FMath::IsNearlyEqual(Axe, 0.75f, 0.001f) && FMath::IsNearlyEqual(Hand, 1.5f, 0.001f) && Left == 0 && Dropped == Height - 1,
			FString::Printf(TEXT("bambus: mac %.2f s (0), drvena sjekira %.2f (0.75), ruka %.2f (1.50); bez podloge ostalo %d (0), ispalo %d (%d)"),
				Sword, Axe, Hand, Left, Dropped, Height - 1));
	}

	// 7. Veliki kapljicasti list: na glini gleda prema igracu, list na listu pretvori donji u stabljiku istog smjera,
	//    brasno na listu i na stabljici dize list, do stropa; lom donje stabljike srusi sve tick po tick
	{
		const FIntVector Ground = Base + East * 15;
		Set(Ground, EBlockType::Clay);
		Set(Ground + Up * 6, EBlockType::Stone);
		const bool bLeaf = PlaceItemAt(Ground + Up, EItemType::BigDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const bool bOnLeaf = PlaceItemAt(Ground + Up * 2, EItemType::BigDripleaf, Up, FVector(1.f, 0.f, -0.3f));
		const FString Lower = Name(Ground + Up) + TEXT(":") + Property(Ground + Up, TEXT("facing"));
		const FString Upper = Name(Ground + Up * 2) + TEXT(":") + Property(Ground + Up * 2, TEXT("facing"));
		const bool bLeafMeal = ApplyBoneMeal(Ground + Up * 2);
		const bool bStemMeal = ApplyBoneMeal(Ground + Up);
		const bool bLastMeal = ApplyBoneMeal(Ground + Up);
		const bool bBlocked = !ApplyBoneMeal(Ground + Up);
		FString Column;
		for (int32 Index = 1; Index <= 5; Index++)
		{
			Column += GetBlockTypeAt(Ground + Up * Index) == EBlockType::BigDripleafStem ? TEXT("s") : GetBlockTypeAt(Ground + Up * Index) == EBlockType::BigDripleaf ? TEXT("L") : TEXT(".");
		}
		Check(bLeaf && bOnLeaf && Lower == TEXT("BigDripleafStem:south") && Upper == TEXT("BigDripleaf:south") && bLeafMeal && bStemMeal && bLastMeal && bBlocked
			&& Column == TEXT("ssssL"),
			FString::Printf(TEXT("veliki list: dolje %s (BigDripleafStem:south), gore %s (BigDripleaf:south), brasno na listu %s, na stabljici %s, do stropa %s; stupac %s (ssssL)"),
				*Lower, *Upper, bLeafMeal ? TEXT("da") : TEXT("NE"), bStemMeal ? TEXT("da") : TEXT("NE"), bBlocked ? TEXT("da") : TEXT("NE"), *Column));

		NewDrops();
		DestroyBlockAt(Ground + Up, /*bDropItems=*/false);
		FString Left;
		for (int32 Step = 0; Step < 5; Step++)
		{
			int32 Count = 0;
			for (int32 Index = 2; Index <= 5; Index++)
			{
				const EBlockType Type = GetBlockTypeAt(Ground + Up * Index);
				Count += Type == EBlockType::BigDripleaf || Type == EBlockType::BigDripleafStem ? 1 : 0;
			}
			Left += FString::Printf(TEXT("%s%d"), Left.IsEmpty() ? TEXT("") : TEXT(" "), Count);
			Steps(1);
		}
		const int32 Dropped = NewDrops().FindRef(EItemType::BigDripleaf);
		Check(Left == TEXT("4 3 2 0 0") && Dropped == 4,
			FString::Printf(TEXT("veliki list bez podloge: po ticku ostaje %s (4 3 2 0 0; list pada odmah sa zadnjom stabljikom), ispalo %d (4)"), *Left, Dropped));
	}

	// 8. Mali kapljicasti list: dvije polovice na mahovini i glini, na travi ne; brasno ga pretvori u veliki
	//    visine Mth.nextInt(2, 5) koliko ima mjesta (400 pokusaja), istog smjera
	{
		const FIntVector Ground = Base + East * 20;
		Set(Ground, EBlockType::MossBlock);
		Set(Ground + North * 2, EBlockType::Grass);
		const bool bPlaced = PlaceItemAt(Ground + Up, EItemType::SmallDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const bool bOnGrass = PlaceItemAt(Ground + North * 2 + Up, EItemType::SmallDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const FString Halves = Property(Ground + Up, TEXT("half")) + TEXT("/") + Property(Ground + Up * 2, TEXT("half"))
			+ TEXT(":") + Property(Ground + Up, TEXT("facing")) + TEXT("/") + Property(Ground + Up * 2, TEXT("facing"));
		Check(bPlaced && !bOnGrass && Halves == TEXT("lower/upper:south/south"),
			FString::Printf(TEXT("mali list: na mahovini %s, na travi %s, polovice %s (lower/upper:south/south)"),
				bPlaced ? TEXT("da") : TEXT("NE"), bOnGrass ? TEXT("DA") : TEXT("ne"), *Halves));

		const FBlockDefinition* Small = Def(EBlockType::SmallDripleaf);
		const uint16 Facing = Small->WithStatePropertyValue(0, TEXT("facing"), TEXT("west"));
		BoneMealRandom.Initialize(909);
		int32 Heights[7] = {};
		bool bFacing = true;
		// Celije se brisu odozgo, da donja polovica ne ostane bez gornje (lom s plijenom)
		const auto Grow = [&](bool bUpper)
		{
			for (int32 Index = 6; Index >= 1; Index--)
			{
				SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
			}
			SetBlockType(Ground.X, Ground.Y, Ground.Z + 1, EBlockType::SmallDripleaf, Small->WithStatePropertyValue(Facing, TEXT("half"), TEXT("lower")));
			SetBlockType(Ground.X, Ground.Y, Ground.Z + 2, EBlockType::SmallDripleaf, Small->WithStatePropertyValue(Facing, TEXT("half"), TEXT("upper")));
			ApplyBoneMeal(bUpper ? Ground + Up * 2 : Ground + Up);
			int32 Height = 0;
			while (Height < 6 && (GetBlockTypeAt(Ground + Up * (Height + 1)) == EBlockType::BigDripleafStem || GetBlockTypeAt(Ground + Up * (Height + 1)) == EBlockType::BigDripleaf))
			{
				Height++;
			}
			bFacing &= Property(Ground + Up * Height, TEXT("facing")) == TEXT("west") && GetBlockTypeAt(Ground + Up * Height) == EBlockType::BigDripleaf;
			return Height;
		};
		for (int32 Attempt = 0; Attempt < 400; Attempt++)
		{
			Heights[FMath::Clamp(Grow((Attempt & 1) != 0), 0, 6)]++;
		}
		const bool bUniform = Heights[0] == 0 && Heights[1] == 0 && Heights[6] == 0
			&& Heights[2] >= 70 && Heights[2] <= 130 && Heights[3] >= 70 && Heights[3] <= 130
			&& Heights[4] >= 70 && Heights[4] <= 130 && Heights[5] >= 70 && Heights[5] <= 130;
		// Strop na visini 4: mjesta su tri celije
		Set(Ground + Up * 4, EBlockType::Stone);
		int32 MaxLow = 0;
		for (int32 Attempt = 0; Attempt < 40; Attempt++)
		{
			for (int32 Index = 3; Index >= 1; Index--)
			{
				SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
			}
			SetBlockType(Ground.X, Ground.Y, Ground.Z + 1, EBlockType::SmallDripleaf, Small->WithStatePropertyValue(Facing, TEXT("half"), TEXT("lower")));
			SetBlockType(Ground.X, Ground.Y, Ground.Z + 2, EBlockType::SmallDripleaf, Small->WithStatePropertyValue(Facing, TEXT("half"), TEXT("upper")));
			ApplyBoneMeal(Ground + Up);
			int32 Height = 0;
			while (Height < 3 && GetBlockTypeAt(Ground + Up * (Height + 1)) != EBlockType::Air && GetBlockTypeAt(Ground + Up * (Height + 1)) != EBlockType::Stone)
			{
				Height++;
			}
			MaxLow = FMath::Max(MaxLow, Height);
		}
		Check(bUniform && bFacing && MaxLow == 3,
			FString::Printf(TEXT("mali list brasnom: visine 2/3/4/5 = %d/%d/%d/%d od 400 (100 +- 30, ostalo %d), list zapad %s, pod stropom najvise %d (3)"),
				Heights[2], Heights[3], Heights[4], Heights[5], Heights[0] + Heights[1] + Heights[6], bFacing ? TEXT("da") : TEXT("NE"), MaxLow));
		for (int32 Index = 4; Index >= 1; Index--)
		{
			SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
		}
	}

	// 9. Nagib: igrac spusten na list (glina, stabljika, list): unstable odmah, partial nakon 10 tickova, full nakon
	//    jos 10 (igrac propadne), none nakon 100; igrac ispod 11 / 16 lista ga vise ne nagne
	const FIntVector Clay = Base + East * 25;
	Set(Clay, EBlockType::Clay);
	Set(Clay + Up, EBlockType::BigDripleafStem, StateOf(EBlockType::BigDripleafStem, { { TEXT("facing"), TEXT("north") } }));
	Set(Clay + Up * 2, EBlockType::BigDripleaf, StateOf(EBlockType::BigDripleaf, { { TEXT("facing"), TEXT("north") } }));
	const FIntVector Leaf = Clay + Up * 2;
	const FVector LeafCenter = GridToWorld(Leaf.X, Leaf.Y, Leaf.Z);
	const float LeafTop = (float)LeafCenter.Z - BlockSize * 0.5f + BlockSize * 15.f / 16.f;
	const float HalfHeight = Player->GetDefaultHalfHeight();
	Player->SetActorLocation(FVector(LeafCenter.X, LeafCenter.Y, LeafTop + HalfHeight + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	DripleafTiltLog.Reset();

	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	TWeakObjectPtr<AFirstPersonCharacter> WeakPlayer(Player);
	TSharedRef<float> FeetAfterFull = MakeShared<float>(0.f);
	FTimerHandle FallHandle;
	GetWorldTimerManager().SetTimer(FallHandle, FTimerDelegate::CreateLambda([WeakPlayer, FeetAfterFull, HalfHeight]()
	{
		if (WeakPlayer.IsValid())
		{
			*FeetAfterFull = (float)WeakPlayer->GetActorLocation().Z - HalfHeight;
		}
	}), 2.5f, false);
	FTimerHandle TiltHandle;
	GetWorldTimerManager().SetTimer(TiltHandle, FTimerDelegate::CreateLambda([WeakThis, Check, Failures, Leaf, LeafTop, FeetAfterFull]()
	{
		AVoxelWorld* World = WeakThis.Get();
		if (!World)
		{
			return;
		}
		FString Sequence;
		int64 First = -1;
		for (const TTuple<int64, FIntVector, FString>& Entry : World->DripleafTiltLog)
		{
			if (Entry.Get<1>() != Leaf)
			{
				continue;
			}
			First = First < 0 ? Entry.Get<0>() : First;
			Sequence += FString::Printf(TEXT("%s%s@%lld"), Sequence.IsEmpty() ? TEXT("") : TEXT(" "), *Entry.Get<2>(), Entry.Get<0>() - First);
		}
		Check(Sequence == TEXT("unstable@0 partial@10 full@20 none@120") && *FeetAfterFull < LeafTop - 50.f,
			FString::Printf(TEXT("nagib: %s (unstable@0 partial@10 full@20 none@120), stopala nakon pada %.1f (ispod %.1f)"),
				*Sequence, *FeetAfterFull, LeafTop - 50.f));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[CAVEPLANT] test GOTOVO: neuspjelih provjera %d -> %s"), *Failures, *Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	}), 8.0f, false);
	return 9.0f;
}
