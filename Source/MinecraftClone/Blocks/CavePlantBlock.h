// Biljke koje rastu bez neba (Docs/PLAN_AllBlocks.md, korak 6, dio 6f), prepisano iz bytecodea 1.21.11: kakao
// (CocoaBlock), spiljske vrijeze (CaveVinesBlock i CaveVinesPlantBlock, s GrowingPlantHeadBlock i
// GrowingPlantBodyBlock), bambus i mladica (BambooStalkBlock, BambooSaplingBlock) te veliki kapljicasti list i
// stabljika (BigDripleafBlock, BigDripleafStemBlock). Kostano brasno na njima je u VoxelWorldCavePlants.cpp.
// Test je Tests/CavePlantTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** CocoaBlock: na deblu prasume u smjeru facing; age 0-2 raste nasumicnim tickom */
class FCocoaBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** CaveVines: zajednicko vrhu i tijelu spiljske vrijeze (oslonac, branje bobica, rusenje tickom) */
class FCaveVinesBase : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool BreaksOnScheduledTick() const override { return true; }
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** CaveVines.use: s bobicama plijen tablice harvest/cave_vine, zvuk branja i berries=false; bez bobica klik ide dalje */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

/** CaveVinesBlock (vrh): raste prema dolje, bobice svijetle */
class FCaveVinesBlock : public FCaveVinesBase
{
public:
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** CaveVinesPlantBlock (tijelo): bez vrijeze ispod sebe postaje vrh */
class FCaveVinesPlantBlock : public FCaveVinesBase
{
public:
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/**
 * BambooStalkBlock: stabljika na oznaci bamboo_plantable_on; age, leaves i stage. Raste samo brasnom: nasumicni rast
 * bambusa, mladice i sadnica trazi svjetlo neba, kojeg igra nema (odluka 5 plana svih blokova)
 */
class FBambooStalkBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool BreaksOnScheduledTick() const override { return true; }
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
};

/** BambooSaplingBlock: mladica; postaje bambus kad je iznad bambus */
class FBambooSaplingBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** BigDripleafBlock: list na stabljici; nagne se (tilt) kad lik stane na njega */
class FBigDripleafBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** BigDripleafBlock.tick (bez redstonea): unstable -> partial -> full uz zvuk naginjanja, full -> none */
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** BigDripleafBlock.setTiltAndScheduleTick: nagib, zvuk ako ga ima, tick za sljedeci nagib */
	void SetTilt(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, ETilt Tilt, const TCHAR* Sound) const;
};

/** BigDripleafStemBlock: stabljika izmedu podloge i lista */
class FBigDripleafStemBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool BreaksOnScheduledTick() const override { return true; }
	virtual void OnNeighborChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FIntVector& From) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
};
