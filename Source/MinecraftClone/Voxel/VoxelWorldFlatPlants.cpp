// Plosnate i visece biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6e): latice i divlje cvijece (FlowerBedBlock),
// lisce na tlu (LeafLitterBlock), blijedi mahovinasti tepih (MossyCarpetBlock), svjetlucavi lisaj (MultifaceBlock,
// MultifaceSpreader), povijusa (VineBlock), viseci korijen (HangingRootsBlock), blijeda viseca mahovina
// (HangingMossBlock) i cvijet spora (SporeBlossomBlock). Prepisano iz bytecodea 1.21.11. Oslonac je u
// CanBlockSurvive, stranice po susjedima u GetConnectedState, a ovdje su pomocna pravila, sirenje,
// animateTick i voxel.flatplanttest. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "BlockMiningComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

using namespace VoxelGrid;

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

	/** Direction.getClockWise gledano odozgo: north -> east -> south -> west */
	FIntVector ClockWise(const FIntVector& Direction)
	{
		return FIntVector(-Direction.Y, Direction.X, 0);
	}

	FIntVector CounterClockWise(const FIntVector& Direction)
	{
		return FIntVector(Direction.Y, -Direction.X, 0);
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

/**
 * voxel.flatplanttest - provjeri dio 6e ([FLATPLANT] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelFlatPlantTestCmd(
	TEXT("voxel.flatplanttest"),
	TEXT("Provjeri dio 6e: latice, lisce na tlu, blijedi tepih, lisaj, povijusu, viseci korijen, viseci mahovinu i cvijet spora."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunFlatPlantTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunFlatPlantTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const UBlockMiningComponent* Mining = Player ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Player || !Registry || !Recipes || !Mining)
	{
		UE_LOG(LogTemp, Warning, TEXT("[FLATPLANT] test: nema igraca, registryja, recepata ili kopanja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Log, TEXT("[FLATPLANT] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Def = [Registry](EBlockType Type) { return Registry->GetBlockDefinition(Type); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return D ? D->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	// Stranice redom down, up, north, south, west, east kao "1" i "0" (Direction.values())
	const auto Faces = [&Property](const FIntVector& Pos)
	{
		FString Out;
		for (const FFace& Face : GFaces)
		{
			Out += Property(Pos, Face.Name) == TEXT("true") ? TEXT("1") : TEXT("0");
		}
		return Out;
	};
	const auto StateOf = [Registry](EBlockType Type, const TArray<TPair<FString, FString>>& Values)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(Type);
		uint16 State = 0;
		for (const TPair<FString, FString>& Value : Values)
		{
			State = D ? D->WithStatePropertyValue(State, Value.Key, Value.Value) : 0;
		}
		return State;
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};
	const FVector LookDown(0.2f, 0.3f, -0.93f);
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0), South(0, 1, 0), West(-1, 0, 0);

	// 1. Podaci: devet blokova, ponasanje po klasi, broj stanja (bez waterlogged), svjetlo lisaja, boje, brasno,
	//    nasumicni tick povijuse, penjalica, obris po stanju i boja suhog lisca bioma
	{
		TArray<FString> Wrong;
		const auto Expect = [&](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const struct { EBlockType Type; EBlockBehavior Behavior; int32 States; EBoneMealType BoneMeal; } Expected[] = {
			{ EBlockType::PinkPetals, EBlockBehavior::FlowerBed, 16, EBoneMealType::Segment },
			{ EBlockType::Wildflowers, EBlockBehavior::FlowerBed, 16, EBoneMealType::Segment },
			{ EBlockType::LeafLitter, EBlockBehavior::LeafLitter, 16, EBoneMealType::None },
			{ EBlockType::PaleMossCarpet, EBlockBehavior::MossyCarpet, 162, EBoneMealType::MossyCarpet },
			{ EBlockType::GlowLichen, EBlockBehavior::Multiface, 64, EBoneMealType::Multiface },
			{ EBlockType::Vine, EBlockBehavior::Vine, 32, EBoneMealType::None },
			{ EBlockType::HangingRoots, EBlockBehavior::HangingRoots, 1, EBoneMealType::None },
			{ EBlockType::PaleHangingMoss, EBlockBehavior::HangingMoss, 2, EBoneMealType::HangingMoss },
			{ EBlockType::SporeBlossom, EBlockBehavior::SporeBlossom, 1, EBoneMealType::None },
		};
		for (const auto& E : Expected)
		{
			const FBlockDefinition* D = Def(E.Type);
			Expect(D && D->Behavior == E.Behavior && D->GetNumStates() == E.States && D->BoneMeal.Type == E.BoneMeal && D->Models.Num() > 0
				&& Registry->GetItemDefinition(UInventoryComponent::BlockTypeToItemType(E.Type)) != nullptr, *StaticEnum<EBlockType>()->GetNameStringByValue((int64)E.Type));
		}
		const FBlockDefinition* Lichen = Def(EBlockType::GlowLichen);
		const FBlockDefinition* Vine = Def(EBlockType::Vine);
		const FBlockDefinition* Petals = Def(EBlockType::PinkPetals);
		Expect(Lichen && Lichen->LightLevel == 7 && !Lichen->bHasCollision && !Lichen->bBlocksLight, TEXT("lisaj svjetlo 7"));
		Expect(Petals && Petals->BiomeTint == EBiomeTintType::Grass && Def(EBlockType::LeafLitter)->BiomeTint == EBiomeTintType::DryFoliage
			&& Vine && Vine->BiomeTint == EBiomeTintType::Foliage, TEXT("boje"));
		Expect(Vine && Vine->bRandomTicks && Registry->HasBlockTag(EBlockType::Vine, TEXT("climbable")), TEXT("povijusa tick i penjalica"));
		Expect(Def(EBlockType::PaleMossCarpet)->bHasCollision && Def(EBlockType::PaleMossBlock)->BoneMeal.Feature.Vegetation[0].Block == EBlockType::PaleMossCarpet,
			TEXT("blijedi tepih kolizija i brasno blijede mahovine"));
		// Obris jednog komada latica gledanih na sjever: Minecraftov kvadrant [0, 0, 0, 8, 3, 8] (sjeverozapad)
		const FBox One = GetBlockOutlineBox(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("facing"), TEXT("north") }, { TEXT("flower_amount"), TEXT("1") } }));
		const FBox Four = GetBlockOutlineBox(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("facing"), TEXT("north") }, { TEXT("flower_amount"), TEXT("4") } }));
		Expect(One.Min.Equals(FVector(-50.f, -50.f, -50.f), 0.1f) && One.Max.Equals(FVector(0.f, 0.f, -50.f + 300.f / 16.f), 0.1f)
			&& Four.Min.Equals(FVector(-50.f, -50.f, -50.f), 0.1f) && Four.Max.Equals(FVector(50.f, 50.f, -50.f + 300.f / 16.f), 0.1f), TEXT("obris latica"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.pale_hanging_moss.idle"), Volume, Pitch) != nullptr, TEXT("zvuk block.pale_hanging_moss.idle"));
		const FString Dry = GetBiomeAt(0, 0).DryFoliageTint.ToFColor(true).ToHex();
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 9 blokova (ponasanje, stanja, brasno, predmet), lisaj svjetlo 7, boje (trava, suho lisce, lisce), povijusa penjalica, obris latica, zvuk mahovine; suho lisce bioma %s; krivih %d%s%s"),
			*Dry, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti: latice i divlje cvijece u boju, blijedi tepih iz blijede mahovine, mahovinasta kaldrma od povijuse
	{
		const EItemType N = EItemType::None;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Pink = Made({ EItemType::PinkPetals, N, N, N }, 2);
		const FString Yellow = Made({ N, EItemType::Wildflowers, N, N }, 2);
		const FString Carpet = Made({ EItemType::PaleMossBlock, EItemType::PaleMossBlock, N, N }, 2);
		const FString Cobble = Made({ EItemType::Cobblestone, EItemType::Vine, N, N }, 2);
		Check(Pink == TEXT("PinkDye x1") && Yellow == TEXT("YellowDye x1") && Carpet == TEXT("PaleMossCarpet x3") && Cobble == TEXT("MossyCobblestone x1"),
			FString::Printf(TEXT("recepti: latice %s (PinkDye x1), divlje cvijece %s (YellowDye x1), 2 blijede mahovine %s (PaleMossCarpet x3), kaldrma i povijusa %s (MossyCobblestone x1)"),
				*Pink, *Yellow, *Carpet, *Cobble));
	}

	// 3. Plijen po tablicama iz jara: komadi latica i lisca na tlu, tepih samo s dnom, lisaj po stranicama samo
	//    skarama, povijusa, viseci korijen i mahovina samo skarama, cvijet spora sebe
	{
		FRandomStream Random(31);
		const auto Count = [this, &Random](EBlockType Type, uint16 State, EItemType Tool)
		{
			TArray<FLootDrop> Out;
			GetBlockDrops(Type, State, Tool, Out, &Random);
			int32 Total = 0;
			for (const FLootDrop& Drop : Out)
			{
				Total += Drop.Item == UInventoryComponent::BlockTypeToItemType(Type) ? Drop.Count : 100;
			}
			return Total;
		};
		FString Text;
		bool bOk = true;
		for (int32 Amount = 1; Amount <= 4; Amount++)
		{
			const int32 Petals = Count(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("flower_amount"), FString::FromInt(Amount) } }), EItemType::None);
			const int32 Litter = Count(EBlockType::LeafLitter, StateOf(EBlockType::LeafLitter, { { TEXT("segment_amount"), FString::FromInt(Amount) } }), EItemType::None);
			bOk &= Petals == Amount && Litter == Amount;
			Text += FString::Printf(TEXT("%s%d/%d"), Text.IsEmpty() ? TEXT("") : TEXT(" "), Petals, Litter);
		}
		const int32 CarpetBase = Count(EBlockType::PaleMossCarpet, 0, EItemType::None);
		const int32 CarpetTop = Count(EBlockType::PaleMossCarpet, StateOf(EBlockType::PaleMossCarpet, { { TEXT("bottom"), TEXT("false") }, { TEXT("north"), TEXT("low") } }), EItemType::None);
		const uint16 ThreeFaces = StateOf(EBlockType::GlowLichen, { { TEXT("down"), TEXT("true") }, { TEXT("north"), TEXT("true") }, { TEXT("east"), TEXT("true") } });
		const int32 LichenShears = Count(EBlockType::GlowLichen, ThreeFaces, EItemType::Shears);
		const int32 LichenHand = Count(EBlockType::GlowLichen, ThreeFaces, EItemType::None);
		const uint16 NorthVine = StateOf(EBlockType::Vine, { { TEXT("north"), TEXT("true") } });
		const int32 VineShears = Count(EBlockType::Vine, NorthVine, EItemType::Shears);
		const int32 VineHand = Count(EBlockType::Vine, NorthVine, EItemType::None);
		const int32 Roots = Count(EBlockType::HangingRoots, 0, EItemType::Shears) * 10 + Count(EBlockType::HangingRoots, 0, EItemType::None);
		const int32 Moss = Count(EBlockType::PaleHangingMoss, 0, EItemType::Shears) * 10 + Count(EBlockType::PaleHangingMoss, 0, EItemType::None);
		const int32 Spore = Count(EBlockType::SporeBlossom, 0, EItemType::None);
		bOk &= CarpetBase == 1 && CarpetTop == 0 && LichenShears == 3 && LichenHand == 0 && VineShears == 1 && VineHand == 0 && Roots == 10 && Moss == 10 && Spore == 1;
		Check(bOk, FString::Printf(TEXT("plijen: latice/lisce po komadima %s (1/1 2/2 3/3 4/4); tepih s dnom %d (1), bez dna %d (0); lisaj s 3 stranice skarama %d (3), rukom %d (0); povijusa skarama %d (1), rukom %d (0); korijen %d i mahovina %d (10 = samo skarama); cvijet spora %d (1)"),
			*Text, CarpetBase, CarpetTop, LichenShears, LichenHand, VineShears, VineHand, Roots, Moss, Spore));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 16));
	TArray<FIntVector> Built;
	const auto Set = [this, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [this, &Built]()
	{
		TSet<FIntVector> Cells;
		for (const FIntVector& Pos : Built)
		{
			for (int32 DZ = -3; DZ <= 3; DZ++)
			{
				for (int32 DX = -1; DX <= 1; DX++)
				{
					for (int32 DY = -1; DY <= 1; DY++)
					{
						Cells.Add(Pos + FIntVector(DX, DY, DZ));
					}
				}
			}
		}
		TArray<FIntVector> Sorted = Cells.Array();
		Sorted.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Sorted)
		{
			if (GetBlockTypeAt(Pos) != EBlockType::Air)
			{
				SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		Built.Reset();
	};

	// 4. Latice i lisce na tlu: komad gleda prema igracu, klik istim predmetom doda komad do cetiri (Shift ne),
	//    latice samo na zemlji, lisce na cvrstoj gornjoj stranici, bez oslonca ispadnu svi komadi; brasno na
	//    laticama doda komad, na cetiri ispusti latice
	{
		const FIntVector Grass = Base;
		Set(Grass, EBlockType::Grass);
		const FIntVector Petal = Grass + Up;
		// Igrac gleda na istok: komad gleda na zapad
		const bool bFirst = PlaceItemAt(Petal, EItemType::PinkPetals, Up, FVector(0.8f, 0.1f, -0.6f));
		const FString Facing = Property(Petal, TEXT("facing"));
		FString Amounts = Property(Petal, TEXT("flower_amount"));
		for (int32 Click = 0; Click < 4; Click++)
		{
			// Klik na gornju stranicu samih latica: latice se dopune (kliknuti blok je zamjenjiv)
			PlaceItemAt(Petal + Up, EItemType::PinkPetals, Up, LookDown);
			Amounts += Property(Petal, TEXT("flower_amount"));
		}
		const bool bAbove = GetBlockTypeAt(Petal + Up) == EBlockType::Air;
		Set(Grass + East * 2, EBlockType::Grass);
		PlaceItemAt(Grass + East * 2 + Up, EItemType::Wildflowers, Up, LookDown);
		const bool bShift = !PlaceItemAt(Grass + East * 2 + Up * 2, EItemType::Wildflowers, Up, LookDown, nullptr, /*bSecondaryUse=*/true)
			&& Property(Grass + East * 2 + Up, TEXT("flower_amount")) == TEXT("1");
		Set(Grass + East * 4, EBlockType::Stone);
		const bool bPetalOnStone = PlaceItemAt(Grass + East * 4 + Up, EItemType::PinkPetals, Up, LookDown);
		const bool bLitterOnStone = PlaceItemAt(Grass + East * 4 + Up, EItemType::LeafLitter, Up, LookDown);
		Set(Grass + East * 6, EBlockType::OakSlab);
		const bool bLitterOnSlab = PlaceItemAt(Grass + East * 6 + Up, EItemType::LeafLitter, Up, LookDown);
		// Brasno: 1 -> 2 -> 3 -> 4, pa latice
		NewDrops();
		FString Meal = Property(Grass + East * 2 + Up, TEXT("flower_amount"));
		for (int32 Use = 0; Use < 4; Use++)
		{
			ApplyBoneMeal(Grass + East * 2 + Up);
			Meal += Property(Grass + East * 2 + Up, TEXT("flower_amount"));
		}
		const int32 MealDrops = NewDrops().FindRef(EItemType::Wildflowers);
		// Bez oslonca ispadnu svi komadi
		SetBlockType(Grass.X, Grass.Y, Grass.Z, EBlockType::Air);
		const int32 Fallen = NewDrops().FindRef(EItemType::PinkPetals);
		ClearAll();
		Check(bFirst && Facing == TEXT("west") && Amounts == TEXT("12344") && bAbove && bShift && !bPetalOnStone && bLitterOnStone && !bLitterOnSlab
			&& Meal == TEXT("12344") && MealDrops == 1 && Fallen == 4,
			FString::Printf(TEXT("latice: postavljene %s, facing %s (west, prema igracu), komadi %s (12344), peti klik nista iznad %s; Shift ne dopunjava %s; latice na kamenu %s (ne), lisce na kamenu %s (da), na ploci %s (ne); brasno %s (12344), ispustilo %d (1); bez zemlje ispalo %d (4)"),
				bFirst ? TEXT("da") : TEXT("NE"), *Facing, *Amounts, bAbove ? TEXT("da") : TEXT("NE"), bShift ? TEXT("da") : TEXT("NE"),
				bPetalOnStone ? TEXT("DA") : TEXT("ne"), bLitterOnStone ? TEXT("da") : TEXT("NE"), bLitterOnSlab ? TEXT("DA") : TEXT("ne"), *Meal, MealDrops, Fallen));
	}

	// 5. Svjetlucavi lisaj: stranica na kliknutom zidu, isti predmet doda stranicu (pod), drugi predmet ga zamijeni;
	//    svjetlo 7; stranica bez oslonca otpada, bez ijedne stranice lisaj nestaje (rukom bez plijena); brasno doda
	//    tocno jednu stranicu s osloncem
	{
		const FIntVector Pos = Base + Up * 2;
		Set(Pos + North, EBlockType::Stone);
		Set(Pos - Up, EBlockType::Stone);
		// Klik na juznu stranicu kamena sjeverno od Pos, pogled na sjever
		const bool bWall = PlaceItemAt(Pos, EItemType::GlowLichen, South, FVector(0.f, -1.f, -0.1f));
		const FString First = Faces(Pos);
		// Klik na sam lisaj (istim predmetom): pogled dolje, stranica na pod
		const bool bFloor = PlaceItemAt(Pos + South, EItemType::GlowLichen, South, FVector(0.f, -0.3f, -0.95f));
		const FString Second = Faces(Pos);
		const int32 Light = GetBlockLightAt(Pos);
		const bool bValid = IsValidBoneMealTarget(Pos, EBlockType::GlowLichen, GetBlockStateAt(Pos));
		// Kamen ispod nestane: podna stranica otpada, lisaj ostaje na zidu
		NewDrops();
		SetBlockType(Pos.X, Pos.Y, Pos.Z - 1, EBlockType::Air);
		const FString AfterFloor = Faces(Pos);
		SetBlockType(Pos.X, Pos.Y - 1, Pos.Z, EBlockType::Air);
		const bool bGone = GetBlockTypeAt(Pos) == EBlockType::Air;
		const int32 Dropped = NewDrops().Num();
		ClearAll();

		// Brasno na lisaju na sredini kamenog poda: nova stranica (isti blok ili susjed) na punoj stranici
		BoneMealRandom.Initialize(66);
		int32 Added = 0, Bad = 0, Spread = 0;
		const FIntVector Center = Base + Up * 2 + East * 3;
		for (int32 Trial = 0; Trial < 40; Trial++)
		{
			for (int32 X = -2; X <= 2; X++)
			{
				for (int32 Y = -2; Y <= 2; Y++)
				{
					Set(Center + FIntVector(X, Y, -1), EBlockType::Stone);
				}
			}
			Set(Center + North, EBlockType::Stone);
			Set(Center, EBlockType::GlowLichen, StateOf(EBlockType::GlowLichen, { { TEXT("down"), TEXT("true") } }));
			ApplyBoneMeal(Center);
			int32 FacesAfter = 0;
			for (int32 X = -1; X <= 1; X++)
			{
				for (int32 Y = -1; Y <= 1; Y++)
				{
					const FIntVector At = Center + FIntVector(X, Y, 0);
					if (GetBlockTypeAt(At) != EBlockType::GlowLichen)
					{
						continue;
					}
					for (int32 Face = 0; Face < 6; Face++)
					{
						if (Property(At, GFaces[Face].Name) == TEXT("true"))
						{
							FacesAfter++;
							Bad += CanMultifaceAttach(At, GFaces[Face].Direction) ? 0 : 1;
						}
					}
					Spread += At != Center ? 1 : 0;
				}
			}
			Added += FacesAfter - 1;
			ClearAll();
		}
		Check(bWall && First == TEXT("001000") && bFloor && Second == TEXT("101000") && Light == 7 && bValid && AfterFloor == TEXT("001000") && bGone && Dropped == 0
			&& Added == 40 && Bad == 0 && Spread > 0,
			FString::Printf(TEXT("lisaj: na zidu %s (001000 = sjever), drugom stranicom %s (101000 + pod), svjetlo %d (7), brasno meta %s; bez poda %s (001000), bez zida nestao %s, plijen rukom %d (0); brasno x40: novih stranica %d (40), bez oslonca %d (0), u susjednu celiju %d"),
				*First, *Second, Light, bValid ? TEXT("da") : TEXT("NE"), *AfterFloor, bGone ? TEXT("da") : TEXT("NE"), Dropped, Added, Bad, Spread));
	}

	// 6. Povijusa: stranica na zidu, ispod nje povijusa koja se drzi one iznad, penjalica; zid nestane - povijuse
	//    ispadnu (samo skarama). Skare je kopaju 2 puta brze.
	{
		const FIntVector Pos = Base + Up * 3 + West * 4;
		Set(Pos + North, EBlockType::Stone);
		const bool bPlaced = PlaceItemAt(Pos, EItemType::Vine, South, FVector(0.f, -1.f, 0.f));
		// Ispod: nema zida, ali povijusa iznad ima sjevernu stranicu (canSupportAtFace). Klik na povijusu bi je samo
		// dopunio (canBeReplaced), pa se celija zadaje izravno, bez kliknute stranice
		const bool bBelow = PlaceItemAt(Pos - Up, EItemType::Vine, FIntVector::ZeroValue, FVector(0.f, -0.6f, 0.8f));
		const FString BelowFaces = Faces(Pos - Up);
		FIntVector Facing = FIntVector::ZeroValue;
		const bool bClimb = IsClimbableAt(Pos, &Facing);
		const bool bReplace = IsReplaceableFor(Pos, EItemType::Stone);
		const float Hand = Mining->GetBreakTime(Pos, EItemType::None);
		const float Shears = Mining->GetBreakTime(Pos, EItemType::Shears);
		NewDrops();
		SetBlockType(Pos.X, Pos.Y - 1, Pos.Z, EBlockType::Air);
		const bool bBothGone = GetBlockTypeAt(Pos) == EBlockType::Air && GetBlockTypeAt(Pos - Up) == EBlockType::Air;
		const int32 Dropped = NewDrops().Num();
		ClearAll();
		Check(bPlaced && bBelow && BelowFaces == TEXT("001000") && bClimb && Facing == South && bReplace && FMath::IsNearlyEqual(Hand, 0.3f)
			&& FMath::IsNearlyEqual(Shears, 0.15f) && bBothGone && Dropped == 0,
			FString::Printf(TEXT("povijusa: na zidu %s, ispod povijuse %s %s (001000), penjalica %s, zid iza (%d,%d) (0,1); drugi predmet je zamijeni %s; rukom %.2f s (0.30), skarama %.2f s (0.15); bez zida obje nestale %s, plijen rukom %d (0)"),
				bPlaced ? TEXT("da") : TEXT("NE"), bBelow ? TEXT("da") : TEXT("NE"), *BelowFaces, bClimb ? TEXT("da") : TEXT("NE"), Facing.X, Facing.Y,
				bReplace ? TEXT("da") : TEXT("NE"), Hand, Shears, bBothGone ? TEXT("da") : TEXT("NE"), Dropped));
	}

	// 7. Rast povijuse (VineBlock.randomTick): povijusa na sjevernom zidu sirokom tri bloka, ispod stropa. U cetvrtini
	//    tickova smjer: dolje i sjever (stranica koju ima) daju povijusu ispod u pola slucajeva, istok i zapad povijusu
	//    uz zid, gore gornju stranicu, jug nista - svaki ishod 1/24. Pet povijusa u kvadru 9 x 3 x 9 zaustavi sirenje.
	{
		const FIntVector Pos = Base + Up * 3 + East * 8;
		const uint16 NorthVine = StateOf(EBlockType::Vine, { { TEXT("north"), TEXT("true") } });
		BlockTickRandom.Initialize(808);
		constexpr int32 Trials = 4800;
		int32 Down = 0, Sideways = 0, UpFace = 0, Other = 0;
		const auto Reset = [&]()
		{
			for (const FIntVector& Cell : { Pos - Up, Pos + East, Pos + West, Pos + South, Pos + East - Up, Pos + West - Up })
			{
				if (GetBlockTypeAt(Cell) != EBlockType::Air)
				{
					SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Air);
				}
			}
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Vine, NorthVine);
		};
		for (int32 X = -1; X <= 1; X++)
		{
			Set(Pos + North + East * X, EBlockType::Stone);
		}
		Set(Pos + Up, EBlockType::Stone);
		for (int32 Trial = 0; Trial < Trials; Trial++)
		{
			Reset();
			TickVine(Pos, NorthVine);
			const bool bDown = GetBlockTypeAt(Pos - Up) == EBlockType::Vine;
			const bool bSide = GetBlockTypeAt(Pos + East) == EBlockType::Vine || GetBlockTypeAt(Pos + West) == EBlockType::Vine;
			const bool bUp = Property(Pos, TEXT("up")) == TEXT("true");
			Down += bDown ? 1 : 0;
			Sideways += bSide ? 1 : 0;
			UpFace += bUp ? 1 : 0;
			Other += GetBlockTypeAt(Pos + South) != EBlockType::Air ? 1 : 0;
		}
		Reset();
		// Pet povijusa u kvadru (cetiri uz isti zid, tri i cetiri bloka dalje): sirenje u stranu staje, prema dolje ne
		for (const int32 X : { -4, -3, 3, 4 })
		{
			Set(Pos + North + East * X, EBlockType::Stone);
			Set(Pos + East * X, EBlockType::Vine, NorthVine);
		}
		int32 CrowdedSide = 0, CrowdedDown = 0;
		for (int32 Trial = 0; Trial < 2400; Trial++)
		{
			Reset();
			TickVine(Pos, NorthVine);
			CrowdedSide += GetBlockTypeAt(Pos + East) == EBlockType::Vine || GetBlockTypeAt(Pos + West) == EBlockType::Vine ? 1 : 0;
			CrowdedDown += GetBlockTypeAt(Pos - Up) == EBlockType::Vine ? 1 : 0;
		}
		ClearAll();
		const float Expected = Trials / 24.f;
		const float Tolerance = 3.f * FMath::Sqrt(Expected);
		Check(FMath::Abs(Down - Expected) < Tolerance && FMath::Abs(Sideways - 2.f * Expected) < 1.5f * Tolerance && FMath::Abs(UpFace - Expected) < Tolerance
			&& Other == 0 && CrowdedSide == 0 && CrowdedDown > 0,
			FString::Printf(TEXT("rast povijuse x%d: dolje %d (%.0f), u stranu %d (%.0f), gornja stranica %d (%.0f), prema jugu %d (0); s pet povijusa u kvadru u stranu %d (0), dolje %d (>0)"),
				Trials, Down, Expected, Sideways, 2.f * Expected, UpFace, Expected, Other, CrowdedSide, CrowdedDown));
	}

	// 8. Blijedi mahovinasti tepih: tepih s dnom i niskim stranicama uz zidove; tepih iznad bez dna nastaje uz zid koji
	//    se nastavlja, a donja stranica tada postane visoka; bez dna nema kolizije; brasno postavi tepih sa svim
	//    stranicama; tepih bez dna nestane kad ispod nema tepiha s dnom
	{
		const FIntVector Pos = Base + Up * 2 + South * 5;
		Set(Pos - Up, EBlockType::Stone);
		Set(Pos + North, EBlockType::Stone);
		Set(Pos + North + Up, EBlockType::Stone);
		Set(Pos + East, EBlockType::Stone);
		const bool bPlaced = PlaceItemAt(Pos, EItemType::PaleMossCarpet, Up, LookDown);
		const FString Placed = Property(Pos, TEXT("bottom")) + TEXT(" ") + Property(Pos, TEXT("north")) + TEXT(" ") + Property(Pos, TEXT("east"))
			+ TEXT(" ") + Property(Pos, TEXT("south"));
		// Iznad: tepih bez dna uz sjeverni zid (istocni se ne nastavlja) ili nista, svaka stranica 50 %
		if (GetBlockTypeAt(Pos + Up) == EBlockType::PaleMossCarpet)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Air);
		}
		// Brasno: tepih sa svim stranicama koje mogu nastati (sjever), a donji tepih dobije visoku stranicu
		const bool bValid = IsValidBoneMealTarget(Pos, EBlockType::PaleMossCarpet, GetBlockStateAt(Pos));
		ApplyBoneMeal(Pos);
		const FString Topper = Property(Pos + Up, TEXT("bottom")) + TEXT(" ") + Property(Pos + Up, TEXT("north")) + TEXT(" ") + Property(Pos + Up, TEXT("east"));
		const FString Tall = Property(Pos, TEXT("north"));
		const bool bTopperPassable = !IsCollisionFaceFull(Pos + Up, FIntVector(0, 0, -1)) && Def(EBlockType::PaleMossCarpet)->StateCollision.IsValidIndex(GetBlockStateAt(Pos + Up))
			&& Def(EBlockType::PaleMossCarpet)->StateCollision[GetBlockStateAt(Pos + Up)].Num() == 0;
		const bool bAgain = IsValidBoneMealTarget(Pos, EBlockType::PaleMossCarpet, GetBlockStateAt(Pos));
		// Bez zida nestaje stranica gornjeg tepiha, a s njom i tepih (nema stranica ni dna); donji ostaje, stranica niska
		NewDrops();
		SetBlockType(Pos.X, Pos.Y - 1, Pos.Z + 1, EBlockType::Air);
		const bool bTopGone = GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const FString BaseNorth = Property(Pos, TEXT("north"));
		const int32 TopDrops = NewDrops().Num();
		// Statistika setPlacedBy: tepih iznad u pola slucajeva
		int32 Toppers = 0;
		for (int32 Trial = 0; Trial < 400; Trial++)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Air);
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			Set(Pos + North + Up, EBlockType::Stone);
			PlaceItemAt(Pos, EItemType::PaleMossCarpet, Up, LookDown);
			Toppers += GetBlockTypeAt(Pos + Up) == EBlockType::PaleMossCarpet ? 1 : 0;
		}
		NewDrops();
		ClearAll();
		Check(bPlaced && Placed == TEXT("true low low none") && bValid && Topper == TEXT("false low none") && Tall == TEXT("tall") && bTopperPassable
			&& !bAgain && bTopGone && BaseNorth == TEXT("low") && TopDrops == 0 && FMath::Abs(Toppers - 200) < 45,
			FString::Printf(TEXT("blijedi tepih: postavljen %s (true low low none = dno, sjever i istok uz zid), brasno meta %s, tepih iznad %s (false low none), donja stranica %s (tall), gornji bez kolizije %s, ponovno meta %s (ne); bez zida gornji nestao %s, donja stranica %s (low: tepih s dnom stranicu stvara iznova), plijen %d (0); tepih iznad pri postavljanju %d od 400 (200)"),
				*Placed, bValid ? TEXT("da") : TEXT("NE"), *Topper, *Tall, bTopperPassable ? TEXT("da") : TEXT("NE"), bAgain ? TEXT("DA") : TEXT("ne"),
				bTopGone ? TEXT("da") : TEXT("NE"), *BaseNorth, TopDrops, Toppers));
	}

	// 9. Visece biljke: korijen i cvijet spora na donjoj stranici kamena, ne na podu; viseca mahovina u nizu (vrh je
	//    samo najdonja), brasno je produlji, a bez oslonca se niz rusi tick po tick
	{
		const FIntVector Ceiling = Base + Up * 8 + West * 8;
		Set(Ceiling, EBlockType::Stone);
		Set(Ceiling + East * 2, EBlockType::Stone);
		Set(Ceiling + East * 4, EBlockType::Stone);
		const FVector LookUp(0.1f, 0.2f, 0.97f);
		const bool bRoots = PlaceItemAt(Ceiling - Up, EItemType::HangingRoots, Up * -1, LookUp);
		const bool bSpore = PlaceItemAt(Ceiling + East * 2 - Up, EItemType::SporeBlossom, Up * -1, LookUp);
		const bool bRootsFloor = PlaceItemAt(Ceiling + Up, EItemType::HangingRoots, Up, LookDown);
		const bool bSporeFloor = PlaceItemAt(Ceiling + East * 2 + Up, EItemType::SporeBlossom, Up, LookDown);
		const FIntVector Moss = Ceiling + East * 4 - Up;
		PlaceItemAt(Moss, EItemType::PaleHangingMoss, Up * -1, LookUp);
		PlaceItemAt(Moss - Up, EItemType::PaleHangingMoss, Up * -1, LookUp);
		FString Tips = Property(Moss, TEXT("tip")) + Property(Moss - Up, TEXT("tip"));
		ApplyBoneMeal(Moss);
		Tips += TEXT(" ") + Property(Moss, TEXT("tip")) + Property(Moss - Up, TEXT("tip")) + Property(Moss - Up * 2, TEXT("tip"));
		const bool bNoMossFloor = !PlaceItemAt(Ceiling + East * 4 + Up, EItemType::PaleHangingMoss, Up, LookDown);
		// Rusenje: oslonac nestane; svaki blok niza padne tick nakon onoga iznad
		NewDrops();
		SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z, EBlockType::Air);
		const bool bRootsGone = GetBlockTypeAt(Ceiling - Up) == EBlockType::Air;
		SetBlockType(Ceiling.X + 4, Ceiling.Y, Ceiling.Z, EBlockType::Air);
		FString Collapse;
		for (int32 Tick = 0; Tick < 4; Tick++)
		{
			int32 Left = 0;
			for (int32 Index = 0; Index < 3; Index++)
			{
				Left += GetBlockTypeAt(Moss - Up * Index) == EBlockType::PaleHangingMoss ? 1 : 0;
			}
			Collapse += FString::FromInt(Left);
			StepBlockTick();
		}
		const int32 Dropped = NewDrops().Num();
		ClearAll();
		Check(bRoots && bSpore && !bRootsFloor && !bSporeFloor && Tips == TEXT("falsetrue falsefalsetrue") && bNoMossFloor && bRootsGone && Collapse == TEXT("3210")
			&& Dropped == 0,
			FString::Printf(TEXT("visece: korijen %s, cvijet spora %s, na podu %s/%s (ne/ne); vrh mahovine %s (falsetrue falsefalsetrue), mahovina na podu %s (ne); bez oslonca korijen nestao %s, niz mahovine po ticku %s (3210), plijen rukom %d (0)"),
				bRoots ? TEXT("da") : TEXT("NE"), bSpore ? TEXT("da") : TEXT("NE"), bRootsFloor ? TEXT("DA") : TEXT("ne"), bSporeFloor ? TEXT("DA") : TEXT("ne"),
				*Tips, bNoMossFloor ? TEXT("ne") : TEXT("DA"), bRootsGone ? TEXT("da") : TEXT("NE"), *Collapse, Dropped));
	}

	// 10. Cvijet spora: po animateTicku spora koja pada (0.7 bloka iznad dna celije) i 14 spora u zraku u praznim
	//     celijama do 10 blokova oko i 9 ispod; spora koja pada nestane na tlu; spora u zraku zivi 500-1000 tickova
	//     (ParticleLimit 1000). Viseca mahovina pod blijedim hrastom sumi jednom u 500 animateTickova.
	{
		const FIntVector Spore = Base + Up * 8;
		Set(Spore + Up, EBlockType::Stone);
		Set(Spore, EBlockType::SporeBlossom);
		Set(Spore - Up * 3, EBlockType::Stone);
		EnsureParticleComponents();
		for (TArray<FBlockParticle>& List : BlockParticles)
		{
			List.Reset();
		}
		ParticleRandom.Initialize(5);
		const bool bAnimated = AnimateBlock(Spore);
		const int32 Falls = BlockParticles[SporeFallParticleKind].Num();
		const int32 Airs = BlockParticles[SporeAirParticleKind].Num();
		const FVector FallAt = Falls ? BlockParticles[SporeFallParticleKind][0].Position : FVector::ZeroVector;
		const bool bFallInCell = FMath::Abs(FallAt.X - Spore.X) <= 0.5 && FMath::Abs(FallAt.Y - Spore.Y) <= 0.5 && FMath::IsNearlyEqual(FallAt.Z, Spore.Z + 0.2, 1e-3);
		int32 AirLifetimeMin = MAX_int32, AirLifetimeMax = 0;
		for (const FBlockParticle& Particle : BlockParticles[SporeAirParticleKind])
		{
			AirLifetimeMin = FMath::Min(AirLifetimeMin, Particle.Lifetime);
			AirLifetimeMax = FMath::Max(AirLifetimeMax, Particle.Lifetime);
		}
		// Spora koja pada stigne do kamena tri bloka nize i nestane prije kraja trajanja
		int32 Ticks = 0;
		while (BlockParticles[SporeFallParticleKind].Num() > 0 && Ticks < 2000)
		{
			StepBlockParticles();
			Ticks++;
		}
		const int32 Lifetime = Falls ? (int32)(64.f / 0.9f) : 0;
		// Ogranicenje broja spora u zraku
		for (int32 Animate = 0; Animate < 120; Animate++)
		{
			AnimateBlock(Spore);
		}
		const int32 Limited = BlockParticles[SporeAirParticleKind].Num();
		for (TArray<FBlockParticle>& List : BlockParticles)
		{
			List.Reset();
		}
		ClearAll();

		// Zvuk mahovine: pod deblom blijedog hrasta da, pod kamenom ne
		const FIntVector Moss = Base + Up * 8 + East * 6;
		Set(Moss + Up, EBlockType::PaleOakLog);
		Set(Moss, EBlockType::PaleHangingMoss);
		Set(Moss + East * 2 + Up, EBlockType::Stone);
		Set(Moss + East * 2, EBlockType::PaleHangingMoss);
		PaleMossIdleSounds = 0;
		for (int32 Animate = 0; Animate < 20000; Animate++)
		{
			AnimateBlock(Moss);
		}
		const int32 UnderLog = PaleMossIdleSounds;
		PaleMossIdleSounds = 0;
		for (int32 Animate = 0; Animate < 20000; Animate++)
		{
			AnimateBlock(Moss + East * 2);
		}
		const int32 UnderStone = PaleMossIdleSounds;
		ClearAll();
		Check(bAnimated && Falls == 1 && Airs == 14 && bFallInCell && AirLifetimeMin >= 500 && AirLifetimeMax <= 1000 && Ticks > 0 && Ticks < Lifetime
			&& Limited == GSporeAirLimit && FMath::Abs(UnderLog - 40) < 20 && UnderStone == 0,
			FString::Printf(TEXT("spore: padajucih %d (1) na visini %.3f iznad sredista (0.200), u zraku %d (14), trajanje %d-%d (500-1000); padajuca na tlu nakon %d tickova (< %d); spora u zraku nakon 120 animateTickova %d (%d); mahovina pod blijedim hrastom %d od 20000 (40), pod kamenom %d (0)"),
				Falls, FallAt.Z - Spore.Z, Airs, AirLifetimeMin, AirLifetimeMax, Ticks, Lifetime, Limited, GSporeAirLimit, UnderLog, UnderStone));
	}

	NewDrops();
	UE_LOG(LogTemp, Warning, TEXT("[FLATPLANT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}
