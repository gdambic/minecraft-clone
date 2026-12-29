#include "HangingPlantBlock.h"
#include "BlockRegistry.h"
#include "MultifaceBlock.h"
#include "VoxelChunk.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** ParticleLimit.SPORE_BLOSSOM: najvise toliko cestica spora u zraku */
	constexpr int32 GSporeAirLimit = 1000;
}

bool FHangingRootsBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// HangingRootsBlock.canSurvive: cvrsta donja stranica bloka iznad
	return Level.IsFaceSturdy(Pos + FIntVector(0, 0, 1), FIntVector(0, 0, -1));
}

bool FHangingMossBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// HangingMossBlock.canStayAtPosition: puna stranica bloka iznad (MultifaceBlock.canAttachTo) ili ista mahovina
	return FMultifaceBlock::CanAttachTo(Level, Pos, FIntVector(0, 0, 1))
		|| Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) == GetDefinition().BlockType;
}

FBlockCellState FHangingMossBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// HangingMossBlock.updateShape: vrh (tip) je mahovina ispod koje nije ista mahovina
	const FBlockDefinition& Def = GetDefinition();
	return { Def.BlockType, Def.SetValue(State, BSP::Tip, Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)) != Def.BlockType) };
}

void FHangingMossBlock::OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const
{
	// HangingMossBlock.updateShape: bez oslonca tick za jedan tick, koji je razbije
	ScheduleTickIfUnsupported(Level, Pos, State);
}

void FHangingMossBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// HangingMossBlock.tick: bez oslonca level.destroyBlock(pos, true)
	DestroyIfUnsupported(Level, Pos, State);
}

bool FHangingMossBlock::AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// HangingMossBlock.animateTick: jednom u 500 zvuk, ako mahovina visi s debla ili lisca blijedog hrasta
	if (Random.RandHelper(500) != 0)
	{
		return false;
	}
	const EBlockType AboveType = Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1));
	if (Level.GetRegistry()->HasBlockTag(AboveType, TEXT("pale_oak_logs")) || AboveType == EBlockType::PaleOakLeaves)
	{
		Level.PlayEventSoundAt(Pos, TEXT("block.pale_hanging_moss.idle"));
	}
	return false;
}

FIntVector FHangingMossBlock::GetTip(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	// HangingMossBlock.getTip: niz prema dolje dok je ondje ista mahovina
	FIntVector Tip = Pos;
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	while (VoxelGrid::IsValidZ(Tip.Z - 1) && Level.GetBlockTypeAt(Tip - FIntVector(0, 0, 1)) == Type)
	{
		Tip.Z--;
	}
	return Tip;
}

bool FSporeBlossomBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// SporeBlossomBlock.canSurvive: Block.canSupportCenter(above, DOWN) - puna donja stranica ili njezina sredina
	// (ograda, lanac); vode nema
	return Level.CanSupportCenter(Pos + FIntVector(0, 0, 1), /*bTop=*/false);
}

bool FSporeBlossomBlock::AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// SporeBlossomBlock.animateTick: spora koja pada iz cvijeta (0.7 bloka iznad dna celije), pa 14 pokusaja
	// spore u zraku: celija do 10 vodoravno i do 9 ispod cvijeta koja nema punu koliziju. Minecraftove
	// koordinate pocinju u kutu celije, a nase u sredistu.
	const double FallX = Pos.X - 0.5 + Random.FRand();
	const double FallUp = Pos.Z - 0.5 + 0.7;
	const double FallY = Pos.Y - 0.5 + Random.FRand();
	Level.AddParticle(SporeFallParticleKind, FVector(FallX, FallY, FallUp));
	for (int32 Attempt = 0; Attempt < 14; Attempt++)
	{
		const int32 DX = Random.RandRange(-10, 10);
		const int32 DUp = -Random.RandHelper(10);
		const int32 DY = Random.RandRange(-10, 10);
		const FIntVector Cell = Pos + FIntVector(DX, DY, DUp);
		if (Level.IsCollisionFullBlock(Cell))
		{
			continue;
		}
		const double X = Cell.X - 0.5 + Random.FRand();
		const double Up = Cell.Z - 0.5 + Random.FRand();
		const double Y = Cell.Y - 0.5 + Random.FRand();
		if (Level.GetParticleCount(SporeAirParticleKind) < GSporeAirLimit)
		{
			Level.AddParticle(SporeAirParticleKind, FVector(X, Y, Up), FVector(0.0, 0.0, -0.8));
		}
	}
	return true;
}
