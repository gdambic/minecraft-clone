#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "ItemType.h"
#include "BlockType.h"
#include "ArrowProjectile.generated.h"

class AVoxelWorld;
class UProceduralMeshComponent;

/**
 * Strijela u letu (Docs/PLAN_Bow.md) - Minecraftov AbstractArrow. Stanje se vodi u Minecraftovim
 * jedinicama (blokovi mreze AVoxelWorld, brzina u blokovima po ticku) i racuna 20 puta u sekundi;
 * prikaz se izmedu tickova interpolira. Pogada blokove kroz njihove kutije kolizije i stvorenja
 * (ACreatureBase), zabije se u blok, nestane nakon 1200 tickova i igrac je pokupi natrag.
 */
UCLASS()
class MINECRAFTCLONE_API AArrowProjectile : public AActor
{
	GENERATED_BODY()

public:
	AArrowProjectile();

	/**
	 * Stvori strijelu na Position (blokovi mreze) s brzinom Velocity (blokovi po ticku), kao
	 * Projectile.shoot nakon sto je smjer vec odreden. bCrit = kriticna strijela (pun luk).
	 */
	static AArrowProjectile* Launch(AVoxelWorld* World, AActor* Shooter, EItemType ArrowItem,
		const FVector& Position, const FVector& Velocity, bool bCrit);

	/** Jedan tick strijele (AbstractArrow.tick); zove ga sat igre, a test i izravno */
	void SimulateTick();

	// Stanje u Minecraftovim jedinicama (javno zbog voxel.bowtest)
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	bool bInGround = false;
	bool bCrit = false;
	int32 ShakeTime = 0;
	int32 Life = 0;
	int32 InGroundTime = 0;
	float BaseDamage = 2.f;
	EItemType ArrowItem = EItemType::Arrow;

	/** Zadnji pogodak stvorenja (za test): steta, je li stvorenje primilo pogodak */
	int32 LastHitDamage = -1;
	bool bLastHitHurt = false;
	int32 TicksAlive = 0;

	/** Steta zadnjeg pogotka stvorenja koji je prosao, bilo koje strijele (za test; strijela tada nestane) */
	static int32 LastDamageDealt;

	/** Ukupan broj pokupljenih strijela (za test) */
	static int32 PickedUpCount;

	/** AbstractArrow: gravitacija, otpor zraka i vode, trajanje zabijene strijele, tresenje */
	static constexpr double Gravity = 0.05;
	static constexpr double Inertia = 0.99;
	static constexpr double WaterInertia = 0.6;
	static constexpr int32 DespawnTicks = 1200;
	static constexpr int32 ShakeTicks = 7;

	/** Minecraftova steta strijele brzine Speed (blokova po ticku): ceil(Speed * BaseDamage), bez kriticnog dodatka */
	static int32 BaseHitDamage(double Speed, double BaseDamage);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaTime) override;

private:
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
	TWeakObjectPtr<AActor> Shooter;

	UPROPERTY()
	TObjectPtr<UProceduralMeshComponent> Mesh;

	/** AbstractArrow.lastState: blok u koji se strijela zabila */
	EBlockType LastType = EBlockType::Air;
	uint16 LastState = 0;

	/** Kut prikaza (Minecraftov yRot/xRot prati smjer leta s lerpRotation 0.2 po ticku) */
	float Yaw = 0.f;
	float Pitch = 0.f;
	float PrevYaw = 0.f;
	float PrevPitch = 0.f;
	FVector PrevPosition = FVector::ZeroVector;

	FRandomStream Random;

	void BuildMesh();
	void StepMoveAndHit();
	void OnHitBlock(const FVector& HitLocation, const FIntVector& Cell);
	void OnHitCreature(class ACreatureBase* Creature, const FVector& HitLocation);
	bool ShouldFall() const;
	void TryPickup();
	bool IsInWater(const FVector& At) const;
	FIntVector CellOf(const FVector& At) const;
	void UpdateVisual(float Alpha);
	float HitSoundPitch();
};
