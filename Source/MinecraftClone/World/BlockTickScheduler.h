// Odgodeni tickovi blokova po Minecraftovom LevelTicks (Docs/PLAN_AllBlocks.md korak 2, Docs/PLAN_Refactoring.md
// korak 12): red po roku i redoslijedu zahtjeva, najvise jedan tick po bloku i mjestu, a tickovi chunka koji izade iz
// memorije cekaju njegov povratak s preostalim vremenom. Sto tick radi odlucuje svijet (ServerLevel.tickBlock).

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"

class MINECRAFTCLONE_API FBlockTickScheduler
{
public:
	/** Zakazi tick bloka Type na Pos za tick igre DueTick; false ako isti blok na istom mjestu vec ceka */
	bool Schedule(const FIntVector& Pos, EBlockType Type, int64 DueTick);

	bool IsScheduled(const FIntVector& Pos, EBlockType Type) const { return Keys.Contains(FKey{ Pos, Type }); }

	/** Broj tickova koji cekaju u ucitanim chunkovima */
	int32 Num() const { return Ticks.Num(); }

	/**
	 * Izvrsi tickove dospjele do Now redom kojim su zatrazeni; tick zatrazen tijekom izvrsavanja dospijeva najranije
	 * u sljedecem ticku. Run vraca je li se tick izvrsio (blok je jos iste vrste).
	 */
	void RunDue(int64 Now, TFunctionRef<bool(const FIntVector&, EBlockType)> Run);

	/** Tickovi chunka Coord izlaze iz reda i cekaju s preostalim vremenom */
	void StashChunk(const FIntPoint& Coord, int64 Now);

	/** Ceka li chunk tickove */
	bool HasStashed(const FIntPoint& Coord) const { return Stashed.Contains(Coord); }

	/** Za svaki chunk koji je opet spreman vrati njegove tickove: Reschedule(polozaj, vrsta, preostalo tickova) */
	void RestoreStashed(TFunctionRef<bool(const FIntPoint&)> IsChunkReady,
		TFunctionRef<void(const FIntVector&, EBlockType, int32)> Reschedule);

	/** Brojaci za voxel.ticktest */
	int64 GetRunCount() const { return RunCount; }
	int64 GetSkippedCount() const { return SkippedCount; }

private:
	struct FTick
	{
		FIntVector Pos = FIntVector::ZeroValue;
		EBlockType Type = EBlockType::Air;
		int64 DueTick = 0;
		int64 Order = 0;

		/** Prvo raniji rok, pa redoslijed kojim su zatrazeni */
		bool operator<(const FTick& Other) const
		{
			return DueTick != Other.DueTick ? DueTick < Other.DueTick : Order < Other.Order;
		}
	};

	struct FKey
	{
		FIntVector Pos;
		EBlockType Type;

		bool operator==(const FKey& Other) const { return Pos == Other.Pos && Type == Other.Type; }
		friend uint32 GetTypeHash(const FKey& Key) { return HashCombine(GetTypeHash(Key.Pos), (uint32)Key.Type); }
	};

	/** Hrpa po roku */
	TArray<FTick> Ticks;
	TSet<FKey> Keys;
	int64 NextOrder = 0;

	/** Tickovi neucitanih chunkova; DueTick je ovdje preostali broj tickova */
	TMap<FIntPoint, TArray<FTick>> Stashed;

	int64 RunCount = 0;
	int64 SkippedCount = 0;
};
