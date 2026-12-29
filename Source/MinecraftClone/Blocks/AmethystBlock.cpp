#include "AmethystBlock.h"
#include "BlockRegistry.h"
#include "VoxelChunk.h"

namespace BSP = BlockStateProperties;

namespace
{
	// Direction.values() redom (BuddingAmethystBlock.DIRECTIONS): down, up, north, south, west, east
	const FIntVector GAmethystDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
}

bool FAmethystClusterBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// AmethystClusterBlock.canSurvive: blok u smjeru facing.getOpposite() ima cvrstu stranicu facing
	const FIntVector Facing = GetDefinition().GetFacing(State);
	return Facing != FIntVector::ZeroValue && Level.IsFaceSturdy(Pos - Facing, Facing);
}

TOptional<uint16> FAmethystClusterBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// AmethystClusterBlock.getStateForPlacement: facing = getClickedFace (pupoljak raste od kliknute stranice)
	const FIntVector Facing = Context.ClickedFace == FIntVector::ZeroValue ? FIntVector(0, 0, 1) : Context.ClickedFace;
	return GetDefinition().SetValue(0, BSP::Facing, Facing);
}

void FBuddingAmethystBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// BuddingAmethystBlock.randomTick: s 1/5 odabere jedan od sest smjerova. U zrak (canClusterGrowAtState; vode u
	// celijama igra nema) dode mali pupoljak, a pupoljak koji gleda u taj smjer naraste za stupanj: mali -> srednji ->
	// veliki -> grozd. Novi blok gleda u odabrani smjer (setBlockAndUpdate)
	if (Random.RandHelper(GrowthChance) != 0)
	{
		return;
	}
	const FIntVector Direction = GAmethystDirections[Random.RandHelper(6)];
	const FIntVector Target = Pos + Direction;
	const UBlockRegistry* Registry = Level.GetRegistry();
	if (!VoxelGrid::IsValidZ(Target.Z) || !Registry)
	{
		return;
	}
	const EBlockType Current = Level.GetBlockTypeAt(Target);
	EBlockType Grown = EBlockType::Air;
	if (Current == EBlockType::Air)
	{
		Grown = EBlockType::SmallAmethystBud;
	}
	else if (Current == EBlockType::SmallAmethystBud || Current == EBlockType::MediumAmethystBud || Current == EBlockType::LargeAmethystBud)
	{
		const FBlockDefinition* CurrentDef = Registry->GetBlockDefinition(Current);
		if (CurrentDef && CurrentDef->GetFacing(Level.GetBlockStateAt(Target)) == Direction)
		{
			Grown = Current == EBlockType::SmallAmethystBud ? EBlockType::MediumAmethystBud
				: Current == EBlockType::MediumAmethystBud ? EBlockType::LargeAmethystBud
				: EBlockType::AmethystCluster;
		}
	}
	const FBlockDefinition* GrownDef = Grown != EBlockType::Air ? Registry->GetBlockDefinition(Grown) : nullptr;
	if (GrownDef)
	{
		Level.SetBlockType(Target.X, Target.Y, Target.Z, Grown, GrownDef->SetValue(0, BSP::Facing, Direction));
	}
}
