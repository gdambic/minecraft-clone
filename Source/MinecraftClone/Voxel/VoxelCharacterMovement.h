#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VoxelCharacterMovement.generated.h"

/**
 * Kretanje igraca s Minecraft letom (Docs/PLAN_Flying.md). Dok je let
 * ukljucen (SetCreativeFlying), MOVE_Flying racuna brzinu po vanilla formuli
 * umjesto UE ubrzanja/kocenja, a dodir tla pri spustanju prebaci lika u hod.
 * Bez ukljucenog leta (npr. swimtest lebdi s MOVE_Flying) vrijedi UE default.
 */
UCLASS()
class MINECRAFTCLONE_API UVoxelCharacterMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	/**
	 * Vanilla brzina leta: 0.05 bloka/tick dodaje se po ticku (input x0.98),
	 * trenje zraka 0.91/tick -> 0.98*0.05/0.09 bloka/tick = 1089 UU/s.
	 */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Flying")
	float CreativeFlySpeed = 1088.9f;

	/** Sprint u letu udvostruci brzinu leta (Player.getFlyingSpeed) */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Flying")
	float CreativeFlySprintMultiplier = 2.0f;

	/** Dizanje/spustanje: +-0.15 bloka/tick, okomito trenje 0.6/tick -> 0.375 bloka/tick = 750 UU/s */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Flying")
	float CreativeFlyVerticalSpeed = 750.0f;

	/** Ukljuci/iskljuci Minecraft let (stanje leta drzi lik; ovo samo bira formulu) */
	void SetCreativeFlying(bool bFlying) { bCreativeFlying = bFlying; }
	bool IsCreativeFlying() const { return bCreativeFlying; }

	/** Input koji vanilla cita u LocalPlayer.aiStep: skok, Shift, sprint */
	void SetCreativeFlyInput(bool bUp, bool bDown, bool bSprint);

	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;

	// === PENJANJE (LivingEntity.handleOnClimbable, provjereno u bytecodeu) ===

	/** Vodoravno i prema dolje na penjalici najvise 0.15 bloka/tick = 300 UU/s */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Climbing")
	float ClimbMaxSpeed = 300.0f;

	/** Guranje u zid ili skok: 0.2 bloka/tick, pa gravitacija 0.08 i otpor 0.98 -> 0.1176 bloka/tick = 235.2 UU/s */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Climbing")
	float ClimbUpSpeed = 235.2f;

	/** Lik je na penjalici (odlucuje lik po celiji stopala); kretanje tada ide kroz MOVE_Flying */
	void SetClimbing(bool bClimb) { bClimbing = bClimb; }

	/** Penjalica je skela: Shift na njoj ne drzi lika na mjestu (handleOnClimbable) */
	void SetClimbingScaffolding(bool bScaffolding) { bClimbingScaffolding = bScaffolding; }
	bool IsClimbing() const { return bClimbing; }

	/** Je li zadnji pomak na penjalici udario vodoravno (Minecraftov horizontalCollision) */
	bool HadHorizontalCollision() const { return bHorizontalCollision; }

	/**
	 * Pod skele (ScaffoldingBlock.getCollisionShape po liku): skela nema kolizije u svijetu, pa pod
	 * pod stopalima daje AVoxelWorld::FindScaffoldingFloorZ. Uz pravi pod vrijedi visi od dva.
	 */
	virtual void FindFloor(const FVector& CapsuleLocation, FFindFloorResult& OutFloorResult, bool bCanUseCachedLocation,
		const FHitResult* DownwardSweepResult = nullptr) const override;

protected:
	virtual void PhysFlying(float DeltaTime, int32 Iterations) override;

	/** Pad kroz vrh skele (stopala prijedu vrh) bez Shifta zavrsi na vrhu, kao sudar s njim */
	virtual void PhysFalling(float DeltaTime, int32 Iterations) override;

private:
	/** Pod skele ispod stopala na CapsuleLocation, ili -MAX_flt */
	float GetScaffoldingFloor(const FVector& CapsuleLocation, float MinZ) const;

	mutable TWeakObjectPtr<class AVoxelWorld> VoxelWorld;

	bool bCreativeFlying = false;
	bool bClimbing = false;
	bool bClimbingScaffolding = false;
	bool bHorizontalCollision = false;

	/** Brzina koju je CalcVelocity zadao na penjalici (Super::PhysFlying je zamijeni stvarnim pomakom) */
	FVector ClimbWantedVelocity = FVector::ZeroVector;
	bool bFlyUp = false;
	bool bFlyDown = false;
	bool bFlySprint = false;

	/** Je li ovaj frame lik u letu htio prema dolje - samo tada dodir tla znaci slijetanje */
	bool bFlyMovingDown = false;
};
