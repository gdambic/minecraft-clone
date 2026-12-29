#include "CavePlantBlock.h"
#include "BlockRegistry.h"
#include "LootTable.h"
#include "VoxelChunk.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** GrowingPlantHeadBlock.MAX_AGE */
	constexpr int32 GCaveVinesMaxAge = 25;

	/** CaveVinesBlock: konstruktor zadaje growPerTickProbability 0.1, a getGrowIntoState bobice s 0.11 */
	constexpr double GCaveVinesGrowChance = 0.1;
	constexpr float GCaveVinesBerryChance = 0.11f;

	/** BigDripleafBlock.DELAY_UNTIL_NEXT_TILT_STATE: unstable 10, partial 10, full 100, none -1 (nema ticka) */
	int32 TiltDelay(ETilt Tilt)
	{
		return Tilt == ETilt::Unstable || Tilt == ETilt::Partial ? 10 : Tilt == ETilt::Full ? 100 : -1;
	}

	bool IsCaveVines(EBlockType Type)
	{
		return Type == EBlockType::CaveVines || Type == EBlockType::CaveVinesPlant;
	}

	EBlockBehavior BehaviorAt(const IVoxelLevelReader& Level, const FIntVector& Pos)
	{
		const EBlockType Type = Level.GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
		return Def ? Def->Behavior : EBlockBehavior::None;
	}

	/** Level.playSound s visinom Mth.randomBetween(random, 0.8, 1.2) (CaveVines.use, BigDripleafBlock.playTiltSound) */
	void PlayRandomPitchSound(IVoxelLevelAccessor& Level, const FIntVector& Pos, FName Event)
	{
		Level.PlayEventSoundAt(Pos, Event, 1.f, FMath::FRandRange(0.8f, 1.2f));
	}
}

// === KAKAO ===

bool FCocoaBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// CocoaBlock.canSurvive: u smjeru facing je blok s oznakom jungle_logs
	const FIntVector Facing = GetDefinition().GetFacing(State);
	return Facing != FIntVector::ZeroValue && Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Pos + Facing), TEXT("jungle_logs"));
}

TOptional<uint16> FCocoaBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// CocoaBlock.getStateForPlacement: prvi vodoravni smjer s popisa (najblizi pogledu, kliknuta stranica prva)
	// u kojem kakao opstaje; facing pokazuje prema deblu
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		const uint16 Candidate = GetDefinition().SetValue(0, BSP::Facing, Direction);
		if (CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

void FCocoaBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// CocoaBlock.randomTick: level.random.nextInt(5) == 0 i age < 2 -> age + 1 (setBlock s flagom 2, bez obavijesti)
	if (Random.RandHelper(5) != 0)
	{
		return;
	}
	const int32 Age = GetDefinition().GetValue(State, BSP::Age);
	if (Age < 2)
	{
		Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Age, Age + 1));
	}
}

// === SPILJSKE VRIJEZE ===

bool FCaveVinesBase::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// GrowingPlantBlock.canSurvive (rast prema dolje): iznad je vrh ili tijelo vrijeze ili cvrsta donja stranica
	// (canAttachTo spiljskih vrijeza je uvijek true)
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const EBlockBehavior AboveBehavior = BehaviorAt(Level, Above);
	return AboveBehavior == EBlockBehavior::CaveVines || AboveBehavior == EBlockBehavior::CaveVinesPlant
		|| Level.IsFaceSturdy(Above, FIntVector(0, 0, -1));
}

void FCaveVinesBase::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// GrowingPlantBlock.updateShape: bez oslonca tick za jedan tick, koji ih razbije
	ScheduleTickIfUnsupported(Level, Pos, State);
}

void FCaveVinesBase::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// GrowingPlantBlock.tick: bez oslonca level.destroyBlock(pos, true)
	DestroyIfUnsupported(Level, Pos, State);
}

bool FCaveVinesBase::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// CaveVines.use: s bobicama plijen tablice harvest/cave_vine (Block.popResource), zvuk branja i berries=false
	// (setBlock s flagom 2); bez bobica PASS
	const FBlockDefinition& Def = GetDefinition();
	if (!Def.GetValue(State, BSP::Berries))
	{
		return false;
	}
	if (const FLootTable* Table = Level.GetRegistry()->GetHarvestLootTable(TEXT("cave_vine")))
	{
		FRandomStream Random(FMath::Rand());
		FLootContext Loot;
		Loot.Block = Def.BlockType;
		Loot.State = State;
		Loot.BlockDef = &Def;
		Loot.bHasEntity = true;
		Loot.Random = &Random;
		TArray<FLootDrop> Drops;
		Table->GetRandomItems(Loot, Drops);
		for (const FLootDrop& Drop : Drops)
		{
			Level.PopResource(Pos, Drop.Item, Drop.Count);
		}
	}
	PlayRandomPitchSound(Level, Pos, TEXT("block.cave_vines.pick_berries"));
	Level.SetBlockStateAt(Pos, Def.SetValue(State, BSP::Berries, false));
	return true;
}

TOptional<FBlockCellState> FCaveVinesBlock::GetBlockForPlacement(const FBlockPlaceContext& Context) const
{
	// GrowingPlantBlock.getStateForPlacement: ispod je vrijeza -> tijelo; inace vrh s nasumicnom starosti
	// (GrowingPlantHeadBlock.getStateForPlacement: nextInt(25))
	if (IsCaveVines(Context.Level.GetBlockTypeAt(Context.Pos - FIntVector(0, 0, 1))))
	{
		return FBlockCellState{ EBlockType::CaveVinesPlant, 0 };
	}
	return FBlockCellState{ GetDefinition().BlockType, GetDefinition().SetValue(0, BSP::Age, Context.Level.GetRandom().RandHelper(GCaveVinesMaxAge)) };
}

FBlockCellState FCaveVinesBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// GrowingPlantHeadBlock.updateShape: ispod je vrijeza -> tijelo s bobicama vrha (updateBodyAfterConvertedFromHead)
	if (!IsCaveVines(Level.GetBlockTypeAt(Pos - FIntVector(0, 0, 1))))
	{
		return { GetDefinition().BlockType, State };
	}
	const FBlockDefinition* Body = Level.GetRegistry()->GetBlockDefinition(EBlockType::CaveVinesPlant);
	return { EBlockType::CaveVinesPlant, Body ? Body->SetValue(0, BSP::Berries, GetDefinition().GetValue(State, BSP::Berries)) : (uint16)0 };
}

void FCaveVinesBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// GrowingPlantHeadBlock.randomTick: age < 25 i nextDouble() < 0.1 -> u zrak ispod (canGrowInto: isAir) dode vrh
	// starosti age + 1 (getGrowIntoState: cycle), a CaveVinesBlock mu doda bobice s 0.11 (setBlockAndUpdate). Stari
	// vrh tada postane tijelo (updateShape).
	const FBlockDefinition& Def = GetDefinition();
	const int32 Age = Def.GetValue(State, BSP::Age);
	if (Age >= GCaveVinesMaxAge || Random.FRand() >= GCaveVinesGrowChance)
	{
		return;
	}
	const FIntVector Below = Pos - FIntVector(0, 0, 1);
	if (!VoxelGrid::IsValidZ(Below.Z) || Level.GetBlockTypeAt(Below) != EBlockType::Air)
	{
		return;
	}
	uint16 Grown = Def.SetValue(State, BSP::Age, Age + 1);
	Grown = Def.SetValue(Grown, BSP::Berries, Random.FRand() < GCaveVinesBerryChance);
	Level.SetBlockType(Below.X, Below.Y, Below.Z, Def.BlockType, Grown);
}

FBlockCellState FCaveVinesPlantBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// GrowingPlantBodyBlock.updateShape: ispod nije vrijeza -> vrh nasumicne starosti s bobicama tijela
	// (updateHeadAfterConvertedFromBody)
	if (IsCaveVines(Level.GetBlockTypeAt(Pos - FIntVector(0, 0, 1))))
	{
		return { GetDefinition().BlockType, State };
	}
	const FBlockDefinition* Head = Level.GetRegistry()->GetBlockDefinition(EBlockType::CaveVines);
	uint16 HeadState = Head ? Head->SetValue(0, BSP::Age, Level.GetRandom().RandHelper(GCaveVinesMaxAge)) : 0;
	HeadState = Head ? Head->SetValue(HeadState, BSP::Berries, GetDefinition().GetValue(State, BSP::Berries)) : 0;
	return { EBlockType::CaveVines, HeadState };
}

// === BAMBUS ===

bool FBambooStalkBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BambooStalkBlock.canSurvive: ispod je blok s oznakom bamboo_plantable_on
	return Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)), TEXT("bamboo_plantable_on"));
}

TOptional<FBlockCellState> FBambooStalkBlock::GetBlockForPlacement(const FBlockPlaceContext& Context) const
{
	// BambooStalkBlock.getStateForPlacement: na mladici bambus starosti 0, na bambusu bambus starosti 1 ako je
	// donji star, ispod bambusa bambus njegove starosti, inace mladica; bez podloge nista
	const IVoxelLevelReader& Level = Context.Level;
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Up(0, 0, 1);
	const EBlockType Below = Level.GetBlockTypeAt(Context.Pos - Up);
	if (!Level.GetRegistry()->HasBlockTag(Below, TEXT("bamboo_plantable_on")))
	{
		return {};
	}
	const auto Age = [&Level, &Def](const FIntVector& At) { return Def.GetValue(Level.GetBlockStateAt(At), BSP::Age); };
	if (Below == EBlockType::BambooSapling)
	{
		return FBlockCellState{ Def.BlockType, 0 };
	}
	if (Below == Def.BlockType)
	{
		return FBlockCellState{ Def.BlockType, Def.SetValue(0, BSP::Age, Age(Context.Pos - Up) != 0 ? 1 : 0) };
	}
	if (Level.GetBlockTypeAt(Context.Pos + Up) == Def.BlockType)
	{
		return FBlockCellState{ Def.BlockType, Def.SetValue(0, BSP::Age, Age(Context.Pos + Up)) };
	}
	return FBlockCellState{ EBlockType::BambooSapling, 0 };
}

FBlockCellState FBambooStalkBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BambooStalkBlock.updateShape: bambus iznad je stariji -> ovaj odraste (state.cycle(AGE))
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	if (Level.GetBlockTypeAt(Above) != Def.BlockType || Def.GetValue(State, BSP::Age) != 0 || Def.GetValue(Level.GetBlockStateAt(Above), BSP::Age) == 0)
	{
		return { Def.BlockType, State };
	}
	return { Def.BlockType, Def.SetValue(State, BSP::Age, 1) };
}

void FBambooStalkBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// BambooStalkBlock.updateShape: bez oslonca tick za jedan tick, koji ga razbije
	ScheduleTickIfUnsupported(Level, Pos, State);
}

void FBambooStalkBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	DestroyIfUnsupported(Level, Pos, State);
}

bool FBambooSaplingBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BambooSaplingBlock.canSurvive: ispod je blok s oznakom bamboo_plantable_on
	return Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)), TEXT("bamboo_plantable_on"));
}

FBlockCellState FBambooSaplingBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BambooSaplingBlock.updateShape: bambus iznad -> mladica postane bambus (zadano stanje)
	if (Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) != EBlockType::Bamboo)
	{
		return { GetDefinition().BlockType, State };
	}
	return { EBlockType::Bamboo, 0 };
}

// === VELIKI KAPLJICASTI LIST ===

bool FBigDripleafBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BigDripleafBlock.canSurvive: ispod je list, stabljika ili oznaka big_dripleaf_placeable
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	const EBlockBehavior BelowBehavior = BehaviorAt(Level, Below);
	return Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Below), TEXT("big_dripleaf_placeable"))
		|| BelowBehavior == EBlockBehavior::BigDripleaf || BelowBehavior == EBlockBehavior::BigDripleafStem;
}

TOptional<uint16> FBigDripleafBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// BigDripleafBlock.getStateForPlacement: na listu ili stabljici preuzme njihov smjer, inace gleda prema igracu
	const FIntVector Below = Context.Pos - FIntVector(0, 0, 1);
	const EBlockType BelowType = Context.Level.GetBlockTypeAt(Below);
	const FBlockDefinition* BelowDef = Context.Level.GetRegistry()->GetBlockDefinition(BelowType);
	const bool bOnDripleaf = BelowDef && (BelowDef->Behavior == EBlockBehavior::BigDripleaf || BelowDef->Behavior == EBlockBehavior::BigDripleafStem);
	const FIntVector Facing = bOnDripleaf ? BelowDef->GetValue(Context.Level.GetBlockStateAt(Below), BSP::Facing) : Context.HorizontalDirection * -1;
	return GetDefinition().SetValue(0, BSP::Facing, Facing);
}

FBlockCellState FBigDripleafBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BigDripleafBlock.updateShape: list iznad -> ovaj postane stabljika istog smjera (withPropertiesOf)
	const FBlockDefinition& Def = GetDefinition();
	if (Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) != Def.BlockType)
	{
		return { Def.BlockType, State };
	}
	const FBlockDefinition* Stem = Level.GetRegistry()->GetBlockDefinition(EBlockType::BigDripleafStem);
	return { EBlockType::BigDripleafStem, Stem ? Stem->SetValue(0, BSP::Facing, Def.GetValue(State, BSP::Facing)) : (uint16)0 };
}

void FBigDripleafBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// BigDripleafBlock.tick (bez redstonea): unstable -> partial i partial -> full uz zvuk naginjanja, full -> none
	// (resetTilt: zvuk podizanja)
	const ETilt Tilt = GetDefinition().GetValue(State, BSP::Tilt);
	if (Tilt == ETilt::Unstable)
	{
		SetTilt(Level, Pos, State, ETilt::Partial, TEXT("block.big_dripleaf.tilt_down"));
	}
	else if (Tilt == ETilt::Partial)
	{
		SetTilt(Level, Pos, State, ETilt::Full, TEXT("block.big_dripleaf.tilt_down"));
	}
	else if (Tilt == ETilt::Full)
	{
		SetTilt(Level, Pos, State, ETilt::None, TEXT("block.big_dripleaf.tilt_up"));
	}
}

void FBigDripleafBlock::SetTilt(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, ETilt Tilt, const TCHAR* Sound) const
{
	// BigDripleafBlock.setTiltAndScheduleTick: nagib (setBlock s flagom 2), zvuk ako ga ima, tick za sljedeci nagib
	Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Tilt, Tilt));
	if (Sound)
	{
		PlayRandomPitchSound(Level, Pos, Sound);
	}
	const int32 Delay = TiltDelay(Tilt);
	if (Delay > 0)
	{
		Level.ScheduleBlockTick(Pos, Delay);
	}
}

bool FBigDripleafStemBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BigDripleafStemBlock.canSurvive: ispod stabljika ili oznaka big_dripleaf_placeable, a iznad stabljika ili list
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	const bool bPlaceable = Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Below), TEXT("big_dripleaf_placeable"));
	const EBlockBehavior AboveBehavior = BehaviorAt(Level, Pos + FIntVector(0, 0, 1));
	return (bPlaceable || BehaviorAt(Level, Below) == EBlockBehavior::BigDripleafStem)
		&& (AboveBehavior == EBlockBehavior::BigDripleafStem || AboveBehavior == EBlockBehavior::BigDripleaf);
}

void FBigDripleafStemBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// BigDripleafStemBlock.updateShape: bez oslonca tick za jedan tick, koji je razbije
	ScheduleTickIfUnsupported(Level, Pos, State);
}

void FBigDripleafStemBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	DestroyIfUnsupported(Level, Pos, State);
}
