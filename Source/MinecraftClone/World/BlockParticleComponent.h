// Cestice blokova po Minecraftovom ParticleEngine (Docs/PLAN_Torches.md, Docs/PLAN_Refactoring.md korak 12): gibanje,
// starenje i prikaz cestica. Koji blok ispusta cestice odlucuje ClientLevel.animateTick u AVoxelWorld.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Math/RandomStream.h"
#include "VoxelLevel.h"
#include "BlockParticleComponent.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;

/**
 * Cestica bloka (plamen ili dim baklje, iskra kostanog brasna), u Minecraftovim jedinicama: pozicija
 * i brzina u blokovima (srediste celije je cijeli broj), vrijeme u tickovima.
 */
struct FBlockParticle
{
	FVector Position = FVector::ZeroVector;
	FVector PreviousPosition = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	int32 Age = 0;
	int32 Lifetime = 1;
	float QuadSize = 0.1f;
	float Gravity = 0.f;
	/** Brzina se po ticku mnozi s ovim (plamen i dim 0.96, SuspendedTownParticle.tick 0.99) */
	float Friction = 0.96f;
	/** Gravitacija i trenje se po ticku mnoze s ovim (DustPlumeParticle.tick 0.88 i 0.92); ostale cestice 1 */
	float GravityDecay = 1.f;
	float FrictionDecay = 1.f;
	bool bCollides = false;
	/** BaseAshSmokeParticle.getQuadSize: dim naraste u prvoj 1/32 trajanja; oblak stvorenja (ExplodeParticle) ne */
	bool bGrowIn = true;
	FLinearColor Color = FLinearColor::White;
};

/**
 * Sve cestice blokova svijeta, po vrsti (NumBlockParticleKinds u VoxelLevel.h). Svaka vrsta crta se jednom ISM
 * komponentom s kvadratom okrenutim prema kameri; instance prate broj cestica. Zivi na AVoxelWorld.
 */
UCLASS()
class MINECRAFTCLONE_API UBlockParticleComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBlockParticleComponent();

	/** Stvori cesticu vrste Kind na poziciji u blokovima; Velocity je Minecraftov xa, ya, za. */
	void AddParticle(int32 Kind, const FVector& Position, const FVector& Velocity = FVector::ZeroVector);

	/** Dodaj gotovu cesticu (vrste koje nemaju svoj slucaj u AddParticle: vosak, oblak, prasina) */
	void Add(int32 Kind, const FBlockParticle& Particle) { ParticlesByKind[Kind].Add(Particle); }

	TArray<FBlockParticle>& GetParticles(int32 Kind) { return ParticlesByKind[Kind]; }
	const TArray<FBlockParticle>& GetParticles(int32 Kind) const { return ParticlesByKind[Kind]; }
	int32 GetCount(int32 Kind) const { return ParticlesByKind[Kind].Num(); }
	int32 GetTotalCount() const;

	/** Obrisi sve cestice (instance nestanu u sljedecem UpdateVisuals) */
	void Reset();

	/** Particle(level, x, y, z, xa, ya, za): pocetna brzina cestice s nasumicnim smjerom, u blokovima po ticku */
	FVector RandomVelocity(const FVector& InitialVelocity);

	/** Nasumicnost cestica (Minecraftov level.random na klijentu) */
	FRandomStream& GetRandom() { return Random; }

	/** Jedan tick gibanja i starenja svih cestica; IsBlockingCell = puna kocka koja zaustavlja cesticu s fizikom. */
	void StepTick(TFunctionRef<bool(const FIntVector&)> IsBlockingCell);

	/** Postavi instance cestica licem prema kameri; PartialTick 0..1 izgladuje gibanje izmedu tickova. */
	void UpdateVisuals(float PartialTick);

	/** Stvori ISM komponente (na root vlasnika) i kvadrat; ne radi nista dok vlasnik nema root. */
	void EnsureComponents();

	/** ISM komponenta vrste Kind (nullptr prije EnsureComponents) */
	UInstancedStaticMeshComponent* GetInstances(int32 Kind) const { return Components[Kind]; }

private:
	TArray<FBlockParticle> ParticlesByKind[NumBlockParticleKinds];

	UPROPERTY(Transient)
	TObjectPtr<UInstancedStaticMeshComponent> Components[8];  // NumBlockParticleKinds (UHT trazi broj)

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> QuadMesh = nullptr;

	FRandomStream Random;
};
