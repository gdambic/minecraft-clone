#include "SignBlock.h"
#include "BlockRegistry.h"
#include "ContainerMenu.h"
#include "GameFramework/Actor.h"
#include "MinecraftClone.h"

namespace BSP = BlockStateProperties;

int32 SignBlock::RotationSegment(float Degrees)
{
	return FMath::FloorToInt32(Degrees * (16.f / 360.f) + 0.5f) & 15;
}

EBlockUseResult FSignBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	bool bFront = true;
	const FVector PlayerLocation = Context.Player ? Context.Player->GetActorLocation() : FVector::ZeroVector;
	if (!InOutHeld.IsEmpty() && Level.UseSignAt(Pos, InOutHeld.ItemType, PlayerLocation, bFront) == ESignUse::Applied)
	{
		InOutHeld.Shrink(1);
		return EBlockUseResult::Success;
	}
	return EBlockUseResult::TryWithEmptyHand;
}

bool FSignBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	bool bFront = true;
	const FVector PlayerLocation = Context.Player ? Context.Player->GetActorLocation() : FVector::ZeroVector;
	if (Level.UseSignAt(Pos, EItemType::None, PlayerLocation, bFront) != ESignUse::OpenEditor)
	{
		return false;
	}
	if (Context.MenuOpener)
	{
		Context.MenuOpener->OpenTextEdit(Pos, bFront);
	}
	return true;
}

// === STOJECI ===

bool FStandingSignBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// StandingSignBlock.canSurvive: level.getBlockState(pos.below()).isSolid()
	const UBlockRegistry* Registry = Level.GetRegistry();
	return Registry && Registry->HasBlockTag(Level.GetBlockTypeAt(Pos + FIntVector(0, 0, -1)), TEXT("legacy_solid"));
}

TOptional<uint16> FStandingSignBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// StandingSignBlock.getStateForPlacement: RotationSegment.convertToSegment(yRot + 180)
	return GetDefinition().SetValue(0, BSP::Rotation, SignBlock::RotationSegment(Context.GetRotation() + 180.f));
}

// === ZIDNI ===

bool FWallSignBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// WallSignBlock.canSurvive: blok iza znaka je cvrsta tvar (isSolid), ne nuzno puna stranica - znak drzi i na ploci
	// i na drugom znaku
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FIntVector Facing = GetDefinition().GetFacing(State);
	return Registry && Facing != FIntVector::ZeroValue && Registry->HasBlockTag(Level.GetBlockTypeAt(Pos - Facing), TEXT("legacy_solid"));
}

TOptional<uint16> FWallSignBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// WallSignBlock.getStateForPlacement: prvi vodoravni smjer s popisa u kojem blok iza moze nositi znak; znak gleda
	// od njega
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		const uint16 Candidate = GetDefinition().SetValue(0, BSP::Facing, Direction * -1);
		if (CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

// === VISECI SA STROPA ===

bool FCeilingHangingSignBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// CeilingHangingSignBlock.canSurvive: isFaceSturdy(above, DOWN, SupportType.CENTER) - puna donja stranica ili
	// njezina sredina (ograda, lanac, drugi viseci znak)
	return Level.CanSupportCenter(Pos + FIntVector(0, 0, 1), /*bTop=*/false);
}

TOptional<uint16> FCeilingHangingSignBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// CeilingHangingSignBlock.getStateForPlacement (provjereno u bytecodeu): znak visi s lancima u obliku slova V
	// (attached) kad donja stranica bloka iznad nije puna ili igrac drzi Shift. Ispod viseceg znaka iste osi kao pogled
	// je ravan i okrenut kao on
	const IVoxelLevelReader& Level = Context.Level;
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FIntVector Above = Context.Pos + FIntVector(0, 0, 1);
	const EBlockType AboveType = Level.GetBlockTypeAt(Above);
	const uint16 AboveState = Level.GetBlockStateAt(Above);
	const FBlockDefinition* AboveDef = Registry ? Registry->GetBlockDefinition(AboveType) : nullptr;
	const float YRot = Context.GetRotation();

	// Direction.fromYRot: from2DDataValue(floor(yRot / 90 + 0.5) & 3), redom jug, zapad, sjever, istok
	static const FIntVector ByData2D[4] = { FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0), FIntVector(1, 0, 0) };
	const FIntVector Look = ByData2D[FMath::FloorToInt32(YRot / 90.f + 0.5f) & 3];
	const auto SameAxis = [&Look](const FIntVector& Other) { return Other.X * Look.X + Other.Y * Look.Y != 0; };

	bool bAttached = !Level.IsFaceSturdy(Above, FIntVector(0, 0, -1)) || Context.bSecondaryUse;
	if (AboveDef && Registry->HasBlockTag(AboveType, TEXT("all_hanging_signs")) && !Context.bSecondaryUse)
	{
		if (AboveDef->Behavior == EBlockBehavior::WallHangingSign)
		{
			bAttached = SameAxis(AboveDef->GetFacing(AboveState)) ? false : bAttached;
		}
		else if (AboveDef->Behavior == EBlockBehavior::CeilingHangingSign)
		{
			// RotationSegment.convertToDirection: 0 sjever, 4 istok, 8 jug, 12 zapad, ostalo nista
			const int32 Rotation = AboveDef->GetValue(AboveState, BSP::Rotation);
			static const FIntVector BySegment[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
			if (Rotation % 4 == 0 && SameAxis(BySegment[Rotation / 4]))
			{
				bAttached = false;
			}
		}
	}

	// Ravan znak gleda suprotno od pogleda (convertToSegment(Direction) = get2DDataValue * 4), V-znak u jednom od 16
	// smjerova kao stojeci
	const int32 Rotation = bAttached ? SignBlock::RotationSegment(YRot + 180.f)
		: ((FMath::FloorToInt32(YRot / 90.f + 0.5f) + 2) & 3) * 4;
	const uint16 State = GetDefinition().SetValue(0, BSP::Attached, bAttached);
	return GetDefinition().SetValue(State, BSP::Rotation, Rotation);
}

// === VISECI SA ZIDA ===

TOptional<uint16> FWallHangingSignBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// WallHangingSignBlock.getStateForPlacement: vodoravni smjer koji nije na osi kliknute stranice; znak gleda suprotno
	// od njega, a greda mora imati oslonac (canPlace)
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		if (Direction.Z != 0 || (Direction.X != 0 && Context.ClickedFace.X != 0) || (Direction.Y != 0 && Context.ClickedFace.Y != 0))
		{
			continue;
		}
		const uint16 Candidate = GetDefinition().SetValue(0, BSP::Facing, Direction * -1);
		if (CanPlace(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

bool FWallHangingSignBlock::CanPlace(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// WallHangingSignBlock.canPlace: greda se drzi bloka lijevo ili desno od znaka (smjer getClockWise ili
	// getCounterClockWise od facing). canAttachTo: susjed je zidni viseci znak iste osi ili mu je stranica prema znaku
	// puna (SupportType.FULL)
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FIntVector Facing = GetDefinition().GetFacing(State);
	if (!Registry || Facing == FIntVector::ZeroValue)
	{
		return false;
	}
	// Vodoravno okomito na facing: (x, y) -> (-y, x) i suprotno
	const FIntVector Sides[2] = { FIntVector(-Facing.Y, Facing.X, 0), FIntVector(Facing.Y, -Facing.X, 0) };
	for (const FIntVector& Side : Sides)
	{
		const FIntVector Neighbor = Pos + Side;
		const EBlockType NeighborType = Level.GetBlockTypeAt(Neighbor);
		if (Registry->HasBlockTag(NeighborType, TEXT("wall_hanging_signs")))
		{
			const FIntVector NeighborFacing = Registry->GetBlockDefinition(NeighborType)->GetFacing(Level.GetBlockStateAt(Neighbor));
			if (NeighborFacing.X * Facing.X + NeighborFacing.Y * Facing.Y != 0)
			{
				return true;
			}
		}
		else if (Level.IsFaceSturdy(Neighbor, Side * -1))
		{
			return true;
		}
	}
	return false;
}
