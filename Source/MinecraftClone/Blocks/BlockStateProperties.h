#pragma once

#include "CoreMinimal.h"

/**
 * Svojstvo stanja bloka po Minecraftovom Property<T>: ime i popis vrijednosti
 * kojim redom ih vodi Minecraftov enum (ili brojevni raspon). Ruke su globalne
 * konstante u BlockStateProperties; blok iz JSON-a svakom svojstvu pri ucitavanju
 * nade ruku po imenu i vrijednostima (FBlockDefinition::StateProperties), a svojstvo
 * kojem ruke nema je greska pri ucitavanju.
 *
 * Dva Minecraftova svojstva mogu imati isto ime (half: Half i DoubleBlockHalf,
 * north: boolean ograde i WallSide zida); razlikuju se po vrijednostima.
 */
class MINECRAFTCLONE_API FBlockProperty
{
public:
	FBlockProperty(const TCHAR* InName, TArray<FString> InValueNames);
	virtual ~FBlockProperty() = default;

	FBlockProperty(const FBlockProperty&) = delete;
	FBlockProperty& operator=(const FBlockProperty&) = delete;

	const FString& GetName() const { return Name; }
	const TArray<FString>& GetValueNames() const { return ValueNames; }

	/** Indeks vrijednosti po imenu; INDEX_NONE ako je nema */
	int32 IndexOfValueName(const FString& ValueName) const { return ValueNames.IndexOfByKey(ValueName); }

	/** Ruka s imenom Name koja ima sve vrijednosti Values; nullptr ako je nema */
	static const FBlockProperty* Find(const FString& Name, const TArray<FString>& Values);

	/** Sve ruke, redom kako su nastale */
	static const TArray<const FBlockProperty*>& GetAll();

private:
	FString Name;
	TArray<FString> ValueNames;
};

/** Svojstvo s vrijednostima enuma E: vrijednost enuma je indeks u popisu imena (Minecraftov EnumProperty) */
template<typename T>
class TBlockProperty : public FBlockProperty
{
public:
	using ValueType = T;
	TBlockProperty(const TCHAR* InName, TArray<FString> InValueNames) : FBlockProperty(InName, MoveTemp(InValueNames)) {}

	int32 ToIndex(T Value) const { return (int32)Value; }
	T FromIndex(int32 Index) const { return (T)Index; }
};

/** Minecraftov BooleanProperty: false, true */
template<>
class TBlockProperty<bool> : public FBlockProperty
{
public:
	using ValueType = bool;
	explicit TBlockProperty(const TCHAR* InName) : FBlockProperty(InName, { TEXT("false"), TEXT("true") }) {}

	int32 ToIndex(bool Value) const { return Value ? 1 : 0; }
	bool FromIndex(int32 Index) const { return Index == 1; }
};

/** Minecraftov IntegerProperty: Min..Max */
template<>
class TBlockProperty<int32> : public FBlockProperty
{
public:
	using ValueType = int32;
	TBlockProperty(const TCHAR* InName, int32 InMin, int32 InMax);

	int32 GetMin() const { return Min; }
	int32 GetMax() const { return Max; }
	int32 ToIndex(int32 Value) const { return Value >= Min && Value <= Max ? Value - Min : INDEX_NONE; }
	int32 FromIndex(int32 Index) const { return Index + Min; }

private:
	int32 Min;
	int32 Max;
};

/** Minecraftov EnumProperty<Direction>: vrijednost je jedinicni vektor smjera u nasim osima (BlockFacing) */
template<>
class TBlockProperty<FIntVector> : public FBlockProperty
{
public:
	using ValueType = FIntVector;
	explicit TBlockProperty(const TCHAR* InName);

	int32 ToIndex(const FIntVector& Value) const;
	FIntVector FromIndex(int32 Index) const;
};

using FBooleanProperty = TBlockProperty<bool>;
using FIntegerProperty = TBlockProperty<int32>;
using FDirectionProperty = TBlockProperty<FIntVector>;

/** Half: gornja ili donja polovica bloka (stepenice, poklopac) */
enum class EHalf : uint8 { Top, Bottom };

/** DoubleBlockHalf: polovica bloka visokog dva bloka (vrata, dvostruka biljka) */
enum class EDoubleBlockHalf : uint8 { Upper, Lower };

/** SlabType */
enum class ESlabType : uint8 { Top, Bottom, Double };

/** ChestType */
enum class EChestType : uint8 { Single, Left, Right };

/** AttachFace: gumb i poluga */
enum class EAttachFace : uint8 { Floor, Wall, Ceiling };

/** BellAttachType */
enum class EBellAttachType : uint8 { Floor, Ceiling, SingleWall, DoubleWall };

/** Direction.Axis (imena su Minecraftova: y je okomita os) */
enum class EBlockAxis : uint8 { X, Y, Z };

/** WallSide: strana zida i blijedog mahovinastog tepiha */
enum class EWallSide : uint8 { None, Low, Tall };

/** DoorHingeSide */
enum class EDoorHingeSide : uint8 { Left, Right };

/** StairsShape */
enum class EStairsShape : uint8 { Straight, InnerLeft, InnerRight, OuterLeft, OuterRight };

/** BambooLeaves */
enum class EBambooLeaves : uint8 { None, Small, Large };

/** Tilt: nagib velikog kapljicastog lista */
enum class ETilt : uint8 { None, Unstable, Partial, Full };

/** SideChainPart: polica u nizu */
enum class ESideChainPart : uint8 { Unconnected, Right, Center, Left };

/** Poklopac skrinje (nije Minecraftovo svojstvo; podignut dok je actor poklopca u svijetu) */
enum class EChestLid : uint8 { Closed, Open };

/**
 * Ruke svojstava, po Minecraftovom BlockStateProperties. Imena prate Minecraftova
 * (HORIZONTAL_FACING i FACING su ovdje jedno svojstvo Facing: blok ima samo
 * vodoravne vrijednosti ili sve).
 */
namespace BlockStateProperties
{
	extern MINECRAFTCLONE_API const FBooleanProperty Attached;
	extern MINECRAFTCLONE_API const FBooleanProperty Berries;
	extern MINECRAFTCLONE_API const FBooleanProperty Bottom;
	extern MINECRAFTCLONE_API const FBooleanProperty Cracked;
	extern MINECRAFTCLONE_API const FBooleanProperty Hanging;
	extern MINECRAFTCLONE_API const FBooleanProperty HasRecord;
	extern MINECRAFTCLONE_API const FBooleanProperty InWall;
	extern MINECRAFTCLONE_API const FBooleanProperty Lit;
	extern MINECRAFTCLONE_API const FBooleanProperty Open;
	extern MINECRAFTCLONE_API const FBooleanProperty Persistent;
	extern MINECRAFTCLONE_API const FBooleanProperty Powered;
	extern MINECRAFTCLONE_API const FBooleanProperty Shaking;
	extern MINECRAFTCLONE_API const FBooleanProperty Tip;
	extern MINECRAFTCLONE_API const FBooleanProperty Up;
	extern MINECRAFTCLONE_API const FBooleanProperty Down;
	extern MINECRAFTCLONE_API const FBooleanProperty North;
	extern MINECRAFTCLONE_API const FBooleanProperty East;
	extern MINECRAFTCLONE_API const FBooleanProperty South;
	extern MINECRAFTCLONE_API const FBooleanProperty West;

	extern MINECRAFTCLONE_API const FIntegerProperty Age;
	extern MINECRAFTCLONE_API const FIntegerProperty Distance;
	extern MINECRAFTCLONE_API const FIntegerProperty Level;
	extern MINECRAFTCLONE_API const FIntegerProperty Layers;
	extern MINECRAFTCLONE_API const FIntegerProperty Rotation;
	extern MINECRAFTCLONE_API const FIntegerProperty FlowerAmount;
	extern MINECRAFTCLONE_API const FIntegerProperty SegmentAmount;
	extern MINECRAFTCLONE_API const FIntegerProperty Stage;

	extern MINECRAFTCLONE_API const FDirectionProperty Facing;

	extern MINECRAFTCLONE_API const TBlockProperty<EHalf> Half;
	extern MINECRAFTCLONE_API const TBlockProperty<EDoubleBlockHalf> DoubleBlockHalf;
	extern MINECRAFTCLONE_API const TBlockProperty<ESlabType> SlabType;
	extern MINECRAFTCLONE_API const TBlockProperty<EChestType> ChestType;
	extern MINECRAFTCLONE_API const TBlockProperty<EAttachFace> AttachFace;
	extern MINECRAFTCLONE_API const TBlockProperty<EBellAttachType> BellAttachment;
	extern MINECRAFTCLONE_API const TBlockProperty<EBlockAxis> Axis;
	extern MINECRAFTCLONE_API const TBlockProperty<EWallSide> NorthWall;
	extern MINECRAFTCLONE_API const TBlockProperty<EWallSide> EastWall;
	extern MINECRAFTCLONE_API const TBlockProperty<EWallSide> SouthWall;
	extern MINECRAFTCLONE_API const TBlockProperty<EWallSide> WestWall;
	extern MINECRAFTCLONE_API const TBlockProperty<EDoorHingeSide> DoorHinge;
	extern MINECRAFTCLONE_API const TBlockProperty<EStairsShape> StairsShape;
	extern MINECRAFTCLONE_API const TBlockProperty<EBambooLeaves> BambooLeaves;
	extern MINECRAFTCLONE_API const TBlockProperty<ETilt> Tilt;
	extern MINECRAFTCLONE_API const TBlockProperty<ESideChainPart> SideChain;
	extern MINECRAFTCLONE_API const TBlockProperty<EChestLid> ChestLid;

	/** PipeBlock.PROPERTY_BY_DIRECTION: north, east, south, west, up, down po smjeru; nullptr za nulu */
	MINECRAFTCLONE_API const FBooleanProperty* BySide(const FIntVector& Direction);

	/** WallBlock: NORTH_WALL, EAST_WALL, SOUTH_WALL, WEST_WALL po vodoravnom smjeru; nullptr za ostale */
	MINECRAFTCLONE_API const TBlockProperty<EWallSide>* WallBySide(const FIntVector& Direction);

	/** Ime vrijednosti kao u JSON-u i Minecraftu (Property.getName(value)); prazno ako je vrijednost izvan svojstva */
	template<typename T>
	FString GetValueName(const TBlockProperty<T>& Property, const T& Value)
	{
		const int32 Index = Property.ToIndex(Value);
		return Property.GetValueNames().IsValidIndex(Index) ? Property.GetValueNames()[Index] : FString();
	}
}
