// Spajanje sa susjedima (Docs/PLAN_AllBlocks.md, korak 4b): ograda, zid, staklena ploca i
// resetke mijenjaju stanje kad se promijeni susjed, kao Minecraftov updateShape. Pravila su
// prepisana iz bytecodea FenceBlock.connectsTo, IronBarsBlock.attachsTo i WallBlock
// (connectsTo, updateShape, makeWallState, shouldRaisePost, isCovered). voxel.connecttest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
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

	/** Za voxel.connecttest */
	FString StateText(const FBlockDefinition* Def, uint16 State)
	{
		if (!Def)
		{
			return TEXT("?");
		}
		TArray<FString> Parts;
		for (const TCHAR* Name : { TEXT("north"), TEXT("east"), TEXT("south"), TEXT("west"), TEXT("up") })
		{
			const FString Value = Def->GetStatePropertyValue(State, Name);
			if (!Value.IsEmpty())
			{
				Parts.Add(FString::Printf(TEXT("%c=%s"), Name[0], *Value));
			}
		}
		return FString::Join(Parts, TEXT(","));
	}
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

/**
 * voxel.connecttest - provjeri spajanje ograda, zidova i ploca ([CONNECT] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelConnectTestCmd(
	TEXT("voxel.connecttest"),
	TEXT("Provjeri spajanje ograda, zidova, staklenih ploca i resetki sa susjedima."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunConnectTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunConnectTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[CONNECT] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[CONNECT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto At = [this, Registry](const FIntVector& Pos)
	{
		return StateText(Registry->GetBlockDefinition(GetBlockTypeAt(Pos)), GetBlockStateAt(Pos));
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector North(0, -1, 0), East(1, 0, 0), South(0, 1, 0), West(-1, 0, 0), Up(0, 0, 1);
	TArray<FIntVector> Built;
	// Kao postavljanje igraca (getStateForPlacement): blok odmah dobiva stanje po susjedima
	const auto Place = [this, &Built](const FIntVector& Pos, EBlockType Type)
	{
		PlaceBlockAt(Pos, Type);
		UpdateConnections(Pos);
		Built.AddUnique(Pos);
	};
	const auto Clear = [this, &Built]()
	{
		for (const FIntVector& Pos : Built)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};

	// 1. Ograda: drvene ograde se spajaju medusobno i s kamenom, ne s liscem ni sa zidom
	{
		const FIntVector A = Base;
		Place(A, EBlockType::OakFence);
		const FString Alone = At(A);
		Place(A + East, EBlockType::SpruceFence);
		Place(A + North, EBlockType::Stone);
		Place(A + West, EBlockType::OakLeaves);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Around = At(A);
		const FString Other = At(A + East);
		Clear();
		Check(Alone == TEXT("n=false,e=false,s=false,w=false") && Around == TEXT("n=true,e=true,s=false,w=false")
			&& Other == TEXT("n=false,e=false,s=false,w=true"),
			FString::Printf(TEXT("ograda: sama %s; uz smrekovu ogradu (e), kamen (n), lisce (w), zid (s) %s; smrekova %s"),
				*Alone, *Around, *Other));
	}

	// 2. Staklena ploca i resetke: spajaju se s pločama, resetkama, zidom i punom kockom (staklo)
	{
		const FIntVector A = Base + FIntVector(4, 0, 0);
		Place(A, EBlockType::GlassPane);
		Place(A + North, EBlockType::Glass);
		Place(A + East, EBlockType::IronBars);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Pane = At(A);
		const FString Bars = At(A + East);
		Place(A + West, EBlockType::RedStainedGlassPane);
		const FString Red = At(A + West);
		Clear();
		Check(Pane == TEXT("n=true,e=true,s=true,w=false") && Bars == TEXT("n=false,e=false,s=false,w=true")
			&& Red == TEXT("n=false,e=true,s=false,w=false"),
			FString::Printf(TEXT("ploca: uz staklo (n), resetke (e), zid (s) %s; resetke %s; crvena ploca zapadno %s"), *Pane, *Bars, *Red));
	}

	// 3. Zid: sam ima stup; ravan niz bez stupa; kut sa stupom; kamen iznad -> visoke strane;
	//    baklja na ravnom zidu digne stup (wall_post_override)
	{
		const FIntVector A = Base + FIntVector(8, 0, 0);
		Place(A, EBlockType::CobblestoneWall);
		const FString Alone = At(A);
		Place(A + North, EBlockType::CobblestoneWall);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Straight = At(A);
		Place(A + Up, EBlockType::Stone);
		const FString Covered = At(A);
		SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		UpdateConnections(A);
		Place(A + Up, EBlockType::Torch);
		const FString WithTorch = At(A);
		SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		UpdateConnections(A);
		Place(A + East, EBlockType::CobblestoneWall);
		const FString Corner = At(A);
		Clear();
		Check(Alone == TEXT("n=none,e=none,s=none,w=none,u=true") && Straight == TEXT("n=low,e=none,s=low,w=none,u=false")
			&& Covered == TEXT("n=tall,e=none,s=tall,w=none,u=false") && WithTorch == TEXT("n=low,e=none,s=low,w=none,u=true")
			&& Corner == TEXT("n=low,e=low,s=low,w=none,u=true"),
			FString::Printf(TEXT("zid: sam %s; ravan %s; kamen iznad %s; baklja iznad %s; s istocnim krakom %s"),
				*Alone, *Straight, *Covered, *WithTorch, *Corner));
	}

	// 4. Zid na zidu sa stupom: donji zid dobiva stup od gornjeg (above.up)
	{
		const FIntVector A = Base + FIntVector(12, 0, 0);
		Place(A, EBlockType::StoneBrickWall);
		Place(A + North, EBlockType::StoneBrickWall);
		Place(A + South, EBlockType::StoneBrickWall);
		const FString Before = At(A);
		Place(A + Up, EBlockType::StoneBrickWall);
		const FString After = At(A);
		const FString Top = At(A + Up);
		Clear();
		Check(Before == TEXT("n=low,e=none,s=low,w=none,u=false") && After == TEXT("n=low,e=none,s=low,w=none,u=true")
			&& Top == TEXT("n=none,e=none,s=none,w=none,u=true"),
			FString::Printf(TEXT("zid na zidu: donji prije %s, s gornjim zidom %s (stup), gornji %s"), *Before, *After, *Top));
	}

	// 5. Uklonjeni susjed: ograda se odspoji
	{
		const FIntVector A = Base + FIntVector(16, 0, 0);
		Place(A, EBlockType::BirchFence);
		Place(A + East, EBlockType::BirchFence);
		const FString Joined = At(A);
		SetBlockType(A.X + 1, A.Y, A.Z, EBlockType::Air);
		const FString Apart = At(A);
		Clear();
		Check(Joined == TEXT("n=false,e=true,s=false,w=false") && Apart == TEXT("n=false,e=false,s=false,w=false"),
			FString::Printf(TEXT("odspajanje: uz ogradu %s, nakon uklanjanja %s"), *Joined, *Apart));
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[CONNECT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}

/**
 * voxel.stairtest - provjeri stepenice ([STAIRS] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelStairTestCmd(
	TEXT("voxel.stairtest"),
	TEXT("Provjeri stepenice: postavljanje, oblik po susjedima, koliziju i visinu koraka."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunStairTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunStairTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* StairDef = Registry ? Registry->GetBlockDefinition(EBlockType::OakStairs) : nullptr;
	if (!Player || !StairDef)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[STAIRS] test: nema igraca ili hrastovih stepenica"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[STAIRS] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString();
	};
	const auto StairState = [StairDef](const TCHAR* Facing, const TCHAR* Half)
	{
		return StairDef->WithStatePropertyValue(StairDef->WithStatePropertyValue(0, TEXT("facing"), Facing), TEXT("half"), Half);
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1);
	const FIntVector East(1, 0, 0);
	TArray<FIntVector> Built;
	const auto Place = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State)
	{
		PlaceBlockAt(Pos, Type, State);
		Built.AddUnique(Pos);
	};

	// 1. Postavljanje: facing je smjer pogleda, half po kliknutoj stranici
	{
		const FIntVector Floor = Base;
		Place(Floor, EBlockType::Stone, 0);
		const FIntVector Pos = Floor + Up;
		PlaceItemAt(Pos, EItemType::OakStairs, Up, FVector(0.9, 0.1, -0.3));
		const FString Facing = Property(Pos, TEXT("facing"));
		const FString BottomHalf = Property(Pos, TEXT("half"));
		DestroyBlockAt(Pos, false);
		Place(Pos + Up, EBlockType::Stone, 0);
		PlaceItemAt(Pos, EItemType::OakStairs, FIntVector(0, 0, -1), FVector(0.1, -0.9, 0.3));
		const FString TopFacing = Property(Pos, TEXT("facing"));
		const FString TopHalf = Property(Pos, TEXT("half"));
		DestroyBlockAt(Pos, false);
		Check(Facing == TEXT("east") && BottomHalf == TEXT("bottom") && TopFacing == TEXT("north") && TopHalf == TEXT("top"),
			FString::Printf(TEXT("postavljanje: pogled na istok, klik na pod -> %s %s (east bottom); pogled na sjever, klik na strop -> %s %s (north top)"),
				*Facing, *BottomHalf, *TopFacing, *TopHalf));
	}

	// 2. Oblik: okomita stepenica ispred daje vanjski kut, iza unutarnji; druga polovica se ne spaja
	{
		const FIntVector A = Base + FIntVector(3, 0, 1);
		Place(A, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		const FString Alone = Property(A, TEXT("shape"));
		Place(A + East, EBlockType::OakStairs, StairState(TEXT("north"), TEXT("bottom")));
		const FString Outer = Property(A, TEXT("shape"));

		const FIntVector C = Base + FIntVector(3, 4, 1);
		Place(C, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		Place(C - East, EBlockType::OakStairs, StairState(TEXT("south"), TEXT("bottom")));
		const FString Inner = Property(C, TEXT("shape"));

		const FIntVector E = Base + FIntVector(3, 8, 1);
		Place(E, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		Place(E + East, EBlockType::OakStairs, StairState(TEXT("north"), TEXT("top")));
		const FString OtherHalf = Property(E, TEXT("shape"));
		Check(Alone == TEXT("straight") && Outer == TEXT("outer_left") && Inner == TEXT("inner_right") && OtherHalf == TEXT("straight"),
			FString::Printf(TEXT("oblik: sama %s (straight), ispred okrenuta na sjever %s (outer_left), iza okrenuta na jug %s (inner_right), druga polovica %s (straight)"),
				*Alone, *Outer, *Inner, *OtherHalf));
	}

	// 3. Kolizija od kutija elemenata; uvlock model zakrenut za stanje okrece i kutije
	{
		const auto BoxesOf = [this, &StairState, StairDef](const TCHAR* Facing)
		{
			UStaticMesh* Mesh = GetModelMesh(EBlockType::OakStairs, StairDef->GetStateModel(StairState(Facing, TEXT("bottom"))));
			return Mesh && Mesh->GetBodySetup() ? Mesh->GetBodySetup()->AggGeom.BoxElems : TArray<FKBoxElem>();
		};
		const auto TopCenter = [](const TArray<FKBoxElem>& Boxes)
		{
			FVector Best(0, 0, -1e9);
			for (const FKBoxElem& Box : Boxes)
			{
				Best = Box.Center.Z > Best.Z ? Box.Center : Best;
			}
			return Best;
		};
		const TArray<FKBoxElem> EastBoxes = BoxesOf(TEXT("east"));
		const TArray<FKBoxElem> NorthBoxes = BoxesOf(TEXT("north"));
		const FVector EastTop = TopCenter(EastBoxes);
		const FVector NorthTop = TopCenter(NorthBoxes);
		Check(EastBoxes.Num() == 2 && NorthBoxes.Num() == 2 && EastTop.X > 1.f && FMath::Abs(EastTop.Y) < 1.f && NorthTop.Y < -1.f,
			FString::Printf(TEXT("kolizija: kutija %d i %d (2 i 2), gornji dio istocne %s (X>0), sjeverne %s (Y<0)"),
				EastBoxes.Num(), NorthBoxes.Num(), *EastTop.ToCompactString(), *NorthTop.ToCompactString()));
	}

	// 4. Visina koraka igraca: Minecraftov step_height 0.6 bloka
	{
		const float Step = Player->GetCharacterMovement()->MaxStepHeight;
		Check(FMath::IsNearlyEqual(Step, BlockSize * 0.6f, 0.01f), FString::Printf(TEXT("visina koraka %.0f (%.0f)"), Step, BlockSize * 0.6f));
	}

	for (const FIntVector& Pos : Built)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[STAIRS] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
