// Plosnate biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6e), prepisano iz bytecodea 1.21.11: latice i divlje cvijece
// (FlowerBedBlock), lisce na tlu (LeafLitterBlock), svjetlucavi lisaj (MultifaceBlock, MultifaceSpreader), povijusa
// (VineBlock) i blijedi mahovinasti tepih (MossyCarpetBlock). Test je Tests/FlatPlantTest.cpp.

#pragma once

#include "VegetationBlock.h"

/** SegmentableBlock: do cetiri komada koje dodaje isti predmet; komad gleda prema igracu */
namespace SegmentableBlock
{
	bool CanBeReplaced(const FBlockDefinition& Def, uint16 State, EItemType Item, bool bSecondaryUse);
	TOptional<uint16> GetStateForPlacement(const FBlockDefinition& Def, const FBlockPlaceContext& Context);
}

/** FlowerBedBlock (latice, divlje cvijece): do cetiri komada (flower_amount); stoji kao biljka */
class FFlowerBedBlock : public FPlantBlock
{
public:
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** LeafLitterBlock: do cetiri komada (segment_amount) na cvrstoj gornjoj stranici bloka ispod */
class FLeafLitterBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** MultifaceBlock (svjetlucavi lisaj): stranice down ... east na punim stranicama susjeda */
class FMultifaceBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** MultifaceBlock.canAttachTo: puna stranica susjeda u smjeru Direction (oslonac ili kolizija) */
	static bool CanAttachTo(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction);

	/**
	 * MultifaceSpreader.getSpreadFromFaceTowardDirection: celija i stranica (indeks po Direction.values()) u koju se
	 * stranica StartFace siri u smjeru SpreadFace; false kad nema mjesta
	 */
	bool GetSpreadTarget(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State, int32 StartFace, int32 SpreadFace,
		FIntVector& OutPos, int32& OutFace) const;

	/** MultifaceSpreader.spreadFromRandomFaceTowardRandomDirection (kostano brasno); true kad se prosirio */
	bool SpreadRandomly(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const;
};

/** VineBlock: stranice up i vodoravne na susjedu ili povijusi iznad; penjalica, siri se nasumicnim tickom */
class FVineBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

private:
	/** VineBlock.canSupportAtFace */
	static bool CanSupportAtFace(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction);

	/** VineBlock.getUpdatedState */
	uint16 GetUpdatedState(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const;
};

/** MossyCarpetBlock (blijedi mahovinasti tepih): bottom i stranice none/low/tall po susjedima */
class FMossyCarpetBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/**
	 * MossyCarpetBlock.getUpdatedState: stranice po punim stranicama susjeda; bCreateSides = nove stranice nastaju
	 * (postavljanje), inace postojece samo ostaju ili nestaju
	 */
	uint16 GetUpdatedState(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State, bool bCreateSides) const;

	/**
	 * MossyCarpetBlock.createTopperWithSideChance: stanje tepiha bez dna iznad Pos, svaka stranica ostaje uz KeepSide;
	 * prazno kad iznad nema mjesta ili se nista ne bi promijenilo
	 */
	TOptional<uint16> GetTopper(const IVoxelLevelReader& Level, const FIntVector& Pos, TFunctionRef<bool()> KeepSide) const;

	/** Ima li tepih dno ili ijednu stranicu */
	bool HasAnyFace(uint16 State) const;
};
