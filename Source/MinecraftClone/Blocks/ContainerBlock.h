// Blokovi sa sadrzajem po Minecraftovim AbstractFurnaceBlock, ChestBlock, BarrelBlock, ShelfBlock, DecoratedPotBlock,
// ComposterBlock, FlowerPotBlock, JukeboxBlock i SpawnerBlock (Docs/PLAN_Furnace.md, Docs/PLAN_AllBlocks.md, korak 7):
// postavljanje, stanje po susjedima, tickovi, cestice, desni klik i sadrzaj koji blok stvara (NewBlockEntity). Sadrzaj i
// taljenje su u BlockEntity.cpp, prikaz i prozori u VoxelWorld<Blok>.cpp.
// Testovi su Tests/FurnaceTest.cpp, BlastFurnaceTest.cpp, ChestTest.cpp, ShelfTest.cpp, CompostTest.cpp i SpawnerTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** ComposterBlock: puno kompostiste (razina 7) postaje spremno nakon 20 tickova (addItem, onPlace) */
constexpr int32 ComposterReadyTicks = 20;

/** ComposterBlock.MAX_LEVEL: puno kompostiste ceka ComposterReadyTicks da postane razina 8 */
constexpr int32 ComposterFullLevel = 7;

/** AbstractFurnaceBlock (pec, visoka pec, dimilica): gleda prema igracu; dok gori ispusta dim i plamen */
class FFurnaceBlock : public FBlockBehavior
{
public:
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FFurnaceBlockEntity>(); }
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	/** AbstractFurnaceBlock.useWithoutItem: prozor peci s imenom bloka (container.blast_furnace, container.smoker) */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;
};

/** ChestBlock: facing prema igracu, type single/left/right po susjednoj skrinji */
class FChestBlock : public FBlockBehavior
{
public:
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override;
	virtual TOptional<FBlockCellState> GetBlockForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** WeatheringCopperChestBlock: oksidira lijeva ili jednostruka polovica dok skrinja nije otvorena; druga je slijedi */
	virtual bool CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;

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
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

namespace ContainerBlock
{
	/**
	 * ChestBlock i BarrelBlock.useWithoutItem: prozor spremnika (ChestMenu) nad blokovima iz GetContainerPositions.
	 * Blokirana skrinja ne otvara nista, ali klik je potrosen.
	 */
	bool OpenContainerMenu(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, const FBlockUseContext& Context);
}

/** ShelfBlock: facing prema igracu (struje u igri nema) */
class FShelfBlock : public FBlockBehavior
{
public:
	/** ShelfBlock.useItemOn: bez struje swapSingleItem zamijeni cijelu hrpu iz ruke s poljem pod nisanom */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;

	/**
	 * SelectableSlotContainer.getHitSlot: polje 0-2 pod tockom pogotka HitLocation (blokovi) na stranici s normalom
	 * HitNormal; -1 = nije prednja stranica
	 */
	int32 GetHitSlot(const FIntVector& Pos, uint16 State, const FVector& HitLocation, const FVector& HitNormal) const;
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** DecoratedPotBlock: facing u smjeru pogleda (bez okretanja), cracked = false */
class FDecoratedPotBlock : public FBlockBehavior
{
public:
	/** DecoratedPotBlock.useItemOn: hrpa iz ruke ulazi komad po komad dok je ista i nije puna, inace ljuljanje u stranu */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FDecoratedPotBlockEntity>(); }
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** JukeboxBlock: ploca u jednom polju */
class FJukeboxBlock : public FBlockBehavior
{
public:
	/** JukeboxBlock.useItemOn: ploca iz ruke ide unutra i svira; s plocom unutra klik je izbaci (useWithoutItem) */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FJukeboxBlockEntity>(); }
};

/** ComposterBlock: razina 7 nakon ComposterReadyTicks postaje 8 */
class FComposterBlock : public FBlockBehavior
{
public:
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual void Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;

	/** useItemOn: predmet iz COMPOSTABLES ide u kompostiste dok nije spremno; puno (7) klik potrosi bez predmeta */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;

	/** useWithoutItem: spremno kompostiste daje kostano brasno (extractProduce), inace klik ide dalje */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;

	/** ComposterBlock.addItem: razina raste sa sansom predmeta (prazno kompostiste uvijek); true = razina je porasla */
	static bool AddItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, uint16 State, float Chance);
};

/** FlowerPotBlock: oko-cvijet u tegli se otvara i zatvara po dobu dana */
class FFlowerPotBlock : public FBlockBehavior
{
public:
	virtual void RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** useItemOn: blok predmeta koji ima teglu (POTTED_BY_CONTENT) ide u praznu teglu; puna tegla klik potrosi */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;

	/** useWithoutItem: biljka ide igracu (player.addItem, a ako ne stane player.drop), tegla ostane prazna */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

/** SpawnerBlock: sadrzaj (BaseSpawner, s kasnjenjem) nastaje kad se blok postavi */
class FSpawnerBlock : public FBlockBehavior
{
public:
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FSpawnerBlockEntity>(); }
	virtual void OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
};
