// Plosnate i visece biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6e): latice i divlje cvijece (FlowerBedBlock),
// lisce na tlu (LeafLitterBlock), blijedi mahovinasti tepih (MossyCarpetBlock), svjetlucavi lisaj (MultifaceBlock,
// MultifaceSpreader), povijusa (VineBlock), viseci korijen (HangingRootsBlock), blijeda viseca mahovina
// (HangingMossBlock) i cvijet spora (SporeBlossomBlock). Prepisano iz bytecodea 1.21.11. Oslonac je u
// CanBlockSurvive, stranice po susjedima u GetConnectedState, a ovdje su pomocna pravila, sirenje,
// animateTick. Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test je u Tests/FlatPlantTest.cpp.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;

namespace
{
	struct FFace
	{
		FIntVector Direction;
		const TCHAR* Name;
	};

	/** Direction.values() redom: down, up, north, south, west, east (Minecraftov sjever je nas -Y) */
	const FFace GFaces[6] = {
		{ FIntVector(0, 0, -1), TEXT("down") },
		{ FIntVector(0, 0, 1), TEXT("up") },
		{ FIntVector(0, -1, 0), TEXT("north") },
		{ FIntVector(0, 1, 0), TEXT("south") },
		{ FIntVector(-1, 0, 0), TEXT("west") },
		{ FIntVector(1, 0, 0), TEXT("east") },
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
		return Def.GetStatePropertyValue(State, GFaces[Face].Name) == TEXT("true");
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
	const TCHAR* SegmentProperty(const FBlockDefinition& Def)
	{
		return Def.Behavior == EBlockBehavior::FlowerBed ? TEXT("flower_amount") : TEXT("segment_amount");
	}

	/** ParticleLimit.SPORE_BLOSSOM: najvise toliko cestica spora u zraku */
	constexpr int32 GSporeAirLimit = 1000;
}

bool AVoxelWorld::IsCollisionFaceFull(const FIntVector& Pos, const FIntVector& Face) const
{
	// Block.isFaceFull(getCollisionShape, Face): kolizija stanja pokriva cijelu stranicu celije. Blok s
	// Minecraftovom kolizijom po stanju gleda svoje kutije, ostali obris stanja; blok bez kolizije nema stranicu
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->bHasCollision)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	const auto Covers = [&Face](const FBox& Box, double Half)
	{
		for (int32 Axis = 0; Axis < 3; Axis++)
		{
			const bool bReachesMin = Box.Min[Axis] <= -Half + 0.001;
			const bool bReachesMax = Box.Max[Axis] >= Half - 0.001;
			if (Face[Axis] > 0 ? !bReachesMax : Face[Axis] < 0 ? !bReachesMin : !(bReachesMin && bReachesMax))
			{
				return false;
			}
		}
		return true;
	};
	if (Def->StateCollision.IsValidIndex(State) && Def->StateCollision[State].Num() > 0)
	{
		const FQuat Rotation = Def->GetStateTransform(State, 1.f).GetRotation();
		for (const FBox& Box : Def->StateCollision[State])
		{
			if (Covers(Box.TransformBy(FTransform(Rotation)), 0.5))
			{
				return true;
			}
		}
		return false;
	}
	if (Def->StateCollision.IsValidIndex(State))
	{
		return false;
	}
	return Def->bFullCube || Covers(const_cast<AVoxelWorld*>(this)->GetBlockOutlineBox(Type, State), BlockSize * 0.5);
}

bool AVoxelWorld::CanMultifaceAttach(const FIntVector& Pos, const FIntVector& Direction) const
{
	// MultifaceBlock.canAttachTo: isFaceFull(getBlockSupportShape) ili isFaceFull(getCollisionShape) stranice susjeda
	// okrenute prema Pos; lisce nije oslonac, ali ima punu koliziju, pa povijusa visi i s lisca
	const FIntVector Neighbor = Pos + Direction;
	return IsFaceSturdy(Neighbor, Direction * -1) || IsCollisionFaceFull(Neighbor, Direction * -1);
}

bool AVoxelWorld::CanVineSupportAtFace(const FIntVector& Pos, const FIntVector& Direction) const
{
	// VineBlock.canSupportAtFace: nikad dolje; susjed s punom stranicom, a vodoravna stranica i ispod povijuse
	// koja tu stranicu ima
	if (Direction.Z < 0)
	{
		return false;
	}
	if (CanMultifaceAttach(Pos, Direction))
	{
		return true;
	}
	if (Direction.Z != 0)
	{
		return false;
	}
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const EBlockType AboveType = GetBlockTypeAt(Above);
	if (BehaviorByType[(uint16)AboveType] != EBlockBehavior::Vine)
	{
		return false;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* AboveDef = Registry ? Registry->GetBlockDefinition(AboveType) : nullptr;
	return AboveDef && HasFace(*AboveDef, GetBlockStateAt(Above), FaceIndex(Direction));
}

uint16 AVoxelWorld::GetFacesUpdatedState(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State, bool bCreateSides) const
{
	const FIntVector Up(0, 0, 1);
	uint16 Result = State;
	switch (Def.Behavior)
	{
	case EBlockBehavior::Multiface:
		// MultifaceBlock.updateShape: stranica kojoj susjed vise nije pun otpada (removeFace)
		for (int32 Face = 0; Face < 6; Face++)
		{
			if (HasFace(Def, Result, Face) && !CanMultifaceAttach(Pos, GFaces[Face].Direction))
			{
				Result = Def.WithStatePropertyValue(Result, GFaces[Face].Name, TEXT("false"));
			}
		}
		return Result;

	case EBlockBehavior::Vine:
		// VineBlock.getUpdatedState: gornja stranica po bloku iznad, vodoravna po canSupportAtFace ili po
		// povijusi iznad koja ima istu stranicu
		if (HasFace(Def, Result, 1))
		{
			Result = Def.WithStatePropertyValue(Result, TEXT("up"), CanMultifaceAttach(Pos, Up) ? TEXT("true") : TEXT("false"));
		}
		for (const int32 Face : GHorizontalFaces)
		{
			if (HasFace(Def, Result, Face))
			{
				Result = Def.WithStatePropertyValue(Result, GFaces[Face].Name,
					CanVineSupportAtFace(Pos, GFaces[Face].Direction) ? TEXT("true") : TEXT("false"));
			}
		}
		return Result;

	case EBlockBehavior::MossyCarpet:
	{
		// MossyCarpetBlock.getUpdatedState (provjereno u bytecodeu): stranica uz punu stranicu susjeda postane
		// niska (pri postavljanju ili na tepihu s dnom), inace ostaje kakva je; niska je visoka kad je iznad
		// tepih bez dna s tom stranicom, a tepih bez dna gubi stranicu koju tepih ispod nema
		const bool bBase = Def.GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true");
		bCreateSides |= bBase;
		const FIntVector Above = Pos + Up;
		const FIntVector Below = Pos - Up;
		for (const int32 Face : GHorizontalFaces)
		{
			const TCHAR* Name = GFaces[Face].Name;
			FString Side = CanMultifaceAttach(Pos, GFaces[Face].Direction)
				? (bCreateSides ? FString(TEXT("low")) : Def.GetStatePropertyValue(State, Name)) : FString(TEXT("none"));
			if (Side == TEXT("low"))
			{
				if (GetBlockTypeAt(Above) == Def.BlockType)
				{
					const uint16 AboveState = GetBlockStateAt(Above);
					if (Def.GetStatePropertyValue(AboveState, Name) != TEXT("none") && Def.GetStatePropertyValue(AboveState, TEXT("bottom")) == TEXT("false"))
					{
						Side = TEXT("tall");
					}
				}
				if (!bBase && GetBlockTypeAt(Below) == Def.BlockType && Def.GetStatePropertyValue(GetBlockStateAt(Below), Name) == TEXT("none"))
				{
					Side = TEXT("none");
				}
			}
			Result = Def.WithStatePropertyValue(Result, Name, Side);
		}
		return Result;
	}

	default:
		return State;
	}
}

bool AVoxelWorld::HasAnyFace(const FBlockDefinition& Def, uint16 State) const
{
	if (Def.Behavior == EBlockBehavior::MossyCarpet)
	{
		if (Def.GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true"))
		{
			return true;
		}
		for (const int32 Face : GHorizontalFaces)
		{
			if (Def.GetStatePropertyValue(State, GFaces[Face].Name) != TEXT("none"))
			{
				return true;
			}
		}
		return false;
	}
	for (int32 Face = 0; Face < 6; Face++)
	{
		if (HasFace(Def, State, Face))
		{
			return true;
		}
	}
	return false;
}

int32 AVoxelWorld::GetMossyCarpetTopper(const FBlockDefinition& Def, const FIntVector& Pos, TFunctionRef<bool()> KeepSide) const
{
	// MossyCarpetBlock.createTopperWithSideChance: iznad je zamjenjiv blok (zrak, trava) ili tepih bez dna; novi
	// tepih nema dna, stranice dobiva kao pri postavljanju, a svaka ostaje uz KeepSide (pri postavljanju 50 %)
	const FIntVector Above = Pos + FIntVector(0, 0, 1);
	const EBlockType AboveType = GetBlockTypeAt(Above);
	const bool bCarpet = AboveType == Def.BlockType;
	const uint16 AboveState = GetBlockStateAt(Above);
	if (bCarpet && Def.GetStatePropertyValue(AboveState, TEXT("bottom")) == TEXT("true"))
	{
		return -1;
	}
	if (!bCarpet && AboveType != EBlockType::Air)
	{
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* AboveDef = Registry ? Registry->GetBlockDefinition(AboveType) : nullptr;
		if (!AboveDef || !AboveDef->bReplaceable)
		{
			return -1;
		}
	}
	uint16 State = Def.WithStatePropertyValue(0, TEXT("bottom"), TEXT("false"));
	State = GetFacesUpdatedState(Def, Above, State, /*bCreateSides=*/true);
	for (const int32 Face : GHorizontalFaces)
	{
		if (Def.GetStatePropertyValue(State, GFaces[Face].Name) != TEXT("none") && !KeepSide())
		{
			State = Def.WithStatePropertyValue(State, GFaces[Face].Name, TEXT("none"));
		}
	}
	return HasAnyFace(Def, State) && !(bCarpet && State == AboveState) ? State : -1;
}

int32 AVoxelWorld::GetFlatPlantPlacementState(const FBlockDefinition& Def, const FIntVector& Pos, const TArray<FIntVector>& Directions,
	const FIntVector& Horizontal) const
{
	const bool bExisting = GetBlockTypeAt(Pos) == Def.BlockType;
	const uint16 Existing = bExisting ? GetBlockStateAt(Pos) : 0;
	switch (Def.Behavior)
	{
	case EBlockBehavior::FlowerBed:
	case EBlockBehavior::LeafLitter:
	{
		// SegmentableBlock.getStateForPlacement: na istom bloku komad vise (najvise 4), inace jedan komad koji
		// gleda prema igracu (getHorizontalDirection().getOpposite())
		const TCHAR* Amount = SegmentProperty(Def);
		if (bExisting)
		{
			const int32 Count = FMath::Min(4, FCString::Atoi(*Def.GetStatePropertyValue(Existing, Amount)) + 1);
			const uint16 State = Def.WithStatePropertyValue(Existing, Amount, FString::FromInt(Count));
			return State != Existing ? State : -1;
		}
		return Def.WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
	}

	case EBlockBehavior::Multiface:
	case EBlockBehavior::Vine:
		// MultifaceBlock.getStateForPlacement: prvi smjer s popisa (najblizi pogledu, kliknuta stranica prva) kojem
		// stranica jos nije zauzeta i ima oslonac. VineBlock isto, bez donje stranice i s canSupportAtFace;
		// povijusa kojoj se nista ne doda ostaje ista, pa setBlock ne uspije
		for (const FIntVector& Direction : Directions)
		{
			const int32 Face = FaceIndex(Direction);
			if (Face == INDEX_NONE || (bExisting && HasFace(Def, Existing, Face)))
			{
				continue;
			}
			const bool bSupported = Def.Behavior == EBlockBehavior::Vine ? CanVineSupportAtFace(Pos, Direction) : CanMultifaceAttach(Pos, Direction);
			if (bSupported)
			{
				return Def.WithStatePropertyValue(Existing, GFaces[Face].Name, TEXT("true"));
			}
		}
		return -1;

	default:
		return -1;
	}
}

bool AVoxelWorld::IsMergingPlacement(const FIntVector& Pos, EItemType Item, bool bSecondaryUse) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockForItem(Item) : nullptr;
	if (!Def || GetBlockTypeAt(Pos) != Def->BlockType)
	{
		return false;
	}
	const EBlockBehavior Behavior = Def->Behavior;
	return (Behavior == EBlockBehavior::FlowerBed || Behavior == EBlockBehavior::LeafLitter || Behavior == EBlockBehavior::Multiface
		|| Behavior == EBlockBehavior::Vine) && IsReplaceableFor(Pos, Item, bSecondaryUse);
}

bool AVoxelWorld::GetMultifaceSpreadTarget(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State, int32 StartFace, int32 SpreadFace,
	FIntVector& OutPos, int32& OutFace) const
{
	// MultifaceSpreader.getSpreadFromFaceTowardDirection: smjer sirenja nije na osi pocetne stranice; izvor ima
	// pocetnu stranicu, a stranicu u smjeru sirenja nema (isOtherBlockValidAsSource je false)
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
		const EBlockType TargetType = GetBlockTypeAt(Targets[Index]);
		if (!IsValidZ(Targets[Index].Z) || (TargetType != EBlockType::Air && TargetType != Def.BlockType))
		{
			continue;
		}
		if (TargetType == Def.BlockType && HasFace(Def, GetBlockStateAt(Targets[Index]), Faces[Index]))
		{
			continue;
		}
		if (CanMultifaceAttach(Targets[Index], GFaces[Faces[Index]].Direction))
		{
			OutPos = Targets[Index];
			OutFace = Faces[Index];
			return true;
		}
	}
	return false;
}

bool AVoxelWorld::SpreadMultifaceRandomly(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State)
{
	// spreadFromRandomFaceTowardRandomDirection: stranice izvora izmijesane, za svaku koju ima smjerovi izmijesani,
	// prvi smjer u koji se moze siriti dobije stranicu (spreadToFace -> placeBlock, setBlock bez obavijesti susjeda)
	int32 Faces[6];
	ShuffledFaces(BoneMealRandom, Faces);
	for (const int32 Face : Faces)
	{
		if (!HasFace(Def, State, Face))
		{
			continue;
		}
		int32 Spreads[6];
		ShuffledFaces(BoneMealRandom, Spreads);
		for (const int32 Spread : Spreads)
		{
			FIntVector Target;
			int32 TargetFace = INDEX_NONE;
			if (!GetMultifaceSpreadTarget(Def, Pos, State, Face, Spread, Target, TargetFace))
			{
				continue;
			}
			if (GetBlockTypeAt(Target) == Def.BlockType)
			{
				SetBlockStateAt(Target, Def.WithStatePropertyValue(GetBlockStateAt(Target), GFaces[TargetFace].Name, TEXT("true")));
			}
			else
			{
				SetBlockType(Target.X, Target.Y, Target.Z, Def.BlockType, Def.WithStatePropertyValue(0, GFaces[TargetFace].Name, TEXT("true")));
			}
			return true;
		}
	}
	return false;
}

void AVoxelWorld::TickVine(const FIntVector& Pos, uint16 State)
{
	// VineBlock.randomTick (provjereno u bytecodeu); pravilo igre doVinesSpread je ukljuceno
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Vine) : nullptr;
	if (!Def || BlockTickRandom.RandHelper(4) != 0)
	{
		return;
	}
	FRandomStream& Random = BlockTickRandom;
	const FIntVector Up(0, 0, 1);
	const FIntVector Above = Pos + Up;
	const int32 Face = Random.RandHelper(6);   // Direction.getRandom
	const FIntVector Direction = GFaces[Face].Direction;
	const auto IsAir = [this](const FIntVector& At) { return IsValidZ(At.Z) && GetBlockTypeAt(At) == EBlockType::Air; };
	const auto WithFace = [Def](uint16 InState, const FIntVector& Dir, bool bValue)
	{
		return Def->WithStatePropertyValue(InState, GFaces[FaceIndex(Dir)].Name, bValue ? TEXT("true") : TEXT("false"));
	};
	const auto HasHorizontal = [Def](uint16 InState)
	{
		for (const int32 H : GHorizontalFaces)
		{
			if (HasFace(*Def, InState, H))
			{
				return true;
			}
		}
		return false;
	};
	// VineBlock.canSpread: u kvadru 9 x 3 x 9 oko povijuse manje od pet povijusa (ukljucujuci nju)
	const auto CanSpread = [this, &Pos]()
	{
		int32 Remaining = 5;
		for (int32 DX = -4; DX <= 4; DX++)
		{
			for (int32 DZ = -1; DZ <= 1; DZ++)
			{
				for (int32 DY = -4; DY <= 4; DY++)
				{
					if (GetBlockTypeAt(Pos + FIntVector(DX, DY, DZ)) == EBlockType::Vine && --Remaining <= 0)
					{
						return false;
					}
				}
			}
		}
		return true;
	};

	if (Direction.Z == 0 && !HasFace(*Def, State, Face))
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
			const bool bCW = HasFace(*Def, State, FaceIndex(CW));
			const bool bCCW = HasFace(*Def, State, FaceIndex(CCW));
			const FIntVector CWPos = Target + CW;
			const FIntVector CCWPos = Target + CCW;
			if (bCW && CanMultifaceAttach(Target, CW))
			{
				SetBlockType(Target.X, Target.Y, Target.Z, EBlockType::Vine, WithFace(0, CW, true));
			}
			else if (bCCW && CanMultifaceAttach(Target, CCW))
			{
				SetBlockType(Target.X, Target.Y, Target.Z, EBlockType::Vine, WithFace(0, CCW, true));
			}
			else if (bCW && IsAir(CWPos) && CanMultifaceAttach(CWPos, Direction * -1))
			{
				SetBlockType(CWPos.X, CWPos.Y, CWPos.Z, EBlockType::Vine, WithFace(0, Direction * -1, true));
			}
			else if (bCCW && IsAir(CCWPos) && CanMultifaceAttach(CCWPos, Direction * -1))
			{
				SetBlockType(CCWPos.X, CCWPos.Y, CCWPos.Z, EBlockType::Vine, WithFace(0, Direction * -1, true));
			}
			else if (Random.FRand() < 0.05f && CanMultifaceAttach(Target, Up))
			{
				SetBlockType(Target.X, Target.Y, Target.Z, EBlockType::Vine, WithFace(0, Up, true));
			}
		}
		else if (CanMultifaceAttach(Pos, Direction))
		{
			// Puna stranica susjeda: povijusa dobije tu stranicu
			SetBlockStateAt(Pos, WithFace(State, Direction, true));
		}
		return;
	}

	if (Direction.Z > 0 && Pos.Z < WorldMaxZ)
	{
		if (CanVineSupportAtFace(Pos, Up))
		{
			SetBlockStateAt(Pos, WithFace(State, Up, true));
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
				if (Random.RandHelper(2) != 0 || !CanMultifaceAttach(Above, GFaces[H].Direction))
				{
					NewState = Def->WithStatePropertyValue(NewState, GFaces[H].Name, TEXT("false"));
				}
			}
			if (HasHorizontal(NewState))
			{
				SetBlockType(Above.X, Above.Y, Above.Z, EBlockType::Vine, NewState);
			}
			return;
		}
	}

	if (Pos.Z > WorldMinZ)
	{
		// Dolje: u zrak ili na povijusu ispod prenese nasumicne vodoravne stranice (copyRandomFaces)
		const FIntVector Below = Pos - Up;
		const EBlockType BelowType = GetBlockTypeAt(Below);
		if (BelowType == EBlockType::Air || BelowType == EBlockType::Vine)
		{
			const uint16 Base = BelowType == EBlockType::Air ? 0 : GetBlockStateAt(Below);
			uint16 NewState = Base;
			for (const int32 H : GHorizontalFaces)
			{
				if (Random.RandHelper(2) != 0 && HasFace(*Def, State, H))
				{
					NewState = Def->WithStatePropertyValue(NewState, GFaces[H].Name, TEXT("true"));
				}
			}
			if (NewState != Base && HasHorizontal(NewState))
			{
				if (BelowType == EBlockType::Air)
				{
					SetBlockType(Below.X, Below.Y, Below.Z, EBlockType::Vine, NewState);
				}
				else
				{
					SetBlockStateAt(Below, NewState);
				}
			}
		}
	}
}

FIntVector AVoxelWorld::GetHangingMossTip(const FIntVector& Pos) const
{
	// HangingMossBlock.getTip: niz prema dolje dok je ondje ista mahovina
	FIntVector Tip = Pos;
	const EBlockType Type = GetBlockTypeAt(Pos);
	while (IsValidZ(Tip.Z - 1) && GetBlockTypeAt(Tip - FIntVector(0, 0, 1)) == Type)
	{
		Tip.Z--;
	}
	return Tip;
}

bool AVoxelWorld::AnimateFlatPlant(const FIntVector& Pos, EBlockType Type)
{
	const EBlockBehavior Behavior = BehaviorByType[(uint16)Type];
	if (Behavior == EBlockBehavior::HangingMoss)
	{
		// HangingMossBlock.animateTick: jednom u 500 zvuk, ako mahovina visi s debla ili lisca blijedog hrasta
		if (ParticleRandom.RandHelper(500) != 0)
		{
			return false;
		}
		const EBlockType AboveType = GetBlockTypeAt(Pos + FIntVector(0, 0, 1));
		UBlockRegistry* Registry = UBlockRegistry::Get(this);
		if (Registry && (Registry->HasBlockTag(AboveType, TEXT("pale_oak_logs")) || AboveType == EBlockType::PaleOakLeaves))
		{
			float Volume = 1.f;
			float Pitch = 1.f;
			if (USoundBase* Sound = Registry->GetEventSound(TEXT("block.pale_hanging_moss.idle"), Volume, Pitch))
			{
				UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
			}
			PaleMossIdleSounds++;
		}
		return false;
	}
	if (Behavior != EBlockBehavior::SporeBlossom)
	{
		return false;
	}

	// SporeBlossomBlock.animateTick: spora koja pada iz cvijeta (0.7 bloka iznad dna celije), pa 14 pokusaja
	// spore u zraku: celija do 10 vodoravno i do 9 ispod cvijeta koja nema punu koliziju. Minecraftove
	// koordinate pocinju u kutu celije, a nase u sredistu.
	const double FallX = Pos.X - 0.5 + ParticleRandom.FRand();
	const double FallUp = Pos.Z - 0.5 + 0.7;
	const double FallY = Pos.Y - 0.5 + ParticleRandom.FRand();
	SpawnBlockParticle(SporeFallParticleKind, FVector(FallX, FallY, FallUp));
	for (int32 Attempt = 0; Attempt < 14; Attempt++)
	{
		const int32 DX = ParticleRandom.RandRange(-10, 10);
		const int32 DUp = -ParticleRandom.RandHelper(10);
		const int32 DY = ParticleRandom.RandRange(-10, 10);
		const FIntVector Cell = Pos + FIntVector(DX, DY, DUp);
		if (IsCollisionFullBlock(Cell))
		{
			continue;
		}
		const double X = Cell.X - 0.5 + ParticleRandom.FRand();
		const double Up = Cell.Z - 0.5 + ParticleRandom.FRand();
		const double Y = Cell.Y - 0.5 + ParticleRandom.FRand();
		if (BlockParticles[SporeAirParticleKind].Num() < GSporeAirLimit)
		{
			SpawnBlockParticle(SporeAirParticleKind, FVector(X, Y, Up), FVector(0.0, 0.0, -0.8));
		}
	}
	return true;
}
