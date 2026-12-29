#include "DoorBlock.h"
#include "BlockRegistry.h"
#include "VoxelChunk.h"
#include "Dom/JsonObject.h"

using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

namespace
{
	/** BlockSetType.canOpenByHand iz unosa Blocks.json */
	bool ReadOpenByHand(const TSharedPtr<FJsonObject>& Entry)
	{
		bool bOpenByHand = true;
		if (Entry.IsValid())
		{
			Entry->TryGetBoolField(TEXT("openByHand"), bOpenByHand);
		}
		return bOpenByHand;
	}

	/** Entity.getDirection: vodoravni smjer pogleda */
	FIntVector HorizontalLook(const FVector& LookDirection)
	{
		return FMath::Abs(LookDirection.X) >= FMath::Abs(LookDirection.Y)
			? FIntVector(LookDirection.X >= 0. ? 1 : -1, 0, 0) : FIntVector(0, LookDirection.Y >= 0. ? 1 : -1, 0);
	}
}

FDoorBlock::FDoorBlock(const TSharedPtr<FJsonObject>& Entry)
	: bOpenByHand(ReadOpenByHand(Entry))
{
}

bool FDoorBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// DoorBlock.canSurvive: donja polovica na punoj gornjoj stranici, gornja na donjoj polovici. Ovo pitanje igra
	// postavlja i kad se susjed promijeni, gdje Minecraft zove updateShape: tamo gornja polovica prihvaca bilo koja
	// vrata ispod (instanceof DoorBlock) i zatim postane njihova vrsta (UpdateShape)
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	if (GetDefinition().GetValue(State, BSP::DoubleBlockHalf) == EDoubleBlockHalf::Upper)
	{
		const EBlockType BelowType = Level.GetBlockTypeAt(Below);
		const FBlockDefinition* BelowDef = BelowType != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(BelowType) : nullptr;
		return BelowDef && BelowDef->Behavior == EBlockBehavior::Door
			&& BelowDef->GetValue(Level.GetBlockStateAt(Below), BSP::DoubleBlockHalf) == EDoubleBlockHalf::Lower;
	}
	return Level.IsFaceSturdy(Below, FIntVector(0, 0, 1));
}

TOptional<uint16> FDoorBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// DoorBlock.getStateForPlacement: iznad mora biti mjesta; facing = smjer pogleda, sarka po getHinge
	const FIntVector Above = Context.Pos + FIntVector(0, 0, 1);
	if (!VoxelGrid::IsValidZ(Above.Z) || Context.Level.GetBlockTypeAt(Above) != EBlockType::Air)
	{
		return {};
	}
	const FBlockDefinition& Def = GetDefinition();
	uint16 State = Def.SetValue(0, BSP::Facing, Context.HorizontalDirection);
	State = Def.SetValue(State, BSP::DoorHinge, IsHingeRight(Context) ? EDoorHingeSide::Right : EDoorHingeSide::Left);
	return Def.SetValue(State, BSP::DoubleBlockHalf, EDoubleBlockHalf::Lower);
}

void FDoorBlock::SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// DoorBlock.setPlacedBy: gornja polovica istog stanja
	Level.PlaceBlockAt(Pos + FIntVector(0, 0, 1), GetDefinition().BlockType, GetDefinition().SetValue(State, BSP::DoubleBlockHalf, EDoubleBlockHalf::Upper));
}

FBlockCellState FDoorBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// DoorBlock.updateShape: druga polovica su bilo koja vrata (instanceof DoorBlock) suprotne polovice; ova polovica
	// postane njihovo stanje s vlastitom polovicom, pa i njihova vrsta (bakrena vrata koja oksidiraju ili dobiju vosak).
	// Donja polovica bez gornje postaje zrak (ispadne kao blok bez alata, kao updateOrDestroy)
	const FBlockDefinition& Def = GetDefinition();
	const EDoubleBlockHalf Half = Def.GetValue(State, BSP::DoubleBlockHalf);
	const FIntVector Other = Pos + FIntVector(0, 0, Half == EDoubleBlockHalf::Lower ? 1 : -1);
	const EBlockType OtherType = Level.GetBlockTypeAt(Other);
	const uint16 OtherState = Level.GetBlockStateAt(Other);
	const FBlockDefinition* OtherDef = OtherType != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(OtherType) : nullptr;
	const bool bOtherHalf = OtherDef && OtherDef->Behavior == EBlockBehavior::Door
		&& OtherDef->GetValue(OtherState, BSP::DoubleBlockHalf) != Half;
	if (bOtherHalf && OtherType != Def.BlockType)
	{
		return { OtherType, OtherDef->SetValue(OtherState, BSP::DoubleBlockHalf, Half) };
	}
	if (Half == EDoubleBlockHalf::Lower && (OtherType != Def.BlockType || !bOtherHalf))
	{
		return { EBlockType::Air, 0 };
	}
	return { Def.BlockType, bOtherHalf ? Def.SetValue(OtherState, BSP::DoubleBlockHalf, Half) : State };
}

bool FDoorBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// DoorBlock.useWithoutItem: zeljezna se ne otvaraju rukom (klik ide dalje); druga polovica kopira stanje u
	// UpdateShape. playSound: glasnoca 1, visina nextFloat * 0.1 + 0.9
	if (!bOpenByHand)
	{
		return false;
	}
	const bool bOpen = !GetDefinition().GetValue(State, BSP::Open);
	Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Open, bOpen));
	Level.NotifyNeighborsChanged(Pos);
	Level.PlayUseSound(Pos, GetDefinition().BlockType, bOpen, 1.f, FMath::FRand() * 0.1f + 0.9f);
	return true;
}

bool FDoorBlock::CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return GetDefinition().GetValue(State, BSP::DoubleBlockHalf) == EDoubleBlockHalf::Lower;
}

bool FDoorBlock::IsHingeRight(const FBlockPlaceContext& Context)
{
	// DoorBlock.getHinge (provjereno u bytecodeu)
	const IVoxelLevelReader& Level = Context.Level;
	const FIntVector& Pos = Context.Pos;
	const FIntVector& Horizontal = Context.HorizontalDirection;
	const UBlockRegistry& Registry = *Level.GetRegistry();
	const FIntVector Left = CounterClockWise(Horizontal);
	const FIntVector Right = Left * -1;
	const FIntVector Up(0, 0, 1);
	const auto Full = [&Level, &Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry.GetBlockDefinition(Level.GetBlockTypeAt(At));
		return Def && Def->bHasCollision && Def->bFullCube;
	};
	const auto LowerDoor = [&Level, &Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry.GetBlockDefinition(Level.GetBlockTypeAt(At));
		return Def && Def->Behavior == EBlockBehavior::Door && Def->GetValue(Level.GetBlockStateAt(At), BSP::DoubleBlockHalf) == EDoubleBlockHalf::Lower;
	};
	const int32 Balance = (Full(Pos + Left) ? -1 : 0) + (Full(Pos + Left + Up) ? -1 : 0)
		+ (Full(Pos + Right) ? 1 : 0) + (Full(Pos + Right + Up) ? 1 : 0);
	const bool bLeftDoor = LowerDoor(Pos + Left);
	const bool bRightDoor = LowerDoor(Pos + Right);
	if ((bLeftDoor && !bRightDoor) || Balance > 0)
	{
		return true;
	}
	if ((bRightDoor && !bLeftDoor) || Balance < 0)
	{
		return false;
	}
	// Tocka klika unutar celije (Minecraftov x = nas X, z = nas Y), 0..1
	const double Dx = Context.ClickLocation.IsSet() ? Context.ClickLocation->X - Pos.X + 0.5 : 0.5;
	const double Dz = Context.ClickLocation.IsSet() ? Context.ClickLocation->Y - Pos.Y + 0.5 : 0.5;
	const int32 StepX = Horizontal.X;
	const int32 StepZ = Horizontal.Y;
	return (StepX < 0 && Dz < 0.5) || (StepX > 0 && Dz > 0.5) || (StepZ < 0 && Dx > 0.5) || (StepZ > 0 && Dx < 0.5);
}

FTrapDoorBlock::FTrapDoorBlock(const TSharedPtr<FJsonObject>& Entry)
	: bOpenByHand(ReadOpenByHand(Entry))
{
}

TOptional<uint16> FTrapDoorBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// TrapDoorBlock.getStateForPlacement: klik na bocnu stranicu - facing je ta stranica, half po visini klika;
	// inace facing suprotno od pogleda, half po gornjoj/donjoj stranici
	const FBlockDefinition& Def = GetDefinition();
	if (Context.ClickedFace.Z == 0 && Context.ClickedFace != FIntVector::ZeroValue)
	{
		const uint16 State = Def.SetValue(0, BSP::Facing, Context.ClickedFace);
		return Def.SetValue(State, BSP::Half, Context.bClickUpperHalf ? EHalf::Top : EHalf::Bottom);
	}
	const uint16 State = Def.SetValue(0, BSP::Facing, Context.HorizontalDirection * -1);
	return Def.SetValue(State, BSP::Half, Context.ClickedFace.Z > 0 ? EHalf::Bottom : EHalf::Top);
}

bool FTrapDoorBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// TrapDoorBlock.useWithoutItem: zeljezni se ne otvara rukom (klik ide dalje). playSound: glasnoca 1, visina
	// nextFloat * 0.1 + 0.9
	if (!bOpenByHand)
	{
		return false;
	}
	const bool bOpen = !GetDefinition().GetValue(State, BSP::Open);
	Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Open, bOpen));
	Level.NotifyNeighborsChanged(Pos);
	Level.PlayUseSound(Pos, GetDefinition().BlockType, bOpen, 1.f, FMath::FRand() * 0.1f + 0.9f);
	return true;
}

TOptional<uint16> FFenceGateBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// FenceGateBlock.getStateForPlacement: facing = smjer pogleda; in_wall u UpdateShape
	return GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection);
}

FBlockCellState FFenceGateBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// FenceGateBlock: in_wall kad je s bocne strane (os okomita na facing) zid
	const FBlockDefinition& Def = GetDefinition();
	const UBlockRegistry& Registry = *Level.GetRegistry();
	const FIntVector Side = CounterClockWise(Def.GetFacing(State));
	const bool bInWall = Registry.HasBlockTag(Level.GetBlockTypeAt(Pos + Side), TEXT("walls"))
		|| Registry.HasBlockTag(Level.GetBlockTypeAt(Pos - Side), TEXT("walls"));
	return { Def.BlockType, Def.SetValue(State, BSP::InWall, bInWall) };
}

bool FFenceGateBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// FenceGateBlock.useWithoutItem: otvorena se zatvore; zatvorena se otvore od igraca, a ako gledaju prema njemu,
	// okrenu se na njegovu stranu
	const FBlockDefinition& Def = GetDefinition();
	uint16 NewState = State;
	const bool bWasOpen = Def.GetValue(State, BSP::Open);
	if (!bWasOpen)
	{
		const FIntVector Look = HorizontalLook(Context.LookDirection);
		if (Def.GetFacing(State) == Look * -1)
		{
			NewState = Def.SetValue(NewState, BSP::Facing, Look);
		}
	}
	NewState = Def.SetValue(NewState, BSP::Open, !bWasOpen);
	Level.SetBlockStateAt(Pos, NewState);
	Level.NotifyNeighborsChanged(Pos);
	Level.PlayUseSound(Pos, Def.BlockType, !bWasOpen, 1.f, FMath::FRand() * 0.1f + 0.9f);
	return true;
}
