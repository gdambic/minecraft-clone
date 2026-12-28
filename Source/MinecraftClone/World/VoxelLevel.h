// Sucelja svijeta po Minecraftovim LevelReader i LevelAccessor (Docs/PLAN_Refactoring.md, korak 5). Ponasanja
// blokova i predmeta ovise o njima, ne o AVoxelWorld i njegovom cijelom javnom API-ju. Implementira ih AVoxelWorld,
// a dohvaca UVoxelWorldSubsystem::GetLevel.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemType.h"

struct FBlockEntity;

/** Citanje svijeta (LevelReader): vrsta, stanje i svjetlo celije */
class IVoxelLevelReader
{
public:
	virtual ~IVoxelLevelReader() = default;

	/** Vrsta bloka; Air ako chunk nije ucitan ili je celija prazna */
	virtual EBlockType GetBlockTypeAt(FIntVector GridPosition) const = 0;

	/** Indeks stanja unutar vrste bloka; 0 ako chunk nije ucitan ili blok nema svojstava */
	virtual uint16 GetBlockStateAt(FIntVector GridPosition) const = 0;

	/** Razina svjetla blokova u celiji, 0..15 */
	virtual int32 GetBlockLightAt(FIntVector GridPosition) const = 0;

	/** Z najviseg cvrstog generiranog bloka stupca (X,Y) */
	virtual int32 GetGroundHeightAt(int32 X, int32 Y) const = 0;
};

/** Pisanje svijeta (LevelAccessor): promjena bloka i stanja, odgodeni tick, sadrzaj bloka */
class IVoxelLevelAccessor : public IVoxelLevelReader
{
public:
	/** Postavi vrstu i stanje celije bez provjere oslonca */
	virtual void SetBlockType(int32 X, int32 Y, int32 Z, EBlockType NewType, uint16 NewState = 0) = 0;

	/** Postavi blok ako je celija slobodna, chunk ucitan i blok tu moze opstati */
	virtual bool PlaceBlockAt(FIntVector GridPosition, EBlockType Type, uint16 State = 0) = 0;

	/** Promijeni stanje postojeceg bloka; false ako se nista nije promijenilo */
	virtual bool SetBlockStateAt(FIntVector GridPosition, uint16 NewState) = 0;

	/** Unisti blok; ispadne plijen za predmet Tool ako je bDropItems */
	virtual void DestroyBlockAt(FIntVector Pos, bool bDropItems = true, EItemType Tool = EItemType::None, bool bByEntity = false) = 0;

	/** Odgodeni tick bloka za DelayTicks tickova */
	virtual void ScheduleBlockTick(const FIntVector& Pos, int32 DelayTicks) = 0;

	/** Sadrzaj bloka (BlockEntity); nullptr ako ga vrsta nema ili chunk nije ucitan */
	virtual FBlockEntity* GetBlockEntity(FIntVector GridPosition, bool bCreate = true) = 0;
};
