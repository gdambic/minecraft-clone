// Vrata Stargatea (Docs/PLAN_Stargate.md): uspravan prsten 5x5 od Stargateuma s praznim otvorom 3x3. Svijet javlja
// svaku promjenu bloka (NotifyNeighborsChanged), komponenta prepozna prsten kad je postavljen zadnji blok i ugasi vrata
// kad se prsten slomi ili se u otvor postavi blok. Svaki frame prati igraca: kad mu srediste prijede ravninu otvora,
// putni subsystem otvara svijet iz StargateDestination. Prikaz (chevroni, kawoosh, horizont) je AStargateEffectActor
// po vratima; kroz vrata se prolazi tek kad je horizont ustaljen.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "StargateComponent.generated.h"

class AVoxelWorld;
class AStargateEffectActor;

/** Aktivna vrata: srediste otvora i os okomita na ravninu prstena */
struct FStargate
{
	/** Srediste otvora 3x3 */
	FIntVector Center = FIntVector::ZeroValue;

	/** Smjer kroz otvor: (1,0,0) ili (0,1,0); prsten lezi u ravnini okomitoj na njega */
	FIntVector Normal = FIntVector(1, 0, 0);

	/** Dolazna vrata (nastala pri dolasku kroz vrata): prolazak kroz njih ne vodi nikamo dok povratak ne postoji */
	bool bArrival = false;

	/** Prikaz vrata: chevroni, kawoosh i horizont */
	TWeakObjectPtr<AStargateEffectActor> Effects;

	/** Vodoravni smjer uz prsten */
	FIntVector GetLateral() const { return FIntVector(Normal.Y, Normal.X, 0); }

	/** Je li horizont ustaljen (kroz vrata se moze proci) */
	bool IsOpen() const;
};

UCLASS()
class MINECRAFTCLONE_API UStargateComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UStargateComponent();

	/** Polumjer prstena: obod je 5x5, otvor 3x3 */
	static constexpr int32 RingRadius = 2;

	/**
	 * Blok na Pos se promijenio. Stargateum na Pos moze zatvoriti prsten (vrata se aktiviraju); promjena unutar prstena
	 * aktivnih vrata ih ugasi ako prsten vise ne vrijedi
	 */
	void OnBlockChanged(const FIntVector& Pos);

	/** Svaki frame: vrijeme prikaza vrata i je li igrac prosao kroz otvor otvorenih vrata */
	void UpdateFrame(float DeltaSeconds);

	/** Je li prsten sa sredistem Center i osi Normal potpun: 16 blokova oboda je Stargateum, a otvor 3x3 zrak */
	bool IsRing(const FIntVector& Center, const FIntVector& Normal) const;

	const TArray<FStargate>& GetGates() const { return Gates; }

	/** Aktivna vrata sa sredistem Center; nullptr ako ih nema */
	const FStargate* FindGate(const FIntVector& Center) const;

	/**
	 * Dolazna vrata na stupcu Column (Docs/PLAN_Stargate.md): prsten u nasumicnoj osi, donji red umjesto gornjeg bloka
	 * tla pa je otvor u razini tla, teren uklonjen iz otvora i dva bloka ispred i iza. Vrata su aktivna i oznacena kao
	 * dolazna. false = chunk nije ucitan ili prsten nije nastao
	 */
	bool BuildArrivalGate(const FIntPoint& Column);

	/** Celija ispred dolaznih vrata na kojoj se igrac pojavljuje i smjer u kojem gleda (od vrata); false = nema ih */
	bool GetArrivalPlacement(FIntVector& OutCell, FIntVector& OutFacing) const;

private:
	AVoxelWorld* GetVoxelWorld() const;

	void AddGate(FStargate Gate);

	/** Pomakne prikaze vrata za DeltaSeconds i obrise one kojima je gasenje zavrseno */
	void AdvanceEffects(float DeltaSeconds);

	TArray<FStargate> Gates;

	/** Prikazi ugasenih vrata dok se horizont uvlaci */
	TArray<TWeakObjectPtr<AStargateEffectActor>> ClosingEffects;

	/** BuildArrivalGate slaze prsten: zadnji blok ne aktivira obicna vrata */
	bool bBuildingArrivalGate = false;

	/** Polozaj igraca u proslom frameu: prolazak je odsjecak od njega do sadasnjeg */
	FVector LastPlayerLocation = FVector::ZeroVector;
	bool bHasLastPlayerLocation = false;
};
