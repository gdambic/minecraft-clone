#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "VoxelCharacterMovement.generated.h"

/** Nacini kretanja koje UE nema (MOVE_Custom): Minecraftov let i penjanje */
UENUM()
enum class EVoxelMovementMode : uint8
{
	None,
	/** Let kao u Minecraft creativeu (Docs/PLAN_Flying.md) */
	CreativeFlying,
	/** Penjalica: ljestve, povijusa, skela (LivingEntity.onClimbable) */
	Climbing
};

/**
 * Kretanje lika po Minecraftu. Let i penjanje su vlastiti nacini kretanja (MOVE_Custom) i komponenta sama
 * odlucuje o prijelazima: let ukljucuje lik (dvostruki skok), a gasi ga dodir tla pri spustanju, ulazak u more i
 * voxel.fly.allow 0; penjanje pocinje i zavrsava po celiji stopala. Brzinu leta racuna po vanilla formuli umjesto UE
 * ubrzanja i kocenja. Uz to drzi unos koji Minecraft cita u LocalPlayer.aiStep (skok, Shift, sprint).
 *
 * Imaju ga i stvorenja (ACreatureBase): blokovi koji mijenjaju kretanje vrijede za svakog lika
 * (Docs/PLAN_AllBlocks.md, dio 9d). Hod po bloku s trenjem razlicitim od 0.6 i po sluzi ide po
 * LivingEntity.travel i SlimeBlock.stepOn, doskok na sluz odbije lika (SlimeBlock.bounceUp), a u
 * paucini se pomak svaki tick mnozi s (0.25, 0.05, 0.25) (WebBlock.entityInside, Entity.move).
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

	/** Mnozitelj brzine hoda tijekom sprinta (vanilla 1.3x) */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Sprint")
	float SprintSpeedMultiplier = 1.3f;

	/** Pravila samo za igraca: pod skele, penjanje, kocenje u vodi (stvorenja ih nemaju) */
	void SetIsPlayer(bool bPlayer) { bIsPlayer = bPlayer; }

	// === UNOS (LocalPlayer.aiStep) ===

	/** Drzi li se skok: u letu dizanje, na penjalici penjanje, u vodi plivanje prema gore (lik) */
	void SetJumpInput(bool bHeld) { bJumpInput = bHeld; }
	bool IsJumpHeld() const { return bJumpInput; }

	/** Drzi li se Shift (isShiftKeyDown): u letu spustanje, na penjalici drzanje, na sluzi bez odskoka */
	void SetDescendInput(bool bHeld) { bDescendInput = bHeld; }
	bool IsDescendHeld() const { return bDescendInput; }

	/** LivingEntity.setSprinting: brzina hoda x1.3, u letu x2 */
	void SetSprinting(bool bSprint);
	bool IsSprinting() const { return bSprinting; }

	// === LET (Docs/PLAN_Flying.md) ===

	/** Smije li igrac sada prebaciti let (voxel.fly.allow 1 i ne pliva) */
	bool CanToggleCreativeFlying() const;

	/** Ukljuci/iskljuci let; ukljucivanje trazi CanToggleCreativeFlying, s tla lika odgurne skokom */
	void SetCreativeFlying(bool bFly);
	bool IsCreativeFlying() const { return IsVoxelMode(EVoxelMovementMode::CreativeFlying); }

	// === PENJANJE (LivingEntity.handleOnClimbable, provjereno u bytecodeu) ===

	/** Vodoravno i prema dolje na penjalici najvise 0.15 bloka/tick = 300 UU/s */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Climbing")
	float ClimbMaxSpeed = 300.0f;

	/** Guranje u zid ili skok: 0.2 bloka/tick, pa gravitacija 0.08 i otpor 0.98 -> 0.1176 bloka/tick = 235.2 UU/s */
	UPROPERTY(EditAnywhere, Category = "Character Movement: Climbing")
	float ClimbUpSpeed = 235.2f;

	bool IsClimbing() const { return IsVoxelMode(EVoxelMovementMode::Climbing); }

	/** Je li zadnji pomak na penjalici udario vodoravno (Minecraftov horizontalCollision) */
	bool HadHorizontalCollision() const { return bHorizontalCollision; }

	/** Ime nacina kretanja za log (vlastiti nacini po imenu, ne "Custom") */
	FString GetMovementModeName() const;

	virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	virtual float GetMaxSpeed() const override;

	/**
	 * Pod skele (ScaffoldingBlock.getCollisionShape po liku): skela nema kolizije u svijetu, pa pod
	 * pod stopalima daje AVoxelWorld::FindScaffoldingFloorZ. Uz pravi pod vrijedi visi od dva.
	 */
	virtual void FindFloor(const FVector& CapsuleLocation, FFindFloorResult& OutFloorResult, bool bCanUseCachedLocation,
		const FHitResult* DownwardSweepResult = nullptr) const override;

	/** Doskok na sluz: Super, pa odbijanje na visinu koju bi Minecraft dao za isti pad */
	virtual void ProcessLanded(const FHitResult& Hit, float RemainingTime, int32 Iterations) override;

	/** U paucini lik pada stalnom brzinom 0.0784 * 0.05 bloka/tick, a uzlazni poticaj (skok) vrijedi x0.05 */
	virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;

	/** Je li kutija lika u bloku paucine (Entity.checkInsideBlocks) */
	bool IsInCobweb() const;

	/**
	 * Visina (u blokovima) do koje sluz odbije lika koji je pao s FallBlocks blokova: pad od mirovanja po
	 * LivingEntity.travel (pomak, pa brzina (v - 0.08) * 0.98), u ticku sudara brzina se obrne (bounceUp, x1.0 za
	 * LivingEntity), pa dizanje istim pravilom. 0 = brzina sudara nije veca od 0.08, lik ne odskoci.
	 */
	static float MinecraftSlimeBounceHeight(float FallBlocks);

	/**
	 * Hod po bloku po LivingEntity.travel: brzina po ticku je (v + A) * K, A = 0.216 / trenje^3 puta ubrzanje
	 * hoda, K = trenje * 0.91, na sluzi jos puta SlimeBlock.stepOn. Vraca stalnu brzinu kao udio brzine hoda po
	 * obicnom bloku (trenje 0.6) i u OutRetention K.
	 */
	static float MinecraftGroundSpeedRatio(float Friction, bool bSlimeStep, float* OutRetention = nullptr);

	/** SlimeBlock.stepOn: 0.4 + |vy| * 0.2; lik koji stoji na sluzi odskakuje svaki tick s |vy| = 0.08 * 0.98 / 1.98 */
	static float SlimeStepFactor();

protected:
	virtual void OnRegister() override;

	/** Prijelazi prije pomaka: let zabranjen konzolom, pocetak i kraj penjanja */
	virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;

	/** U vodi iskljucuje dodatno kocenje bez inputa; kraj leta ide u log */
	virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;

	/** Pad kroz vrh skele (stopala prijedu vrh) bez Shifta zavrsi na vrhu, kao sudar s njim */
	virtual void PhysFalling(float DeltaTime, int32 Iterations) override;

private:
	bool IsVoxelMode(EVoxelMovementMode Mode) const
	{
		return MovementMode == MOVE_Custom && CustomMovementMode == (uint8)Mode;
	}

	/** Let: pomak kao UE let (s brzinom iz CalcVelocity), a dodir tla pri spustanju je slijetanje */
	void PhysCreativeFlying(float DeltaTime, int32 Iterations);

	/** Penjalica: pomak kao UE let, horizontalCollision za penjanje uz zid, spustanje na pod je kraj penjanja */
	void PhysClimbing(float DeltaTime, int32 Iterations);

	/** LivingEntity.onClimbable po celiji stopala: pocetak (skok, guranje prema zidu, u zraku) i kraj penjanja */
	void UpdateClimbing();

	/** Pod skele ispod stopala na CapsuleLocation, ili -MAX_flt */
	float GetScaffoldingFloor(const FVector& CapsuleLocation, float MinZ) const;

	/** Blok na kojem lik stoji: celija ispod tocke pogotka poda (Minecraftov supporting block) */
	const struct FBlockDefinition* GetBlockUnder(const FHitResult& FloorHit) const;

	/** Smjer i jacina kretanja (0-1): input igraca ili trazena brzina AI-ja (RequestDirectMove) */
	FVector GetMoveInput() const;

	bool bIsPlayer = false;

	/** Zadnja okomita brzina u paucini: veca dolazna brzina je nov poticaj (skok) */
	mutable float WebLastVelocityZ = 0.f;

	/** Registar blokova: dohvaca se jednom, pri registraciji komponente */
	UPROPERTY(Transient)
	TObjectPtr<class UBlockRegistry> Registry;

	bool bJumpInput = false;
	bool bDescendInput = false;
	bool bSprinting = false;

	/** MaxWalkSpeed prije sprinta - vraca se na njega pri prekidu */
	float BaseWalkSpeed = 0.f;

	/** Penjalica je skela: Shift na njoj ne drzi lika na mjestu (handleOnClimbable) */
	bool bClimbingScaffolding = false;
	bool bHorizontalCollision = false;

	/** Brzina koju je CalcVelocity zadao na penjalici (PhysFlying je zamijeni stvarnim pomakom) */
	FVector ClimbWantedVelocity = FVector::ZeroVector;

	/** Je li ovaj frame lik u letu htio prema dolje - samo tada dodir tla znaci slijetanje */
	bool bFlyMovingDown = false;
};
