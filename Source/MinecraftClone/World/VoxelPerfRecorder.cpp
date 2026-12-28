#include "VoxelPerfRecorder.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformMemory.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "RenderCore.h"
#include "RHI.h"
#include "RHIStats.h"
#include "UObject/UObjectGlobals.h"
#include "MinecraftClone.h"

static TAutoConsoleVariable<int32> CVarPerfRecord(
	TEXT("voxel.perf.record"),
	1,
	TEXT("Snimka performansi igre (1 = snima, 0 = ne). Vrijedi od sljedeceg pokretanja igre; zapis u Saved/PerfSessions."));

bool FPerfRecorder::IsEnabled()
{
	return CVarPerfRecord.GetValueOnGameThread() != 0 && FApp::CanEverRender();
}

void FPerfRecorder::Start()
{
	bRecording = true;
	StartSeconds = FPlatformTime::Seconds();
	StartDate = FDateTime::Now();
	Frames.Reset();
	Frames.Reserve(60 * 60 * 30);   // pola sata na 60 FPS bez realokacije
	Events.Reset();
	Pending = FPerfFrameSample();
	PreGcHandle = FCoreUObjectDelegates::GetPreGarbageCollectDelegate().AddRaw(this, &FPerfRecorder::OnPreGarbageCollect);
	PostGcHandle = FCoreUObjectDelegates::GetPostGarbageCollect().AddRaw(this, &FPerfRecorder::OnPostGarbageCollect);
	AddEvent(TEXT("start"), FString::Printf(TEXT("%s"), *StartDate.ToString()));
}

void FPerfRecorder::Stop()
{
	if (!bRecording)
	{
		return;
	}
	FCoreUObjectDelegates::GetPreGarbageCollectDelegate().Remove(PreGcHandle);
	FCoreUObjectDelegates::GetPostGarbageCollect().Remove(PostGcHandle);
	bRecording = false;
}

void FPerfRecorder::OnPreGarbageCollect()
{
	GcStartSeconds = FPlatformTime::Seconds();
}

void FPerfRecorder::OnPostGarbageCollect()
{
	AddEvent(TEXT("gc"), FString::Printf(TEXT("%.2f ms"), (FPlatformTime::Seconds() - GcStartSeconds) * 1000.0));
}

void FPerfRecorder::Commit(float DeltaSeconds)
{
	if (!bRecording)
	{
		return;
	}
	// Vremena threadova i GPU-a su iz prethodnog dovrsenog framea (engine ih tako izlaze)
	Pending.Time = Now();
	Pending.DeltaMs = DeltaSeconds * 1000.f;
	Pending.GameMs = (float)FPlatformTime::ToMilliseconds(GGameThreadTime);
	Pending.RenderMs = (float)FPlatformTime::ToMilliseconds(GRenderThreadTime);
	Pending.RhiMs = (float)FPlatformTime::ToMilliseconds(GRHIThreadTime);
	Pending.GpuMs = (float)FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0));
	Pending.DrawCalls = GNumDrawCallsRHI[0];
	Pending.Primitives = GNumPrimitivesDrawnRHI[0];
	if (Frames.IsEmpty() || Frames.Num() % 60 == 0)
	{
		Pending.MemoryMB = (float)(FPlatformMemory::GetStats().UsedPhysical / (1024.0 * 1024.0));
	}
	else
	{
		Pending.MemoryMB = Frames.Last().MemoryMB;
	}
	Frames.Add(Pending);

	// Sljedeci uzorak nasljeduje rijetko mjerene vrijednosti
	const FPerfFrameSample Last = Pending;
	Pending = FPerfFrameSample();
	Pending.Instances = Last.Instances;
	Pending.Creatures = Last.Creatures;
	Pending.Drops = Last.Drops;
}

void FPerfRecorder::AddEvent(const TCHAR* Kind, const FString& Detail)
{
	if (bRecording)
	{
		Events.Add({ Now(), Kind, Detail });
	}
}

FString FPerfRecorder::Save() const
{
	const FString Dir = FPaths::ProjectSavedDir() / TEXT("PerfSessions");
	const FString Base = Dir / StartDate.ToString(TEXT("%Y-%m-%d_%H-%M-%S"));

	const TCHAR* Header = TEXT("time,delta_ms,game_ms,render_ms,rhi_ms,gpu_ms,draw_calls,primitives,x,y,z,yaw,pitch,speed,")
		TEXT("flying,falling,swimming,underwater,mining,world_tick_ms,visuals_ms,streaming_ms,block_ticks_ms,light_ms,")
		TEXT("particles_ms,water_ms,chunks_applied,deep_built,chunks_loaded,chunks_generating,chunks_awaiting_visuals,")
		TEXT("instances,creatures,drops,memory_mb\n");
	FString Text;
	Text.Reserve(Frames.Num() * 200);
	Text += Header;
	for (const FPerfFrameSample& F : Frames)
	{
		const auto Flag = [&F](EPerfFlag Bit) { return (F.Flags & (uint8)Bit) ? 1 : 0; };
		Text += FString::Printf(TEXT("%.3f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%.1f,%.1f,%.1f,%.0f,%.0f,%.0f,%d,%d,%d,%d,%d,")
			TEXT("%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%.2f,%d,%d,%d,%d,%d,%d,%d,%d,%.0f\n"),
			F.Time, F.DeltaMs, F.GameMs, F.RenderMs, F.RhiMs, F.GpuMs, F.DrawCalls, F.Primitives,
			F.Position.X, F.Position.Y, F.Position.Z, F.Yaw, F.Pitch, F.Speed,
			Flag(EPerfFlag::Flying), Flag(EPerfFlag::Falling), Flag(EPerfFlag::Swimming), Flag(EPerfFlag::CameraUnderwater),
			Flag(EPerfFlag::Mining), F.WorldTickMs, F.VisualsMs, F.StreamingMs, F.BlockTicksMs, F.LightMs, F.ParticlesMs, F.WaterMs,
			F.ChunksApplied, F.DeepSectionsBuilt, F.ChunksLoaded, F.ChunksGenerating, F.ChunksAwaitingVisuals,
			F.Instances, F.Creatures, F.Drops, F.MemoryMB);
	}
	FFileHelper::SaveStringToFile(Text, *(Base + TEXT("_frames.csv")));

	FString EventText = TEXT("time,kind,detail\n");
	for (const FPerfEvent& Event : Events)
	{
		EventText += FString::Printf(TEXT("%.3f,%s,\"%s\"\n"), Event.Time, *Event.Kind, *Event.Detail.Replace(TEXT("\""), TEXT("'")));
	}
	FFileHelper::SaveStringToFile(EventText, *(Base + TEXT("_events.csv")));
	UE_LOG(LogVoxelWorld, Log, TEXT("[PERFREC] snimka spremljena: %s_frames.csv (%d frameova, %d dogadaja)"), *Base, Frames.Num(), Events.Num());
	return Base + TEXT("_frames.csv");
}
