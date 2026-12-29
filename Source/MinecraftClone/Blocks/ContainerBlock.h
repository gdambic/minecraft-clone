// Blokovi sa sadrzajem po Minecraftovim AbstractFurnaceBlock, ChestBlock, BarrelBlock, ShelfBlock, DecoratedPotBlock,
// ComposterBlock, FlowerPotBlock i SpawnerBlock (Docs/PLAN_Furnace.md, Docs/PLAN_AllBlocks.md, korak 7): postavljanje,
// stanje po susjedima, tickovi i cestice. Sadrzaj, taljenje, otvaranje i prozori su u VoxelWorld<Blok>.cpp.
// Testovi su Tests/FurnaceTest.cpp, BlastFurnaceTest.cpp, ChestTest.cpp, ShelfTest.cpp, CompostTest.cpp i SpawnerTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** ComposterBlock: puno kompostiste (razina 7) postaje spremno nakon 20 tickova (addItem, onPlace) */
constexpr int32 ComposterReadyTicks = 20;

/** AbstractFurnaceBlock (pec, visoka pec, dimilica): gleda prema igracu; dok gori ispusta dim i plamen */
class FFurnaceBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** ChestBlock: facing prema igracu, type single/left/right po susjednoj skrinji */
class FChestBlock : public FBlockBehavior
{
public:
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** WeatheringCopperChestBlock: oksidira lijeva ili jednostruka polovica dok skrinja nije otvorena; druga je slijedi */
	virtual bool CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** Spajaju li se dvije vrste u dvostruku skrinju: ista vrsta ili dvije bakrene (oznaka copper_chests) */
	static bool CanConnectTo(const IVoxelLevelReader& Level, EBlockType Type, EBlockType Other);

	/** ChestBlock.getConnectedDirection: lijeva polovica ima par u smjeru kazaljke od facing, desna obrnuto */
	static FIntVector GetConnectedDirection(const FBlockDefinition& Def, uint16 State);

	/**
	 * CopperChestBlock: druga polovica dvostruke bakrene skrinje na Pos postane ista vrsta kao ova; sadrzaj ostaje
	 * (shouldChangedStateKeepBlockEntity)
	 */
	static void SyncPartner(IVoxelLevelAccessor& Level, const FIntVector& Pos);

private:
	/** ChestBlock.getStateForPlacement */
	uint16 GetPlacementState(const FBlockPlaceContext& Context) const;

	/** CopperChestBlock.getLeastOxidizedChestOfConnectedBlocks: vrsta nove polovice uz bakrenu skrinju */
	EBlockType ResolveCopperPlacement(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16& InOutState) const;
};

/** BarrelBlock: facing (6 smjerova) suprotno od pogleda */
class FBarrelBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** ShelfBlock: facing prema igracu (struje u igri nema) */
class FShelfBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** DecoratedPotBlock: facing u smjeru pogleda (bez okretanja), cracked = false */
class FDecoratedPotBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** ComposterBlock: razina 7 nakon ComposterReadyTicks postaje 8 */
class FComposterBlock : public FBlockBehavior
{
public:
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
};

/** FlowerPotBlock: oko-cvijet u tegli se otvara i zatvara po dobu dana */
class FFlowerPotBlock : public FBlockBehavior
{
public:
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** SpawnerBlock: sadrzaj (BaseSpawner, s kasnjenjem) nastaje kad se blok postavi */
class FSpawnerBlock : public FBlockBehavior
{
public:
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
};
