// Spajanje sa susjedima (Docs/PLAN_AllBlocks.md, korak 4b): ograda, zid, staklena ploca i
// resetke mijenjaju stanje kad se promijeni susjed, kao Minecraftov updateShape. Pravila su
// prepisana iz bytecodea FenceBlock.connectsTo, IronBarsBlock.attachsTo i WallBlock
// (connectsTo, updateShape, makeWallState, shouldRaisePost, isCovered). Testovi su u
// Tests/ConnectTest.cpp i Tests/StairTest.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;

namespace
{
	struct FSide
	{
		FIntVector Direction;
		const TCHAR* Name;
		/** WallBlock.TEST_SHAPES_WALL za tu stranu: x1, z1, x2, z2 u Minecraftovim pikselima */
		float Test[4];
	};

	/** Minecraftov sjever je -z, kod nas -Y (BlockFacing) */
	const FSide GSides[4] = {
		{ FIntVector(0, -1, 0), TEXT("north"), { 7.f, 0.f, 9.f, 9.f } },
		{ FIntVector(1, 0, 0), TEXT("east"), { 7.f, 7.f, 16.f, 9.f } },
		{ FIntVector(0, 1, 0), TEXT("south"), { 7.f, 7.f, 9.f, 16.f } },
		{ FIntVector(-1, 0, 0), TEXT("west"), { 0.f, 7.f, 9.f, 9.f } },
	};

	/** WallBlock.TEST_SHAPE_POST: Block.column(2, 0, 16) */
	const float GPostTest[4] = { 7.f, 7.f, 9.f, 9.f };

	bool IsConnecting(EBlockBehavior Behavior)
	{
		return Behavior == EBlockBehavior::Fence || Behavior == EBlockBehavior::Wall || Behavior == EBlockBehavior::Pane
			|| Behavior == EBlockBehavior::Stairs || Behavior == EBlockBehavior::Door || Behavior == EBlockBehavior::FenceGate
			|| Behavior == EBlockBehavior::DoublePlant || Behavior == EBlockBehavior::HugeMushroom || Behavior == EBlockBehavior::MangroveRoots
			|| Behavior == EBlockBehavior::Multiface || Behavior == EBlockBehavior::Vine || Behavior == EBlockBehavior::MossyCarpet
			|| Behavior == EBlockBehavior::HangingMoss || Behavior == EBlockBehavior::CaveVines || Behavior == EBlockBehavior::CaveVinesPlant
			|| Behavior == EBlockBehavior::Bamboo || Behavior == EBlockBehavior::BambooSapling || Behavior == EBlockBehavior::BigDripleaf
			|| Behavior == EBlockBehavior::Chest || Behavior == EBlockBehavior::Bell;
	}

	/** Svih sest stranica bloka, imenima svojstava HugeMushroomBlock (PROPERTY_BY_DIRECTION) */
	const FSide GAllSides[6] = {
		{ FIntVector(0, -1, 0), TEXT("north"), {} },
		{ FIntVector(1, 0, 0), TEXT("east"), {} },
		{ FIntVector(0, 1, 0), TEXT("south"), {} },
		{ FIntVector(-1, 0, 0), TEXT("west"), {} },
		{ FIntVector(0, 0, 1), TEXT("up"), {} },
		{ FIntVector(0, 0, -1), TEXT("down"), {} },
	};
}

bool AVoxelWorld::IsBottomFaceCovering(const FIntVector& Pos, const float Rect[4]) const
{
	// WallBlock.isCovered(above.getCollisionShape().getFaceShape(DOWN), test): tlocrt donje
	// stranice bloka iznad pokriva cijeli testni pravokutnik
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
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
	const uint16 State = GetBlockStateAt(Pos);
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

bool AVoxelWorld::IsClimbableAt(const FIntVector& Pos, FIntVector* OutFacing) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	if (Registry->HasBlockTag(Type, TEXT("climbable")))
	{
		if (OutFacing)
		{
			*OutFacing = Def->GetFacing(State);
			// Povijusa nema facing: zid je iza prve vodoravne stranice koju ima
			if (Def->Behavior == EBlockBehavior::Vine)
			{
				for (const FSide& Side : GSides)
				{
					if (Def->GetStatePropertyValue(State, Side.Name) == TEXT("true"))
					{
						*OutFacing = Side.Direction * -1;
						break;
					}
				}
			}
		}
		return true;
	}
	// trapdoorUsableAsLadder: otvoren poklopac, ispod ljestve istog smjera
	if (Def->Behavior == EBlockBehavior::Trapdoor && Def->GetStatePropertyValue(State, TEXT("open")) == TEXT("true"))
	{
		const FIntVector Below = Pos + FIntVector(0, 0, -1);
		const FBlockDefinition* BelowDef = Registry->GetBlockDefinition(GetBlockTypeAt(Below));
		if (BelowDef && BelowDef->Behavior == EBlockBehavior::Ladder && BelowDef->GetFacing(GetBlockStateAt(Below)) == Def->GetFacing(State))
		{
			if (OutFacing)
			{
				*OutFacing = Def->GetFacing(State);
			}
			return true;
		}
	}
	return false;
}

bool AVoxelWorld::IsModelPassable(const FBlockDefinition& Def, int32 ModelIndex) const
{
	if (!Def.bHasCollision)
	{
		return true;
	}
	// Model kojem stanja imaju praznu Minecraftovu koliziju (otvorena vrata ograde)
	for (int32 State = 0; State < Def.StateCollision.Num(); State++)
	{
		if (Def.GetStateModel(State) == ModelIndex)
		{
			return Def.StateCollision[State].Num() == 0;
		}
	}
	return false;
}

bool AVoxelWorld::IsDoorHingeRight(const FIntVector& Pos, const FIntVector& Horizontal, const FVector* HitLocation) const
{
	// DoorBlock.getHinge (provjereno u bytecodeu)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FIntVector Left = CounterClockWise(Horizontal);
	const FIntVector Right = Left * -1;
	const FIntVector Up(0, 0, 1);
	const auto Full = [this, Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(At)) : nullptr;
		return Def && Def->bHasCollision && Def->bFullCube;
	};
	const auto LowerDoor = [this, Registry](const FIntVector& At)
	{
		const EBlockType Type = GetBlockTypeAt(At);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		return Def && Def->Behavior == EBlockBehavior::Door && Def->GetStatePropertyValue(GetBlockStateAt(At), TEXT("half")) == TEXT("lower");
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
	const FVector Center = const_cast<AVoxelWorld*>(this)->GridToWorld(Pos.X, Pos.Y, Pos.Z);
	const double Dx = HitLocation ? (HitLocation->X - Center.X) / BlockSize + 0.5 : 0.5;
	const double Dz = HitLocation ? (HitLocation->Y - Center.Y) / BlockSize + 0.5 : 0.5;
	const int32 StepX = Horizontal.X;
	const int32 StepZ = Horizontal.Y;
	return (StepX < 0 && Dz < 0.5) || (StepX > 0 && Dz > 0.5) || (StepZ < 0 && Dx > 0.5) || (StepZ > 0 && Dx < 0.5);
}

uint16 AVoxelWorld::GetConnectedState(const FIntVector& Pos, EBlockType Type, uint16 State) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !IsConnecting(Def->Behavior))
	{
		return State;
	}

	if (Def->Behavior == EBlockBehavior::Stairs)
	{
		return Def->WithStatePropertyValue(State, TEXT("shape"), *GetStairsShape(Pos, *Def, State));
	}
	if (Def->Behavior == EBlockBehavior::Chest)
	{
		return GetChestConnectedState(*Def, Type, Pos, State);
	}
	if (Def->Behavior == EBlockBehavior::Bell)
	{
		return GetBellConnectedState(*Def, Pos, State);
	}
	if (Def->Behavior == EBlockBehavior::Door)
	{
		// DoorBlock.updateShape: polovica kopira stanje druge polovice istih vrata (open, hinge, facing)
		const FString Half = Def->GetStatePropertyValue(State, TEXT("half"));
		const FIntVector Other = Pos + FIntVector(0, 0, Half == TEXT("lower") ? 1 : -1);
		const uint16 OtherState = GetBlockStateAt(Other);
		if (GetBlockTypeAt(Other) == Type && Def->GetStatePropertyValue(OtherState, TEXT("half")) != Half)
		{
			return Def->WithStatePropertyValue(OtherState, TEXT("half"), *Half);
		}
		return State;
	}
	if (Def->Behavior == EBlockBehavior::DoublePlant)
	{
		// Polovica nema stanja po susjedima; UpdateConnections samo uklanja donju bez gornje
		return State;
	}
	if (Def->Behavior == EBlockBehavior::CaveVines || Def->Behavior == EBlockBehavior::CaveVinesPlant || Def->Behavior == EBlockBehavior::Bamboo
		|| Def->Behavior == EBlockBehavior::BambooSapling || Def->Behavior == EBlockBehavior::BigDripleaf)
	{
		// Promjene vrste i starosti radi UpdateCavePlantShape (VoxelWorldCavePlants.cpp)
		return State;
	}
	if (Def->Behavior == EBlockBehavior::HugeMushroom)
	{
		// HugeMushroomBlock.updateShape: stranica do istog bloka postaje false i takva ostaje kad susjed ode.
		// Postavljen blok ima sve stranice true, pa ovo daje i getStateForPlacement (!susjed.is(this)).
		uint16 Result = State;
		for (const FSide& Side : GAllSides)
		{
			if (GetBlockTypeAt(Pos + Side.Direction) == Type)
			{
				Result = Def->WithStatePropertyValue(Result, Side.Name, TEXT("false"));
			}
		}
		return Result;
	}
	if (Def->Behavior == EBlockBehavior::MangroveRoots)
	{
		// Ploha s cullface se ne crta (Block.shouldRenderFace) uz isti blok (MangroveRootsBlock.skipRendering)
		// ili uz punu kocku koja zaklanja (canOcclude: lisce i staklo ne zaklanjaju; lisce kod nas ne zaustavlja svjetlo)
		uint16 Result = State;
		for (const FSide& Side : GAllSides)
		{
			const EBlockType Other = GetBlockTypeAt(Pos + Side.Direction);
			const FBlockDefinition* OtherDef = Other != EBlockType::Air ? Registry->GetBlockDefinition(Other) : nullptr;
			const bool bCulled = Other == Type || (OtherDef && OtherDef->bFullCube && OtherDef->bBlocksLight);
			Result = Def->WithStatePropertyValue(Result, Side.Name, bCulled ? TEXT("false") : TEXT("true"));
		}
		return Result;
	}
	if (Def->Behavior == EBlockBehavior::Multiface || Def->Behavior == EBlockBehavior::Vine || Def->Behavior == EBlockBehavior::MossyCarpet)
	{
		// MultifaceBlock, VineBlock i MossyCarpetBlock.updateShape: stranice po osloncu (VoxelWorldFlatPlants.cpp);
		// blok bez ijedne stranice uklanja CanBlockSurvive
		return GetFacesUpdatedState(*Def, Pos, State);
	}
	if (Def->Behavior == EBlockBehavior::HangingMoss)
	{
		// HangingMossBlock.updateShape: vrh (tip) je mahovina ispod koje nije ista mahovina
		return Def->WithStatePropertyValue(State, TEXT("tip"), GetBlockTypeAt(Pos + FIntVector(0, 0, -1)) == Type ? TEXT("false") : TEXT("true"));
	}
	if (Def->Behavior == EBlockBehavior::FenceGate)
	{
		// FenceGateBlock: in_wall kad je s bocne strane (os okomita na facing) zid
		const FIntVector Side = CounterClockWise(Def->GetFacing(State));
		const bool bInWall = Registry->HasBlockTag(GetBlockTypeAt(Pos + Side), TEXT("walls"))
			|| Registry->HasBlockTag(GetBlockTypeAt(Pos - Side), TEXT("walls"));
		return Def->WithStatePropertyValue(State, TEXT("in_wall"), bInWall ? TEXT("true") : TEXT("false"));
	}

	bool bConnects[4];
	for (int32 Index = 0; Index < 4; Index++)
	{
		const FIntVector Neighbor = Pos + GSides[Index].Direction;
		const EBlockType Other = GetBlockTypeAt(Neighbor);
		const EBlockBehavior OtherBehavior = BehaviorByType[(uint16)Other];
		// isFaceSturdy stranice susjeda okrenute prema nama
		const bool bSolid = !Registry->HasBlockTag(Other, TEXT("connection_exception"))
			&& IsFaceSturdy(Neighbor, GSides[Index].Direction * -1);
		// FenceGateBlock.connectsToDirection: vrata ograde okrenuta okomito na smjer spoja
		bool bGate = false;
		if (OtherBehavior == EBlockBehavior::FenceGate)
		{
			const FBlockDefinition* GateDef = Registry->GetBlockDefinition(Other);
			const FIntVector GateFacing = GateDef ? GateDef->GetFacing(GetBlockStateAt(Neighbor)) : FIntVector::ZeroValue;
			bGate = (GateFacing.X == 0) != (GSides[Index].Direction.X == 0);
		}
		switch (Def->Behavior)
		{
		case EBlockBehavior::Fence:
			// FenceBlock.connectsTo: cvrsta stranica ili ograda iste vrste (drvena s drvenom)
			bConnects[Index] = bSolid || bGate || (Registry->HasBlockTag(Other, TEXT("fences"))
				&& Registry->HasBlockTag(Other, TEXT("wooden_fences")) == Registry->HasBlockTag(Type, TEXT("wooden_fences")));
			break;
		case EBlockBehavior::Pane:
			// IronBarsBlock.attachsTo: cvrsta stranica, resetka ili ploca, zid
			bConnects[Index] = bSolid || OtherBehavior == EBlockBehavior::Pane || Registry->HasBlockTag(Other, TEXT("walls"));
			break;
		default:
			// WallBlock.connectsTo: zid, cvrsta stranica, resetka ili ploca
			bConnects[Index] = Registry->HasBlockTag(Other, TEXT("walls")) || bSolid || OtherBehavior == EBlockBehavior::Pane || bGate;
			break;
		}
	}

	uint16 Result = State;
	if (Def->Behavior != EBlockBehavior::Wall)
	{
		for (int32 Index = 0; Index < 4; Index++)
		{
			Result = Def->WithStatePropertyValue(Result, GSides[Index].Name, bConnects[Index] ? TEXT("true") : TEXT("false"));
		}
		return Result;
	}

	// WallBlock.updateSides/makeWallState: spojena strana je visoka kad je blok iznad
	// pokriva, inace niska
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	FString Sides[4];
	for (int32 Index = 0; Index < 4; Index++)
	{
		Sides[Index] = !bConnects[Index] ? TEXT("none") : IsBottomFaceCovering(Above, GSides[Index].Test) ? TEXT("tall") : TEXT("low");
		Result = Def->WithStatePropertyValue(Result, GSides[Index].Name, *Sides[Index]);
	}

	// WallBlock.shouldRaisePost
	bool bPost = false;
	const EBlockType AboveType = GetBlockTypeAt(Above);
	const FBlockDefinition* AboveDef = AboveType != EBlockType::Air ? Registry->GetBlockDefinition(AboveType) : nullptr;
	if (AboveDef && AboveDef->Behavior == EBlockBehavior::Wall && AboveDef->GetStatePropertyValue(GetBlockStateAt(Above), TEXT("up")) == TEXT("true"))
	{
		bPost = true;
	}
	else
	{
		const bool bNorth = Sides[0] == TEXT("none");
		const bool bEast = Sides[1] == TEXT("none");
		const bool bSouth = Sides[2] == TEXT("none");
		const bool bWest = Sides[3] == TEXT("none");
		if ((bNorth && bSouth && bWest && bEast) || bNorth != bSouth || bWest != bEast)
		{
			bPost = true;
		}
		else if ((Sides[0] == TEXT("tall") && Sides[2] == TEXT("tall")) || (Sides[1] == TEXT("tall") && Sides[3] == TEXT("tall")))
		{
			bPost = false;
		}
		else
		{
			bPost = Registry->HasBlockTag(AboveType, TEXT("wall_post_override")) || IsBottomFaceCovering(Above, GPostTest);
		}
	}
	return Def->WithStatePropertyValue(Result, TEXT("up"), bPost ? TEXT("true") : TEXT("false"));
}

FString AVoxelWorld::GetStairsShape(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State) const
{
	// StairBlock.getStairsShape (provjereno u bytecodeu): stepenica ispred s istom polovicom i
	// okomitim smjerom daje vanjski kut, stepenica iza unutarnji; canTakeShape: susjed s druge
	// strane nije stepenica istog smjera i polovice
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FIntVector Facing = BlockFacing::DirectionFromName(Def.GetStatePropertyValue(State, TEXT("facing")));
	const FString Half = Def.GetStatePropertyValue(State, TEXT("half"));
	const auto StairAt = [this, Registry](const FIntVector& At, FIntVector& OutFacing, FString& OutHalf)
	{
		const EBlockType Type = GetBlockTypeAt(At);
		const FBlockDefinition* Other = Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Other || Other->Behavior != EBlockBehavior::Stairs)
		{
			return false;
		}
		const uint16 OtherState = GetBlockStateAt(At);
		OutFacing = BlockFacing::DirectionFromName(Other->GetStatePropertyValue(OtherState, TEXT("facing")));
		OutHalf = Other->GetStatePropertyValue(OtherState, TEXT("half"));
		return true;
	};
	const auto CanTakeShape = [&](const FIntVector& Side)
	{
		FIntVector OtherFacing;
		FString OtherHalf;
		return !StairAt(Pos + Side, OtherFacing, OtherHalf) || OtherFacing != Facing || OtherHalf != Half;
	};
	const auto IsPerpendicular = [](const FIntVector& A, const FIntVector& B) { return (A.X == 0) != (B.X == 0); };

	FIntVector FrontFacing;
	FString FrontHalf;
	if (StairAt(Pos + Facing, FrontFacing, FrontHalf) && FrontHalf == Half
		&& IsPerpendicular(FrontFacing, Facing) && CanTakeShape(FrontFacing * -1))
	{
		return FrontFacing == CounterClockWise(Facing) ? TEXT("outer_left") : TEXT("outer_right");
	}
	FIntVector BackFacing;
	FString BackHalf;
	if (StairAt(Pos - Facing, BackFacing, BackHalf) && BackHalf == Half
		&& IsPerpendicular(BackFacing, Facing) && CanTakeShape(BackFacing))
	{
		return BackFacing == CounterClockWise(Facing) ? TEXT("inner_left") : TEXT("inner_right");
	}
	return TEXT("straight");
}

void AVoxelWorld::UpdateConnections(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air || !IsConnecting(BehaviorByType[(uint16)Type]))
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);
	// DoorBlock.updateShape: druga polovica je bilo koja vrata (instanceof DoorBlock) suprotne polovice; ova polovica
	// postane njeno stanje s vlastitom polovicom, pa i njena vrsta (bakrena vrata koja oksidiraju ili dobiju vosak)
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Door)
	{
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FString Half = Def ? Def->GetStatePropertyValue(State, TEXT("half")) : FString();
		const FIntVector Other = Pos + FIntVector(0, 0, Half == TEXT("lower") ? 1 : -1);
		const EBlockType OtherType = GetBlockTypeAt(Other);
		const FBlockDefinition* OtherDef = Registry && OtherType != Type && BehaviorByType[(uint16)OtherType] == EBlockBehavior::Door
			? Registry->GetBlockDefinition(OtherType) : nullptr;
		if (OtherDef && OtherDef->GetStatePropertyValue(GetBlockStateAt(Other), TEXT("half")) != Half)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, OtherType, OtherDef->WithStatePropertyValue(GetBlockStateAt(Other), TEXT("half"), Half));
			return;
		}
	}
	// DoorBlock.updateShape i DoublePlantBlock.updateShape: donja polovica bez gornje postaje zrak (ispadne
	// kao blok bez alata, kao updateOrDestroy)
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Door || BehaviorByType[(uint16)Type] == EBlockBehavior::DoublePlant)
	{
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Above = Pos + FIntVector(0, 0, 1);
		if (Def && Def->GetStatePropertyValue(State, TEXT("half")) == TEXT("lower")
			&& (GetBlockTypeAt(Above) != Type || Def->GetStatePropertyValue(GetBlockStateAt(Above), TEXT("half")) != TEXT("upper")))
		{
			DestroyBlockAt(Pos, /*bDropItems=*/true);
			return;
		}
	}
	// Vrijeza, bambus i veliki kapljicasti list mijenjaju vrstu po bloku iznad ili ispod (VoxelWorldCavePlants.cpp)
	if (UpdateCavePlantShape(Pos, Type, State))
	{
		return;
	}
	const uint16 Connected = GetConnectedState(Pos, Type, State);
	if (Connected != State && SetBlockStateAt(Pos, Connected))
	{
		// Promjena oblika javlja se susjedima (zid ispod ovisi o stupu ovog zida)
		NotifyNeighborsChanged(Pos);
	}
}
