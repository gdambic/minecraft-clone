#pragma once

#include "CoreMinimal.h"

/**
 * Snimka igre za analizu pada FPS-a (Docs/PLAN_PerfRecorder.md): jedan uzorak po frameu i dogadaji,
 * sve u memoriji dok igra traje; na disk (Saved/PerfSessions) tek na kraju igre ili na voxel.perf.save.
 */
struct FPerfFrameSample
{
	float Time = 0.f;          // s od pocetka snimke
	float DeltaMs = 0.f;       // trajanje framea
	float GameMs = 0.f;        // game thread prethodnog framea (GGameThreadTime)
	float RenderMs = 0.f;      // render thread (GRenderThreadTime)
	float RhiMs = 0.f;         // RHI thread (GRHIThreadTime)
	float GpuMs = 0.f;         // GPU (RHIGetGPUFrameCycles)
	int32 DrawCalls = 0;
	int32 Primitives = 0;

	FVector3f Position = FVector3f::ZeroVector;   // igrac u blokovima (grid)
	float Yaw = 0.f;
	float Pitch = 0.f;
	float Speed = 0.f;         // UU/s
	uint8 Flags = 0;           // EPerfFlag

	// AVoxelWorld::Tick po dijelovima (ms) i streaming (timer)
	float WorldTickMs = 0.f;
	float VisualsMs = 0.f;
	float StreamingMs = 0.f;
	float BlockTicksMs = 0.f;
	float LightMs = 0.f;
	float ParticlesMs = 0.f;
	float WaterMs = 0.f;

	uint16 ChunksApplied = 0;      // vizuali chunkova izgradeni u ovom frameu
	uint16 DeepSectionsBuilt = 0;  // odsjecci podzemlja izgradeni u ovom frameu
	uint16 ChunksLoaded = 0;
	uint16 ChunksGenerating = 0;
	uint16 ChunksAwaitingVisuals = 0;

	// Rjede (jednom u sekundi), inace vrijednost iz zadnjeg mjerenja
	int32 Instances = 0;
	uint16 Creatures = 0;
	uint16 Drops = 0;
	float MemoryMB = 0.f;
};

enum class EPerfFlag : uint8
{
	Flying = 1 << 0,
	Falling = 1 << 1,
	Swimming = 1 << 2,
	CameraUnderwater = 1 << 3,
	Mining = 1 << 4,
};

struct FPerfEvent
{
	float Time = 0.f;
	FString Kind;
	FString Detail;
};

/** Mjeri trajanje bloka i dodaje ga u Target (ms) - za dijelove koji imaju vise izlaza */
struct FScopedPerfMs
{
	explicit FScopedPerfMs(float& InTarget) : Target(InTarget), Start(FPlatformTime::Seconds()) {}
	~FScopedPerfMs() { Target += (float)((FPlatformTime::Seconds() - Start) * 1000.0); }

	float& Target;
	double Start;
};

class MINECRAFTCLONE_API FPerfRecorder
{
public:
	/** Snima li se: voxel.perf.record (1) i igra koja se renderira (headless testovi se ne snimaju) */
	static bool IsEnabled();

	void Start();
	bool IsRecording() const { return bRecording; }
	float Now() const { return (float)(FPlatformTime::Seconds() - StartSeconds); }

	/** Uzorak koji se puni tijekom framea; Commit ga doda u snimku i otvori sljedeci */
	FPerfFrameSample& Current() { return Pending; }
	void Commit(float DeltaSeconds);

	void AddEvent(const TCHAR* Kind, const FString& Detail);

	/** Zapisi snimku u Saved/PerfSessions/<vrijeme>_frames.csv i _events.csv; vraca putanju framesa */
	FString Save() const;

	void Stop();

	const TArray<FPerfFrameSample>& GetFrames() const { return Frames; }

private:
	void OnPreGarbageCollect();
	void OnPostGarbageCollect();

	bool bRecording = false;
	double StartSeconds = 0.0;
	double GcStartSeconds = 0.0;
	FDateTime StartDate;
	FPerfFrameSample Pending;
	TArray<FPerfFrameSample> Frames;
	TArray<FPerfEvent> Events;
	FDelegateHandle PreGcHandle;
	FDelegateHandle PostGcHandle;
};
