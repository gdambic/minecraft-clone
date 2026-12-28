#include "BlockStateProperties.h"

namespace
{
	TArray<const FBlockProperty*>& AllProperties()
	{
		static TArray<const FBlockProperty*> Properties;
		return Properties;
	}

	TArray<FString> RangeNames(int32 Min, int32 Max)
	{
		TArray<FString> Names;
		for (int32 Value = Min; Value <= Max; ++Value)
		{
			Names.Add(FString::FromInt(Value));
		}
		return Names;
	}

	/** Direction redom Minecraftovog enuma; osi kao u BlockFacing (north = -Y, east = +X) */
	const FIntVector GDirections[] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
}

FBlockProperty::FBlockProperty(const TCHAR* InName, TArray<FString> InValueNames)
	: Name(InName)
	, ValueNames(MoveTemp(InValueNames))
{
	AllProperties().Add(this);
}

const FBlockProperty* FBlockProperty::Find(const FString& Name, const TArray<FString>& Values)
{
	for (const FBlockProperty* Property : AllProperties())
	{
		if (Property->Name != Name)
		{
			continue;
		}
		bool bAll = true;
		for (const FString& Value : Values)
		{
			bAll &= Property->ValueNames.Contains(Value);
		}
		if (bAll)
		{
			return Property;
		}
	}
	return nullptr;
}

const TArray<const FBlockProperty*>& FBlockProperty::GetAll()
{
	return AllProperties();
}

TBlockProperty<int32>::TBlockProperty(const TCHAR* InName, int32 InMin, int32 InMax)
	: FBlockProperty(InName, RangeNames(InMin, InMax))
	, Min(InMin)
	, Max(InMax)
{
}

TBlockProperty<FIntVector>::TBlockProperty(const TCHAR* InName)
	: FBlockProperty(InName, { TEXT("down"), TEXT("up"), TEXT("north"), TEXT("south"), TEXT("west"), TEXT("east") })
{
}

int32 TBlockProperty<FIntVector>::ToIndex(const FIntVector& Value) const
{
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(GDirections); ++Index)
	{
		if (GDirections[Index] == Value)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

FIntVector TBlockProperty<FIntVector>::FromIndex(int32 Index) const
{
	return Index >= 0 && Index < UE_ARRAY_COUNT(GDirections) ? GDirections[Index] : FIntVector::ZeroValue;
}

namespace BlockStateProperties
{
	const FBooleanProperty Attached(TEXT("attached"));
	const FBooleanProperty Berries(TEXT("berries"));
	const FBooleanProperty Bottom(TEXT("bottom"));
	const FBooleanProperty Cracked(TEXT("cracked"));
	const FBooleanProperty Hanging(TEXT("hanging"));
	const FBooleanProperty HasRecord(TEXT("has_record"));
	const FBooleanProperty InWall(TEXT("in_wall"));
	const FBooleanProperty Lit(TEXT("lit"));
	const FBooleanProperty Open(TEXT("open"));
	const FBooleanProperty Persistent(TEXT("persistent"));
	const FBooleanProperty Powered(TEXT("powered"));
	const FBooleanProperty Shaking(TEXT("shaking"));
	const FBooleanProperty Tip(TEXT("tip"));
	const FBooleanProperty Up(TEXT("up"));
	const FBooleanProperty Down(TEXT("down"));
	const FBooleanProperty North(TEXT("north"));
	const FBooleanProperty East(TEXT("east"));
	const FBooleanProperty South(TEXT("south"));
	const FBooleanProperty West(TEXT("west"));

	const FIntegerProperty Age(TEXT("age"), 0, 25);
	const FIntegerProperty Distance(TEXT("distance"), 0, 7);
	const FIntegerProperty Level(TEXT("level"), 0, 8);
	const FIntegerProperty Layers(TEXT("layers"), 1, 8);
	const FIntegerProperty Rotation(TEXT("rotation"), 0, 15);
	const FIntegerProperty FlowerAmount(TEXT("flower_amount"), 1, 4);
	const FIntegerProperty SegmentAmount(TEXT("segment_amount"), 1, 4);
	const FIntegerProperty Stage(TEXT("stage"), 0, 1);

	const FDirectionProperty Facing(TEXT("facing"));

	const TBlockProperty<EHalf> Half(TEXT("half"), { TEXT("top"), TEXT("bottom") });
	const TBlockProperty<EDoubleBlockHalf> DoubleBlockHalf(TEXT("half"), { TEXT("upper"), TEXT("lower") });
	const TBlockProperty<ESlabType> SlabType(TEXT("type"), { TEXT("top"), TEXT("bottom"), TEXT("double") });
	const TBlockProperty<EChestType> ChestType(TEXT("type"), { TEXT("single"), TEXT("left"), TEXT("right") });
	const TBlockProperty<EAttachFace> AttachFace(TEXT("face"), { TEXT("floor"), TEXT("wall"), TEXT("ceiling") });
	const TBlockProperty<EBellAttachType> BellAttachment(TEXT("attachment"), { TEXT("floor"), TEXT("ceiling"), TEXT("single_wall"), TEXT("double_wall") });
	const TBlockProperty<EBlockAxis> Axis(TEXT("axis"), { TEXT("x"), TEXT("y"), TEXT("z") });
	const TBlockProperty<EWallSide> NorthWall(TEXT("north"), { TEXT("none"), TEXT("low"), TEXT("tall") });
	const TBlockProperty<EWallSide> EastWall(TEXT("east"), { TEXT("none"), TEXT("low"), TEXT("tall") });
	const TBlockProperty<EWallSide> SouthWall(TEXT("south"), { TEXT("none"), TEXT("low"), TEXT("tall") });
	const TBlockProperty<EWallSide> WestWall(TEXT("west"), { TEXT("none"), TEXT("low"), TEXT("tall") });
	const TBlockProperty<EDoorHingeSide> DoorHinge(TEXT("hinge"), { TEXT("left"), TEXT("right") });
	const TBlockProperty<EStairsShape> StairsShape(TEXT("shape"), { TEXT("straight"), TEXT("inner_left"), TEXT("inner_right"), TEXT("outer_left"), TEXT("outer_right") });
	const TBlockProperty<EBambooLeaves> BambooLeaves(TEXT("leaves"), { TEXT("none"), TEXT("small"), TEXT("large") });
	const TBlockProperty<ETilt> Tilt(TEXT("tilt"), { TEXT("none"), TEXT("unstable"), TEXT("partial"), TEXT("full") });
	const TBlockProperty<ESideChainPart> SideChain(TEXT("side_chain"), { TEXT("unconnected"), TEXT("right"), TEXT("center"), TEXT("left") });
	const TBlockProperty<EChestLid> ChestLid(TEXT("lid"), { TEXT("closed"), TEXT("open") });

	const FBooleanProperty* BySide(const FIntVector& Direction)
	{
		if (Direction == FIntVector(0, -1, 0)) { return &North; }
		if (Direction == FIntVector(1, 0, 0)) { return &East; }
		if (Direction == FIntVector(0, 1, 0)) { return &South; }
		if (Direction == FIntVector(-1, 0, 0)) { return &West; }
		if (Direction == FIntVector(0, 0, 1)) { return &Up; }
		if (Direction == FIntVector(0, 0, -1)) { return &Down; }
		return nullptr;
	}

	const TBlockProperty<EWallSide>* WallBySide(const FIntVector& Direction)
	{
		if (Direction == FIntVector(0, -1, 0)) { return &NorthWall; }
		if (Direction == FIntVector(1, 0, 0)) { return &EastWall; }
		if (Direction == FIntVector(0, 1, 0)) { return &SouthWall; }
		if (Direction == FIntVector(-1, 0, 0)) { return &WestWall; }
		return nullptr;
	}
}
