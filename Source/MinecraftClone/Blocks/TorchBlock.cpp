#include "TorchBlock.h"
#include "Dom/JsonObject.h"

namespace BSP = BlockStateProperties;

bool FBaseTorchBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BaseTorchBlock.canSurvive: canSupportCenter gornje stranice bloka ispod
	// (puna stranica ili SupportType.CENTER, npr. zid i ograda)
	return Level.CanSupportCenter(Pos + FIntVector(0, 0, -1), /*bTop=*/true);
}

FTorchBlock::FTorchBlock(const TSharedPtr<FJsonObject>& Entry)
{
	FString Flame;
	if (Entry.IsValid() && Entry->TryGetStringField(TEXT("flameParticle"), Flame))
	{
		FlameParticle = FName(*Flame);
	}
}

bool FTorchBlock::AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// TorchBlock.animateTick: dim i plamen (flameParticle baklje; bakrena: copper_fire_flame)
	const FVector Position = GetFlamePosition(Pos, State);
	Level.AddParticle(SmokeParticleKind, Position);
	Level.AddParticle(FlameParticle == TEXT("copper_fire_flame") ? CopperFlameParticleKind : FlameParticleKind, Position);
	return true;
}

FVector FTorchBlock::GetFlamePosition(const FIntVector& Pos, uint16 State) const
{
	// Sredina celije, 0.7 bloka iznad dna (srediste celije je nasa pozicija, pa +0.2)
	return FVector(Pos.X, Pos.Y, Pos.Z + 0.2);
}

bool FWallTorchBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return CanSurviveOnWall(GetDefinition(), Level, Pos, State);
}

TOptional<uint16> FWallTorchBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	return GetWallPlacement(*this, Context);
}

bool FWallTorchBlock::CanSurviveOnWall(const FBlockDefinition& Def, const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State)
{
	// WallTorchBlock.canSurvive: stranica bloka iza baklje, okrenuta prema njoj
	const FIntVector Facing = Def.GetFacing(State);
	return Facing != FIntVector::ZeroValue && Level.IsFaceSturdy(Pos - Facing, Facing);
}

TOptional<uint16> FWallTorchBlock::GetWallPlacement(const FBlockBehavior& Block, const FBlockPlaceContext& Context)
{
	// WallTorchBlock.getStateForPlacement: prvi vodoravni smjer s popisa (najblizi pogledu, kliknuta stranica prva)
	// u kojem blok iza moze nositi baklju; gleda od njega
	const FBlockDefinition& Def = Block.GetDefinition();
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		const uint16 Candidate = Def.SetValue(0, BSP::Facing, Direction * -1);
		if (Block.CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

FVector FWallTorchBlock::GetFlamePosition(const FIntVector& Pos, uint16 State) const
{
	// WallTorchBlock.animateTick: jos 0.22 gore i 0.27 prema zidu
	const FIntVector Facing = GetDefinition().GetFacing(State);
	return FTorchBlock::GetFlamePosition(Pos, State) + FVector(-0.27 * Facing.X, -0.27 * Facing.Y, 0.22);
}

bool FRedstoneWallTorchBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return FWallTorchBlock::CanSurviveOnWall(GetDefinition(), Level, Pos, State);
}

TOptional<uint16> FRedstoneWallTorchBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	return FWallTorchBlock::GetWallPlacement(*this, Context);
}
