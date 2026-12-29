#include "MultifaceBlock.h"
#include "BlockRegistry.h"
#include "VoxelChunk.h"

using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

namespace
{
	struct FFace
	{
		FIntVector Direction;
		/** Stranica lisaja i povijuse (PipeBlock.PROPERTY_BY_DIRECTION) */
		const FBooleanProperty* Side;
		/** Stranica blijedog tepiha (WallSide); nullptr za gore i dolje */
		const TBlockProperty<EWallSide>* Wall;
	};

	/** Direction.values() redom: down, up, north, south, west, east (Minecraftov sjever je nas -Y) */
	const FFace GFaces[6] = {
		{ FIntVector(0, 0, -1), &BSP::Down, nullptr },
		{ FIntVector(0, 0, 1), &BSP::Up, nullptr },
		{ FIntVector(0, -1, 0), &BSP::North, &BSP::NorthWall },
		{ FIntVector(0, 1, 0), &BSP::South, &BSP::SouthWall },
		{ FIntVector(-1, 0, 0), &BSP::West, &BSP::WestWall },
		{ FIntVector(1, 0, 0), &BSP::East, &BSP::EastWall },
	};

	/** Direction.Plane.HORIZONTAL redom: north, east, south, west (indeksi u GFaces) */
	const int32 GHorizontalFaces[4] = { 2, 5, 3, 4 };

	int32 FaceIndex(const FIntVector& Direction)
	{
		for (int32 Index = 0; Index < 6; Index++)
		{
			if (GFaces[Index].Direction == Direction)
			{
				return Index;
			}
		}
		return INDEX_NONE;
	}

	bool HasFace(const FBlockDefinition& Def, uint16 State, int32 Face)
	{
		return Def.GetOptionalValue(State, *GFaces[Face].Side).Get(false);
	}

	bool HasAnySide(const FBlockDefinition& Def, uint16 State)
	{
		for (int32 Face = 0; Face < 6; Face++)
		{
			if (HasFace(Def, State, Face))
			{
				return true;
			}
		}
		return false;
	}

	/** Util.shuffledCopy(Direction.values(), random) */
	void ShuffledFaces(FRandomStream& Random, int32 (&Out)[6])
	{
		for (int32 Index = 0; Index < 6; Index++)
		{
			Out[Index] = Index;
		}
		for (int32 Index = 5; Index > 0; Index--)
		{
			Swap(Out[Index], Out[Random.RandHelper(Index + 1)]);
		}
	}

	/** SegmentableBlock.getSegmentAmountProperty: latice flower_amount, lisce na tlu segment_amount */
	const FIntegerProperty& SegmentProperty(const FBlockDefinition& Def)
	{
		return Def.Behavior == EBlockBehavior::FlowerBed ? BSP::FlowerAmount : BSP::SegmentAmount;
	}

	/** Blok na Pos je isti blok kao Def (predmet ga dopunjuje), pa getStateForPlacement cita njegovo stanje */
	bool IsExisting(const FBlockDefinition& Def, const FBlockPlaceContext& Context, uint16& OutState)
	{
		const bool bExisting = Context.Level.GetBlockTypeAt(Context.Pos) == Def.BlockType;
		OutState = bExisting ? Context.Level.GetBlockStateAt(Context.Pos) : 0;
		return bExisting;
	}
}

// === SEGMENTABLE ===

bool SegmentableBlock::CanBeReplaced(const FBlockDefinition& Def, uint16 State, EItemType Item, bool bSecondaryUse)
{
	// SegmentableBlock.canBeReplaced: bez Shifta predmet istog bloka dodaje komad dok ih nije cetiri
	if (!bSecondaryUse && Def.PlaceableFromItem == Item && Def.GetValue(State, SegmentProperty(Def)) < 4)
	{
		return true;
	}
	return Def.bReplaceable && Def.PlaceableFromItem != Item;
}

TOptional<uint16> SegmentableBlock::GetStateForPlacement(const FBlockDefinition& Def, const FBlockPlaceContext& Context)
{
	// SegmentableBlock.getStateForPlacement: na istom bloku komad vise (najvise 4), inace jedan komad koji gleda
	// prema igracu (getHorizontalDirection().getOpposite())
	uint16 Existing = 0;
	if (IsExisting(Def, Context, Existing))
	{
		const FIntegerProperty& Amount = SegmentProperty(Def);
		const uint16 State = Def.SetValue(Existing, Amount, FMath::Min(4, Def.GetValue(Existing, Amount) + 1));
		return State != Existing ? TOptional<uint16>(State) : TOptional<uint16>();
	}
	return Def.SetValue(0, BSP::Facing, Context.HorizontalDirection * -1);
}

bool FFlowerBedBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	return SegmentableBlock::CanBeReplaced(GetDefinition(), State, Context.Item, Context.bSecondaryUse);
}

TOptional<uint16> FFlowerBedBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	return SegmentableBlock::GetStateForPlacement(GetDefinition(), Context);
}

bool FLeafLitterBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// LeafLitterBlock.canSurvive: cvrsta gornja stranica bloka ispod
	return Level.IsFaceSturdy(Pos + FIntVector(0, 0, -1), FIntVector(0, 0, 1));
}

bool FLeafLitterBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	return SegmentableBlock::CanBeReplaced(GetDefinition(), State, Context.Item, Context.bSecondaryUse);
}

TOptional<uint16> FLeafLitterBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	return SegmentableBlock::GetStateForPlacement(GetDefinition(), Context);
}

// === MULTIFACE ===

bool FMultifaceBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// MultifaceBlock.updateShape skida stranicu bez oslonca i bez stranica postaje zrak
	return HasAnySide(GetDefinition(), UpdateShape(Level, Pos, State).State);
}

bool FMultifaceBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	// MultifaceBlock.canBeReplaced: drugi predmet uvijek, isti dok ima slobodnu stranicu (hasAnyVacantFace)
	if (GetDefinition().PlaceableFromItem != Context.Item)
	{
		return true;
	}
	for (int32 Face = 0; Face < 6; Face++)
	{
		if (!HasFace(GetDefinition(), State, Face))
		{
			return true;
		}
	}
	return false;
}

TOptional<uint16> FMultifaceBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// MultifaceBlock.getStateForPlacement: prvi smjer s popisa (najblizi pogledu, kliknuta stranica prva) kojem
	// stranica jos nije zauzeta i ima oslonac
	const FBlockDefinition& Def = GetDefinition();
	uint16 Existing = 0;
	const bool bExisting = IsExisting(Def, Context, Existing);
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		const int32 Face = FaceIndex(Direction);
		if (Face != INDEX_NONE && !(bExisting && HasFace(Def, Existing, Face)) && CanAttachTo(Context.Level, Context.Pos, Direction))
		{
			return Def.SetValue(Existing, *GFaces[Face].Side, true);
		}
	}
	return {};
}

FBlockCellState FMultifaceBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// MultifaceBlock.updateShape: stranica kojoj susjed vise nije pun otpada (removeFace); blok bez ijedne stranice
	// uklanja CanSurvive
	const FBlockDefinition& Def = GetDefinition();
	uint16 Result = State;
	for (int32 Face = 0; Face < 6; Face++)
	{
		if (HasFace(Def, Result, Face) && !CanAttachTo(Level, Pos, GFaces[Face].Direction))
		{
			Result = Def.SetValue(Result, *GFaces[Face].Side, false);
		}
	}
	return { Def.BlockType, Result };
}

bool FMultifaceBlock::CanAttachTo(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction)
{
	// MultifaceBlock.canAttachTo: isFaceFull(getBlockSupportShape) ili isFaceFull(getCollisionShape) stranice susjeda
	// okrenute prema Pos; lisce nije oslonac, ali ima punu koliziju, pa povijusa visi i s lisca
	const FIntVector Neighbor = Pos + Direction;
	return Level.IsFaceSturdy(Neighbor, Direction * -1) || Level.IsCollisionFaceFull(Neighbor, Direction * -1);
}

bool FMultifaceBlock::GetSpreadTarget(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State, int32 StartFace, int32 SpreadFace,
	FIntVector& OutPos, int32& OutFace) const
{
	// MultifaceSpreader.getSpreadFromFaceTowardDirection: smjer sirenja nije na osi pocetne stranice; izvor ima
	// pocetnu stranicu, a stranicu u smjeru sirenja nema (isOtherBlockValidAsSource je false)
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Start = GFaces[StartFace].Direction;
	const FIntVector Spread = GFaces[SpreadFace].Direction;
	if ((Start.X != 0 && Spread.X != 0) || (Start.Y != 0 && Spread.Y != 0) || (Start.Z != 0 && Spread.Z != 0))
	{
		return false;
	}
	if (!HasFace(Def, State, StartFace) || HasFace(Def, State, SpreadFace))
	{
		return false;
	}
	// SpreadType redom: SAME_POSITION (ista celija, stranica u smjeru sirenja), SAME_PLANE (susjedna celija, ista
	// stranica), WRAP_AROUND (preko ruba: celija dijagonalno, stranica natrag prema izvoru)
	const FIntVector Targets[3] = { Pos, Pos + Spread, Pos + Spread + Start };
	const int32 Faces[3] = { SpreadFace, StartFace, FaceIndex(Spread * -1) };
	for (int32 Index = 0; Index < 3; Index++)
	{
		// DefaultSpreaderConfig.canSpreadInto: celija je zrak ili isti blok (voda nije blok u igri), stranica je
		// slobodna i ima oslonac (MultifaceBlock.isValidStateForPlacement)
		const EBlockType TargetType = Level.GetBlockTypeAt(Targets[Index]);
		if (!VoxelGrid::IsValidZ(Targets[Index].Z) || (TargetType != EBlockType::Air && TargetType != Def.BlockType))
		{
			continue;
		}
		if (TargetType == Def.BlockType && HasFace(Def, Level.GetBlockStateAt(Targets[Index]), Faces[Index]))
		{
			continue;
		}
		if (CanAttachTo(Level, Targets[Index], GFaces[Faces[Index]].Direction))
		{
			OutPos = Targets[Index];
			OutFace = Faces[Index];
			return true;
		}
	}
	return false;
}

bool FMultifaceBlock::SpreadRandomly(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// spreadFromRandomFaceTowardRandomDirection: stranice izvora izmijesane, za svaku koju ima smjerovi izmijesani,
	// prvi smjer u koji se moze siriti dobije stranicu (spreadToFace -> placeBlock, setBlock bez obavijesti susjeda)
	const FBlockDefinition& Def = GetDefinition();
	int32 Faces[6];
	ShuffledFaces(Random, Faces);
	for (const int32 Face : Faces)
	{
		if (!HasFace(Def, State, Face))
		{
			continue;
		}
		int32 Spreads[6];
		ShuffledFaces(Random, Spreads);
		for (const int32 Spread : Spreads)
		{
			FIntVector Target;
			int32 TargetFace = INDEX_NONE;
			if (!GetSpreadTarget(Level, Pos, State, Face, Spread, Target, TargetFace))
			{
				continue;
			}
			if (Level.GetBlockTypeAt(Target) == Def.BlockType)
			{
				Level.SetBlockStateAt(Target, Def.SetValue(Level.GetBlockStateAt(Target), *GFaces[TargetFace].Side, true));
			}
			else
			{
				Level.SetBlockType(Target.X, Target.Y, Target.Z, Def.BlockType, Def.SetValue(0, *GFaces[TargetFace].Side, true));
			}
			return true;
		}
	}
	return false;
}

// === VINE ===

bool FVineBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// VineBlock.canSurvive: nakon getUpdatedState ostaje ijedna stranica
	return HasAnySide(GetDefinition(), GetUpdatedState(Level, Pos, State));
}

bool FVineBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	// VineBlock.canBeReplaced: kliknuta celija je povijusa s manje od pet stranica (bilo koji predmet)
	int32 Faces = 0;
	for (const FBooleanProperty* Side : { &BSP::Up, &BSP::North, &BSP::East, &BSP::South, &BSP::West })
	{
		Faces += GetDefinition().GetOptionalValue(State, *Side).Get(false) ? 1 : 0;
	}
	return Faces < 5;
}

TOptional<uint16> FVineBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// VineBlock.getStateForPlacement: kao MultifaceBlock, bez donje stranice i s canSupportAtFace; povijusa kojoj se
	// nista ne doda ostaje ista, pa setBlock ne uspije
	const FBlockDefinition& Def = GetDefinition();
	uint16 Existing = 0;
	const bool bExisting = IsExisting(Def, Context, Existing);
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		const int32 Face = FaceIndex(Direction);
		if (Face != INDEX_NONE && !(bExisting && HasFace(Def, Existing, Face)) && CanSupportAtFace(Context.Level, Context.Pos, Direction))
		{
			return Def.SetValue(Existing, *GFaces[Face].Side, true);
		}
	}
	return {};
}

FBlockCellState FVineBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return { GetDefinition().BlockType, GetUpdatedState(Level, Pos, State) };
}

bool FVineBlock::CanSupportAtFace(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction)
{
	// VineBlock.canSupportAtFace: nikad dolje; susjed s punom stranicom, a vodoravna stranica i ispod povijuse
	// koja tu stranicu ima
	if (Direction.Z < 0)
	{
		return false;
	}
	if (FMultifaceBlock::CanAttachTo(Level, Pos, Direction))
	{
		return true;
	}
	if (Direction.Z != 0)
	{
		return false;
	}
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const EBlockType AboveType = Level.GetBlockTypeAt(Above);
	const FBlockDefinition* AboveDef = AboveType != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(AboveType) : nullptr;
	return AboveDef && AboveDef->Behavior == EBlockBehavior::Vine && HasFace(*AboveDef, Level.GetBlockStateAt(Above), FaceIndex(Direction));
}

uint16 FVineBlock::GetUpdatedState(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// VineBlock.getUpdatedState: gornja stranica po bloku iznad, vodoravna po canSupportAtFace ili po povijusi iznad
	// koja ima istu stranicu
	const FBlockDefinition& Def = GetDefinition();
	uint16 Result = State;
	if (HasFace(Def, Result, 1))
	{
		Result = Def.SetValue(Result, BSP::Up, FMultifaceBlock::CanAttachTo(Level, Pos, FIntVector(0, 0, 1)));
	}
	for (const int32 Face : GHorizontalFaces)
	{
		if (HasFace(Def, Result, Face))
		{
			Result = Def.SetValue(Result, *GFaces[Face].Side, CanSupportAtFace(Level, Pos, GFaces[Face].Direction));
		}
	}
	return Result;
}

void FVineBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// VineBlock.randomTick (provjereno u bytecodeu); pravilo igre doVinesSpread je ukljuceno
	if (Random.RandHelper(4) != 0)
	{
		return;
	}
	const FBlockDefinition& Def = GetDefinition();
	const EBlockType Vine = Def.BlockType;
	const FIntVector Up(0, 0, 1);
	const FIntVector Above = Pos + Up;
	const int32 Face = Random.RandHelper(6);   // Direction.getRandom
	const FIntVector Direction = GFaces[Face].Direction;
	const auto IsAir = [&Level](const FIntVector& At) { return VoxelGrid::IsValidZ(At.Z) && Level.GetBlockTypeAt(At) == EBlockType::Air; };
	const auto WithFace = [&Def](uint16 InState, const FIntVector& Dir, bool bValue)
	{
		return Def.SetValue(InState, *GFaces[FaceIndex(Dir)].Side, bValue);
	};
	const auto HasHorizontal = [&Def](uint16 InState)
	{
		for (const int32 H : GHorizontalFaces)
		{
			if (HasFace(Def, InState, H))
			{
				return true;
			}
		}
		return false;
	};
	// VineBlock.canSpread: u kvadru 9 x 3 x 9 oko povijuse manje od pet povijusa (ukljucujuci nju)
	const auto CanSpread = [&Level, &Pos, Vine]()
	{
		int32 Remaining = 5;
		for (int32 DX = -4; DX <= 4; DX++)
		{
			for (int32 DZ = -1; DZ <= 1; DZ++)
			{
				for (int32 DY = -4; DY <= 4; DY++)
				{
					if (Level.GetBlockTypeAt(Pos + FIntVector(DX, DY, DZ)) == Vine && --Remaining <= 0)
					{
						return false;
					}
				}
			}
		}
		return true;
	};
	const auto Attach = [&Level](const FIntVector& At, const FIntVector& Dir) { return FMultifaceBlock::CanAttachTo(Level, At, Dir); };

	if (Direction.Z == 0 && !HasFace(Def, State, Face))
	{
		if (!CanSpread())
		{
			return;
		}
		const FIntVector Target = Pos + Direction;
		if (IsAir(Target))
		{
			// U praznu celiju sa strane: uz stranicu koju povijusa ima i koja ondje ima oslonac, preko ugla na
			// dijagonalnu celiju, ili rijetko (5 %) visi s bloka iznad te celije
			const FIntVector CW = ClockWise(Direction);
			const FIntVector CCW = CounterClockWise(Direction);
			const bool bCW = HasFace(Def, State, FaceIndex(CW));
			const bool bCCW = HasFace(Def, State, FaceIndex(CCW));
			const FIntVector CWPos = Target + CW;
			const FIntVector CCWPos = Target + CCW;
			if (bCW && Attach(Target, CW))
			{
				Level.SetBlockType(Target.X, Target.Y, Target.Z, Vine, WithFace(0, CW, true));
			}
			else if (bCCW && Attach(Target, CCW))
			{
				Level.SetBlockType(Target.X, Target.Y, Target.Z, Vine, WithFace(0, CCW, true));
			}
			else if (bCW && IsAir(CWPos) && Attach(CWPos, Direction * -1))
			{
				Level.SetBlockType(CWPos.X, CWPos.Y, CWPos.Z, Vine, WithFace(0, Direction * -1, true));
			}
			else if (bCCW && IsAir(CCWPos) && Attach(CCWPos, Direction * -1))
			{
				Level.SetBlockType(CCWPos.X, CCWPos.Y, CCWPos.Z, Vine, WithFace(0, Direction * -1, true));
			}
			else if (Random.FRand() < 0.05f && Attach(Target, Up))
			{
				Level.SetBlockType(Target.X, Target.Y, Target.Z, Vine, WithFace(0, Up, true));
			}
		}
		else if (Attach(Pos, Direction))
		{
			// Puna stranica susjeda: povijusa dobije tu stranicu
			Level.SetBlockStateAt(Pos, WithFace(State, Direction, true));
		}
		return;
	}

	if (Direction.Z > 0 && Pos.Z < VoxelGrid::WorldMaxZ)
	{
		if (CanSupportAtFace(Level, Pos, Up))
		{
			Level.SetBlockStateAt(Pos, WithFace(State, Up, true));
			return;
		}
		if (IsAir(Above))
		{
			// Gore u prazno: svaka vodoravna stranica ostaje u pola slucajeva, ako i iznad ima oslonac
			if (!CanSpread())
			{
				return;
			}
			uint16 NewState = State;
			for (const int32 H : GHorizontalFaces)
			{
				if (Random.RandHelper(2) != 0 || !Attach(Above, GFaces[H].Direction))
				{
					NewState = Def.SetValue(NewState, *GFaces[H].Side, false);
				}
			}
			if (HasHorizontal(NewState))
			{
				Level.SetBlockType(Above.X, Above.Y, Above.Z, Vine, NewState);
			}
			return;
		}
	}

	if (Pos.Z > VoxelGrid::WorldMinZ)
	{
		// Dolje: u zrak ili na povijusu ispod prenese nasumicne vodoravne stranice (copyRandomFaces)
		const FIntVector Below = Pos - Up;
		const EBlockType BelowType = Level.GetBlockTypeAt(Below);
		if (BelowType == EBlockType::Air || BelowType == Vine)
		{
			const uint16 Base = BelowType == EBlockType::Air ? 0 : Level.GetBlockStateAt(Below);
			uint16 NewState = Base;
			for (const int32 H : GHorizontalFaces)
			{
				if (Random.RandHelper(2) != 0 && HasFace(Def, State, H))
				{
					NewState = Def.SetValue(NewState, *GFaces[H].Side, true);
				}
			}
			if (NewState != Base && HasHorizontal(NewState))
			{
				if (BelowType == EBlockType::Air)
				{
					Level.SetBlockType(Below.X, Below.Y, Below.Z, Vine, NewState);
				}
				else
				{
					Level.SetBlockStateAt(Below, NewState);
				}
			}
		}
	}
}

// === MOSSY CARPET ===

bool FMossyCarpetBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// MossyCarpetBlock: tepih s dnom stoji na bloku koji nije zrak, bez dna na tepihu s dnom (canSurvive), a bez
	// ijedne stranice nestaje (updateShape)
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	const EBlockType BelowType = Level.GetBlockTypeAt(Below);
	const bool bOnGround = Def.GetValue(State, BSP::Bottom) ? BelowType != EBlockType::Air
		: BelowType == Def.BlockType && Def.GetValue(Level.GetBlockStateAt(Below), BSP::Bottom);
	return bOnGround && HasAnyFace(GetUpdatedState(Level, Pos, State, /*bCreateSides=*/false));
}

TOptional<uint16> FMossyCarpetBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// MossyCarpetBlock.getStateForPlacement: tepih s dnom i niskim stranicama uz pune stranice susjeda
	return GetUpdatedState(Context.Level, Context.Pos, 0, /*bCreateSides=*/true);
}

void FMossyCarpetBlock::SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// MossyCarpetBlock.setPlacedBy: na blok iznad stavi tepih bez dna, svaku stranicu u pola slucajeva
	const TOptional<uint16> Topper = GetTopper(Level, Pos, []() { return FMath::RandBool(); });
	if (Topper.IsSet())
	{
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, GetDefinition().BlockType, Topper.GetValue());
	}
}

FBlockCellState FMossyCarpetBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return { GetDefinition().BlockType, GetUpdatedState(Level, Pos, State, /*bCreateSides=*/false) };
}

uint16 FMossyCarpetBlock::GetUpdatedState(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State, bool bCreateSides) const
{
	// MossyCarpetBlock.getUpdatedState (provjereno u bytecodeu): stranica uz punu stranicu susjeda postane niska (pri
	// postavljanju ili na tepihu s dnom), inace ostaje kakva je; niska je visoka kad je iznad tepih bez dna s tom
	// stranicom, a tepih bez dna gubi stranicu koju tepih ispod nema
	const FBlockDefinition& Def = GetDefinition();
	const bool bBase = Def.GetValue(State, BSP::Bottom);
	bCreateSides |= bBase;
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const FIntVector Below = Pos - FIntVector(0, 0, 1);
	uint16 Result = State;
	for (const int32 Face : GHorizontalFaces)
	{
		const TBlockProperty<EWallSide>& Wall = *GFaces[Face].Wall;
		EWallSide Side = FMultifaceBlock::CanAttachTo(Level, Pos, GFaces[Face].Direction)
			? (bCreateSides ? EWallSide::Low : Def.GetValue(State, Wall)) : EWallSide::None;
		if (Side == EWallSide::Low)
		{
			if (Level.GetBlockTypeAt(Above) == Def.BlockType)
			{
				const uint16 AboveState = Level.GetBlockStateAt(Above);
				if (Def.GetValue(AboveState, Wall) != EWallSide::None && !Def.GetValue(AboveState, BSP::Bottom))
				{
					Side = EWallSide::Tall;
				}
			}
			if (!bBase && Level.GetBlockTypeAt(Below) == Def.BlockType && Def.GetValue(Level.GetBlockStateAt(Below), Wall) == EWallSide::None)
			{
				Side = EWallSide::None;
			}
		}
		Result = Def.SetValue(Result, Wall, Side);
	}
	return Result;
}

TOptional<uint16> FMossyCarpetBlock::GetTopper(const IVoxelLevelReader& Level, const FIntVector& Pos, TFunctionRef<bool()> KeepSide) const
{
	// MossyCarpetBlock.createTopperWithSideChance: iznad je zamjenjiv blok (zrak, trava) ili tepih bez dna; novi
	// tepih nema dna, stranice dobiva kao pri postavljanju, a svaka ostaje uz KeepSide (pri postavljanju 50 %)
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const EBlockType AboveType = Level.GetBlockTypeAt(Above);
	const bool bCarpet = AboveType == Def.BlockType;
	const uint16 AboveState = Level.GetBlockStateAt(Above);
	if (bCarpet && Def.GetValue(AboveState, BSP::Bottom))
	{
		return {};
	}
	if (!bCarpet && AboveType != EBlockType::Air)
	{
		const FBlockDefinition* AboveDef = Level.GetRegistry()->GetBlockDefinition(AboveType);
		if (!AboveDef || !AboveDef->bReplaceable)
		{
			return {};
		}
	}
	uint16 State = Def.SetValue(0, BSP::Bottom, false);
	State = GetUpdatedState(Level, Above, State, /*bCreateSides=*/true);
	for (const int32 Face : GHorizontalFaces)
	{
		if (Def.GetValue(State, *GFaces[Face].Wall) != EWallSide::None && !KeepSide())
		{
			State = Def.SetValue(State, *GFaces[Face].Wall, EWallSide::None);
		}
	}
	return HasAnyFace(State) && !(bCarpet && State == AboveState) ? TOptional<uint16>(State) : TOptional<uint16>();
}

bool FMossyCarpetBlock::HasAnyFace(uint16 State) const
{
	const FBlockDefinition& Def = GetDefinition();
	if (Def.GetValue(State, BSP::Bottom))
	{
		return true;
	}
	for (const int32 Face : GHorizontalFaces)
	{
		if (Def.GetValue(State, *GFaces[Face].Wall) != EWallSide::None)
		{
			return true;
		}
	}
	return false;
}
