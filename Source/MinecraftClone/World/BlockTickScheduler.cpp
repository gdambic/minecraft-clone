#include "BlockTickScheduler.h"
#include "VoxelChunk.h"

bool FBlockTickScheduler::Schedule(const FIntVector& Pos, EBlockType Type, int64 DueTick)
{
	// LevelTicks: isti blok na istom mjestu ceka najvise jedan tick
	const FKey Key{ Pos, Type };
	if (Keys.Contains(Key))
	{
		return false;
	}
	Keys.Add(Key);

	FTick Tick;
	Tick.Pos = Pos;
	Tick.Type = Type;
	Tick.DueTick = DueTick;
	Tick.Order = NextOrder++;
	Ticks.HeapPush(Tick);
	return true;
}

void FBlockTickScheduler::RunDue(int64 Now, TFunctionRef<bool(const FIntVector&, EBlockType)> Run)
{
	while (Ticks.Num() > 0 && Ticks.HeapTop().DueTick <= Now)
	{
		FTick Tick;
		Ticks.HeapPop(Tick, EAllowShrinking::No);
		Keys.Remove(FKey{ Tick.Pos, Tick.Type });
		if (Run(Tick.Pos, Tick.Type))
		{
			RunCount++;
		}
		else
		{
			SkippedCount++;
		}
	}
}

void FBlockTickScheduler::StashChunk(const FIntPoint& Coord, int64 Now)
{
	// Tickovi chunka koji izlazi iz memorije cekaju s preostalim vremenom, kao sto
	// ih Minecraft sprema uz chunk
	TArray<FTick> Kept;
	TArray<FTick>* Stash = nullptr;
	for (const FTick& Tick : Ticks)
	{
		if (VoxelGrid::GridToChunk(Tick.Pos) != Coord)
		{
			Kept.Add(Tick);
			continue;
		}
		if (!Stash)
		{
			Stash = &Stashed.FindOrAdd(Coord);
		}
		FTick Waiting = Tick;
		Waiting.DueTick = FMath::Max<int64>(Tick.DueTick - Now, 1);   // preostalo tickova
		Stash->Add(Waiting);
		Keys.Remove(FKey{ Tick.Pos, Tick.Type });
	}
	if (Stash)
	{
		Ticks = MoveTemp(Kept);
		Ticks.Heapify();
	}
}

void FBlockTickScheduler::RestoreStashed(TFunctionRef<bool(const FIntPoint&)> IsChunkReady,
	TFunctionRef<void(const FIntVector&, EBlockType, int32)> Reschedule)
{
	for (auto It = Stashed.CreateIterator(); It; ++It)
	{
		if (!IsChunkReady(It.Key()))
		{
			continue;
		}
		const TArray<FTick> Waiting = MoveTemp(It.Value());
		It.RemoveCurrent();
		for (const FTick& Tick : Waiting)
		{
			Reschedule(Tick.Pos, Tick.Type, (int32)Tick.DueTick);
		}
	}
}
