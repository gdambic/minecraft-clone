#include "CrossCollisionBlock.h"
#include "BlockRegistry.h"

namespace BSP = BlockStateProperties;

namespace
{
	struct FSide
	{
		FIntVector Direction;
		/** WallBlock.TEST_SHAPES_WALL za tu stranu: x1, z1, x2, z2 u Minecraftovim pikselima */
		float Test[4];
	};

	/** Minecraftov sjever je -z, kod nas -Y (BlockFacing) */
	const FSide GSides[4] = {
		{ FIntVector(0, -1, 0), { 7.f, 0.f, 9.f, 9.f } },
		{ FIntVector(1, 0, 0), { 7.f, 7.f, 16.f, 9.f } },
		{ FIntVector(0, 1, 0), { 7.f, 7.f, 9.f, 16.f } },
		{ FIntVector(-1, 0, 0), { 0.f, 7.f, 9.f, 9.f } },
	};

	/** WallBlock.TEST_SHAPE_POST: Block.column(2, 0, 16) */
	const float GPostTest[4] = { 7.f, 7.f, 9.f, 9.f };
}

FSideNeighbor FCrossCollisionBlock::GetSideNeighbor(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction)
{
	const UBlockRegistry& Registry = *Level.GetRegistry();
	FSideNeighbor Result;
	const FIntVector Neighbor = Pos + Direction;
	Result.Type = Level.GetBlockTypeAt(Neighbor);
	const FBlockDefinition* NeighborDef = Result.Type != EBlockType::Air ? Registry.GetBlockDefinition(Result.Type) : nullptr;
	Result.Behavior = NeighborDef ? NeighborDef->Behavior : EBlockBehavior::None;
	Result.bSolid = !Registry.HasBlockTag(Result.Type, TEXT("connection_exception")) && Level.IsFaceSturdy(Neighbor, Direction * -1);
	if (Result.Behavior == EBlockBehavior::FenceGate)
	{
		const FIntVector GateFacing = NeighborDef->GetFacing(Level.GetBlockStateAt(Neighbor));
		Result.bGate = (GateFacing.X == 0) != (Direction.X == 0);
	}
	return Result;
}

FBlockCellState FCrossCollisionBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	const UBlockRegistry& Registry = *Level.GetRegistry();
	uint16 Result = State;
	for (const FSide& Side : GSides)
	{
		Result = GetDefinition().SetValue(Result, *BSP::BySide(Side.Direction), ConnectsTo(Registry, GetSideNeighbor(Level, Pos, Side.Direction)));
	}
	return { GetDefinition().BlockType, Result };
}

bool FFenceBlock::ConnectsTo(const UBlockRegistry& Registry, const FSideNeighbor& Neighbor) const
{
	// FenceBlock.connectsTo: cvrsta stranica, vrata ograde ili ograda iste vrste (drvena s drvenom)
	return Neighbor.bSolid || Neighbor.bGate || (Registry.HasBlockTag(Neighbor.Type, TEXT("fences"))
		&& Registry.HasBlockTag(Neighbor.Type, TEXT("wooden_fences")) == Registry.HasBlockTag(GetDefinition().BlockType, TEXT("wooden_fences")));
}

bool FIronBarsBlock::ConnectsTo(const UBlockRegistry& Registry, const FSideNeighbor& Neighbor) const
{
	// IronBarsBlock.attachsTo: cvrsta stranica, resetka ili ploca, zid
	return Neighbor.bSolid || Neighbor.Behavior == EBlockBehavior::Pane || Registry.HasBlockTag(Neighbor.Type, TEXT("walls"));
}

FBlockCellState FWallBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	const UBlockRegistry& Registry = *Level.GetRegistry();
	const FBlockDefinition& Def = GetDefinition();

	// WallBlock.updateSides/makeWallState: strana spojena po WallBlock.connectsTo (zid, cvrsta stranica, resetka ili
	// ploca, vrata ograde) je visoka kad je blok iznad pokriva, inace niska
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	uint16 Result = State;
	EWallSide Sides[4];
	for (int32 Index = 0; Index < 4; Index++)
	{
		const FSideNeighbor Neighbor = FCrossCollisionBlock::GetSideNeighbor(Level, Pos, GSides[Index].Direction);
		const bool bConnects = Registry.HasBlockTag(Neighbor.Type, TEXT("walls")) || Neighbor.bSolid
			|| Neighbor.Behavior == EBlockBehavior::Pane || Neighbor.bGate;
		Sides[Index] = !bConnects ? EWallSide::None : IsBottomFaceCovering(Level, Above, GSides[Index].Test) ? EWallSide::Tall : EWallSide::Low;
		Result = Def.SetValue(Result, *BSP::WallBySide(GSides[Index].Direction), Sides[Index]);
	}

	// WallBlock.shouldRaisePost
	bool bPost = false;
	const EBlockType AboveType = Level.GetBlockTypeAt(Above);
	const FBlockDefinition* AboveDef = AboveType != EBlockType::Air ? Registry.GetBlockDefinition(AboveType) : nullptr;
	if (AboveDef && AboveDef->Behavior == EBlockBehavior::Wall && AboveDef->GetValue(Level.GetBlockStateAt(Above), BSP::Up))
	{
		bPost = true;
	}
	else
	{
		const bool bNorth = Sides[0] == EWallSide::None;
		const bool bEast = Sides[1] == EWallSide::None;
		const bool bSouth = Sides[2] == EWallSide::None;
		const bool bWest = Sides[3] == EWallSide::None;
		if ((bNorth && bSouth && bWest && bEast) || bNorth != bSouth || bWest != bEast)
		{
			bPost = true;
		}
		else if ((Sides[0] == EWallSide::Tall && Sides[2] == EWallSide::Tall) || (Sides[1] == EWallSide::Tall && Sides[3] == EWallSide::Tall))
		{
			bPost = false;
		}
		else
		{
			bPost = Registry.HasBlockTag(AboveType, TEXT("wall_post_override")) || IsBottomFaceCovering(Level, Above, GPostTest);
		}
	}
	return { Def.BlockType, Def.SetValue(Result, BSP::Up, bPost) };
}

bool FWallBlock::IsBottomFaceCovering(const IVoxelLevelReader& Level, const FIntVector& Pos, const float Rect[4])
{
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->bHasCollision)
	{
		return false;
	}
	if (Def->bFullCube || Def->Models.Num() == 0)
	{
		return true;
	}

	// Elementi modela stanja koji leze na dnu celije, nakon zakreta stanja i dijela
	// (multipart), kao pravokutnici u Minecraftovim x i z
	const uint16 State = Level.GetBlockStateAt(Pos);
	const FBlockModel* Model = Def->Models.IsValidIndex(Def->GetStateModel(State)) ? Def->Models[Def->GetStateModel(State)].Get() : nullptr;
	if (!Model)
	{
		return false;
	}
	const FQuat StateRotation = Def->GetStateTransform(State, 1.f).GetRotation();
	TArray<FBox2D> Footprint;
	for (const FBlockModelElement& Element : Model->Elements)
	{
		const FQuat Rotation = StateRotation * FQuat(Element.PartRotation);
		const FVector A = Rotation.RotateVector(FVector(Element.From.X - 8.f, Element.From.Z - 8.f, Element.From.Y - 8.f));
		const FVector B = Rotation.RotateVector(FVector(Element.To.X - 8.f, Element.To.Z - 8.f, Element.To.Y - 8.f));
		if (FMath::Min(A.Z, B.Z) > -8.f + 0.01f)
		{
			continue;
		}
		Footprint.Add(FBox2D(FVector2D(FMath::Min(A.X, B.X) + 8.f, FMath::Min(A.Y, B.Y) + 8.f),
			FVector2D(FMath::Max(A.X, B.X) + 8.f, FMath::Max(A.Y, B.Y) + 8.f)));
	}
	// Pokrivenost se provjerava u sredistima cetvrtina piksela
	for (float X = Rect[0] + 0.125f; X < Rect[2]; X += 0.25f)
	{
		for (float Z = Rect[1] + 0.125f; Z < Rect[3]; Z += 0.25f)
		{
			bool bInside = false;
			for (const FBox2D& Box : Footprint)
			{
				bInside |= Box.IsInside(FVector2D(X, Z));
			}
			if (!bInside)
			{
				return false;
			}
		}
	}
	return true;
}
