#include "GameClockSubsystem.h"
#include "Engine/World.h"
#include "VoxelConstants.h"

namespace
{
	/** Najvise tickova nadoknade u jednom frameu, da zastoj ne izazove lavinu */
	constexpr int32 GMaxTicksPerFrame = 10;
}

UGameClockSubsystem* UGameClockSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	return World ? World->GetSubsystem<UGameClockSubsystem>() : nullptr;
}

bool UGameClockSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UGameClockSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// Prije tickova actora, kao sto je svaki brojac prije radio na pocetku svog Ticka: actori u istom frameu
	// vide stanje novih tickova i udio ticka koji mu odgovara. Delegat dolazi s usporenim vremenom i ne dolazi u pauzi.
	PreActorTickHandle = FWorldDelegates::OnWorldPreActorTick.AddUObject(this, &UGameClockSubsystem::OnPreActorTick);
}

void UGameClockSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldPreActorTick.Remove(PreActorTickHandle);
	for (TArray<TSharedRef<FListener>>& Listeners : Phases)
	{
		Listeners.Reset();
	}
	Super::Deinitialize();
}

void UGameClockSubsystem::Register(EGameTickPhase Phase, const UObject* Owner, TFunction<void()> Step)
{
	check(Phase < EGameTickPhase::Num);
	Phases[(int32)Phase].Add(MakeShared<FListener>(FListener{ Owner, MoveTemp(Step) }));
}

void UGameClockSubsystem::Unregister(const UObject* Owner)
{
	// Samo oznaka: odjava stize i usred faze (strijela se unisti u svom ticku), a popis se cisti nakon faze
	for (TArray<TSharedRef<FListener>>& Listeners : Phases)
	{
		for (const TSharedRef<FListener>& Listener : Listeners)
		{
			if (Listener->Owner == Owner)
			{
				Listener->Owner = nullptr;
				Listener->Step = nullptr;
			}
		}
	}
}

void UGameClockSubsystem::OnPreActorTick(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds)
{
	if (InWorld != GetWorld())
	{
		return;
	}
	Accumulator = FMath::Min(Accumulator + DeltaSeconds, GMaxTicksPerFrame * VoxelConstants::TickSeconds);
	while (Accumulator >= VoxelConstants::TickSeconds)
	{
		Accumulator -= VoxelConstants::TickSeconds;
		StepTick();
	}
}

void UGameClockSubsystem::StepTick()
{
	StepServerTick();
	RunPhase(EGameTickPhase::Client);
}

void UGameClockSubsystem::StepServerTick()
{
	// ServerLevel.tickTime
	GameTime++;
	DayTime++;
	for (int32 Phase = 0; Phase < (int32)EGameTickPhase::Client; Phase++)
	{
		RunPhase((EGameTickPhase)Phase);
	}
}

float UGameClockSubsystem::GetPartialTick() const
{
	return FMath::Clamp(Accumulator / VoxelConstants::TickSeconds, 0.f, 1.f);
}

void UGameClockSubsystem::RunPhase(EGameTickPhase Phase)
{
	TArray<TSharedRef<FListener>>& Listeners = Phases[(int32)Phase];
	// Slusatelj prijavljen usred faze prvi put radi u sljedecem ticku
	const int32 Count = Listeners.Num();
	for (int32 Index = 0; Index < Count; Index++)
	{
		const TSharedRef<FListener> Listener = Listeners[Index];
		if (Listener->Step && Listener->Owner.IsValid())
		{
			Listener->Step();
		}
	}
	Listeners.RemoveAll([](const TSharedRef<FListener>& Listener) { return !Listener->Step || !Listener->Owner.IsValid(); });
}
