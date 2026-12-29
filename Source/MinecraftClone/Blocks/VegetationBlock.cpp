#include "VegetationBlock.h"
#include "BlockRegistry.h"
#include "VoxelChunk.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** timeline/day.json, gameplay/eyeblossom_open: true od ticka 12600, false od 23401 (dan ima 24000) */
	constexpr int64 GEyeblossomOpenFrom = 12600;
	constexpr int64 GEyeblossomOpenUntil = 23401;
}

bool FPlantBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// VegetationBlock.canSurvive -> mayPlaceOn(blok ispod): oznaka dirt ili oranica (igra je nema);
	// AzaleaBlock i MangrovePropaguleBlock jos i glina, DryVegetationBlock oznaka dry_vegetation_may_place_on
	return Level.GetRegistry()->PlantMayPlaceOn(GetDefinition(), Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)));
}

bool FMangrovePropaguleBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// MangrovePropaguleBlock.canSurvive: viseca sadnica treba lisce mangrove iznad
	if (GetDefinition().GetValue(State, BSP::Hanging))
	{
		return Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) == EBlockType::MangroveLeaves;
	}
	return FPlantBlock::CanSurvive(Level, Pos, State);
}

TOptional<uint16> FMangrovePropaguleBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// MangrovePropaguleBlock.getStateForPlacement: postavljena sadnica je odrasla (age 4), ne visi
	return GetDefinition().SetValue(0, BSP::Age, 4);
}

bool FDoublePlantBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// DoublePlantBlock.canSurvive: gornja polovica stoji na donjoj iste biljke, donja kao ostale biljke
	const FBlockDefinition& Def = GetDefinition();
	if (Def.GetValue(State, BSP::DoubleBlockHalf) == EDoubleBlockHalf::Upper)
	{
		const FIntVector Below = Pos + FIntVector(0, 0, -1);
		return Level.GetBlockTypeAt(Below) == Def.BlockType
			&& Def.GetValue(Level.GetBlockStateAt(Below), BSP::DoubleBlockHalf) == EDoubleBlockHalf::Lower;
	}
	return FPlantBlock::CanSurvive(Level, Pos, State);
}

TOptional<uint16> FDoublePlantBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// DoublePlantBlock.getStateForPlacement: celija iznad mora biti zamjenjiva (zrak, trava). Mali kapljicasti list
	// (SmallDripleafBlock) gleda prema igracu, a gornja polovica preuzme smjer
	const FIntVector Above = Context.Pos + FIntVector(0, 0, 1);
	if (!VoxelGrid::IsValidZ(Above.Z)
		|| (Context.Level.GetBlockTypeAt(Above) != EBlockType::Air && !Context.Level.IsReplaceableFor(Above, Context.Item)))
	{
		return {};
	}
	const FBlockDefinition& Def = GetDefinition();
	const uint16 Facing = Def.HasProperty(BSP::Facing) ? Def.SetValue(0, BSP::Facing, Context.HorizontalDirection * -1) : 0;
	return Def.SetValue(Facing, BSP::DoubleBlockHalf, EDoubleBlockHalf::Lower);
}

void FDoublePlantBlock::SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// DoublePlantBlock.setPlacedBy: gornja polovica preko onoga sto je iznad (zrak ili trava, bez plijena)
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const uint16 Upper = GetDefinition().SetValue(State, BSP::DoubleBlockHalf, EDoubleBlockHalf::Upper);
	if (Level.GetBlockTypeAt(Above) == EBlockType::Air)
	{
		Level.PlaceBlockAt(Above, GetDefinition().BlockType, Upper);
	}
	else
	{
		Level.SetBlockType(Above.X, Above.Y, Above.Z, GetDefinition().BlockType, Upper);
	}
}

FBlockCellState FDoublePlantBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// DoublePlantBlock.updateShape: donja polovica bez gornje postaje zrak (ispadne kao blok bez alata, kao
	// updateOrDestroy)
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	if (Def.GetValue(State, BSP::DoubleBlockHalf) == EDoubleBlockHalf::Lower
		&& (Level.GetBlockTypeAt(Above) != Def.BlockType || Def.GetValue(Level.GetBlockStateAt(Above), BSP::DoubleBlockHalf) != EDoubleBlockHalf::Upper))
	{
		return { EBlockType::Air, 0 };
	}
	return { Def.BlockType, State };
}

void FEyeblossomBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	TryChangingState(Level, Pos, /*bLongSound=*/false);
}

void FEyeblossomBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	TryChangingState(Level, Pos, /*bLongSound=*/true);
}

bool FEyeblossomBlock::IsOpenTime(int64 DayTime)
{
	const int64 Time = ((DayTime % 24000) + 24000) % 24000;
	return Time >= GEyeblossomOpenFrom && Time < GEyeblossomOpenUntil;
}

void FEyeblossomBlock::TryChangingState(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bLongSound) const
{
	// EyeblossomBlock.tryChangingState: cvijet koji vec odgovara dobu dana ne radi nista
	const EBlockType Type = GetDefinition().BlockType;
	const bool bOpen = Type == EBlockType::OpenEyeblossom;
	if (IsOpenTime(Level.GetDayTime()) == bOpen)
	{
		return;
	}
	Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);

	// Type.transform(): zvuk nove vrste - dugi iz nasumicnog ticka, kratki iz odgodenog
	Level.PlayEventSoundAt(Pos, bOpen ? (bLongSound ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.close"))
		: (bLongSound ? TEXT("block.eyeblossom.open_long") : TEXT("block.eyeblossom.open")));

	// Val: isti cvjetovi (stara vrsta) u kvadru +-3, +-2 (visina), +-3 dobiju odgodeni tick nakon
	// nextIntBetweenInclusive(d * 5, d * 10) tickova, d = udaljenost
	for (int32 DZ = -2; DZ <= 2; DZ++)
	{
		for (int32 DY = -3; DY <= 3; DY++)
		{
			for (int32 DX = -3; DX <= 3; DX++)
			{
				const FIntVector Other = Pos + FIntVector(DX, DY, DZ);
				if (Level.GetBlockTypeAt(Other) == Type)
				{
					const double Distance = FMath::Sqrt((double)(DX * DX + DY * DY + DZ * DZ));
					Level.ScheduleBlockTick(Other, FMath::RandRange((int32)(Distance * 5.0), (int32)(Distance * 10.0)));
				}
			}
		}
	}
}
