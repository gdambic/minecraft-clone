// Jedan sat igre (Docs/PLAN_Refactoring.md, korak 6): broji Minecraftove tickove od 1/20 s i u svakom ticku pokrece
// faze redom kao ServerLevel.tick u 1.21.11, pa tick klijenta. Vrijeme igre (getGameTime) i doba dana (getDayTime) su
// njegovi. Klase s radom po ticku prijave se u svoju fazu; prikaz izmedu tickova cita GetPartialTick.

#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "GameClockSubsystem.generated.h"

/** Faze jednog ticka, redom kojim se pokrecu */
enum class EGameTickPhase : uint8
{
	/** LevelTicks: odgodeni tickovi blokova */
	ScheduledBlockTicks,
	/** tickChunk: nasumicni tickovi blokova */
	RandomTicks,
	/** Entity.tick: stvorenja, projektili, blokovi koji padaju, koristenje predmeta */
	Entities,
	/** tickBlockEntities: sadrzaj blokova (pec, stvaratelj, gramofon, poklopci, zvona) */
	BlockEntities,
	/** Minecraft.tick klijenta: cestice, natpisi i prozori */
	Client,

	Num
};

UCLASS()
class MINECRAFTCLONE_API UGameClockSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Sat mape u kojoj je WorldContext; nullptr izvan igre */
	static UGameClockSubsystem* Get(const UObject* WorldContext);

	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Step se zove jednom u svakom ticku u fazi Phase, redom prijave, dok se Owner ne odjavi ili ne nestane */
	void Register(EGameTickPhase Phase, const UObject* Owner, TFunction<void()> Step);
	void Unregister(const UObject* Owner);

	/** Jedan tick: vrijeme, pa sve faze posluzitelja, pa klijent */
	void StepTick();
	/** Jedan tick bez faze klijenta; testovi njime pomicu svijet za tocan broj tickova */
	void StepServerTick();

	/** Level.getGameTime: tickova od pocetka igre */
	int64 GetGameTime() const { return GameTime; }
	/** Level.getDayTime: raste s vremenom igre, komanda voxel.time ga postavlja */
	int64 GetDayTime() const { return DayTime; }
	void SetDayTime(int64 InDayTime) { DayTime = InDayTime; }

	/** Udio ticka koji je protekao od zadnjeg (0..1), za prikaz izmedu tickova */
	float GetPartialTick() const;

private:
	struct FListener
	{
		TWeakObjectPtr<const UObject> Owner;
		TFunction<void()> Step;
	};

	void OnPreActorTick(UWorld* InWorld, ELevelTick TickType, float DeltaSeconds);
	void RunPhase(EGameTickPhase Phase);

	/** Popis po fazi; dijeljeni pokazivac drzi slusatelja zivim dok se zove, i kad se popis promijeni */
	TArray<TSharedRef<FListener>> Phases[(int32)EGameTickPhase::Num];

	FDelegateHandle PreActorTickHandle;
	float Accumulator = 0.f;
	int64 GameTime = 0;
	int64 DayTime = 0;
};
