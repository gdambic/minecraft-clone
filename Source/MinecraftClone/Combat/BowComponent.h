#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ItemType.h"
#include "BowComponent.generated.h"

class AArrowProjectile;
class AFirstPersonCharacter;
class AVoxelWorld;

/**
 * Luk po Minecraftovom BowItemu (Docs/PLAN_Bow.md): desna tipka napinje luk dok se drzi, puštanje ispali strijelu
 * jacine iz vremena napinjanja. Napinjanje se broji u tickovima (20 u sekundi). Dok se luk napinje, lik ide petinom
 * brzine i ne sprinta (UseEffects luka), a vidno polje se suzi (AbstractClientPlayer.getFieldOfViewModifier).
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MINECRAFTCLONE_API UBowComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBowComponent();

	void SetVoxelWorld(AVoxelWorld* InVoxelWorld);

	/** Je li predmet luk ("bowPower" u Items.json) */
	static bool IsBow(const UObject* WorldContext, EItemType Item);

	/** BowItem.getPowerForTime: t = tickovi / 20, (t² + 2t) / 3, najvise 1 */
	static float GetPowerForTime(int32 Ticks);

	/** BowItem: 72000 tickova napinjanja najvise; ispod 0.1 jacine hitac se ne ispali */
	static constexpr int32 MaxUseTicks = 72000;
	static constexpr float MinPower = 0.1f;

	/** Desna tipka s lukom u ruci (BowItem.use): napinje se samo ako igrac ima strijelu; vraca je li napinjanje pocelo */
	bool StartUsing(EItemType Bow);

	/** Pustena desna tipka (BowItem.releaseUsing): ispali strijelu ako je jacina barem 0.1; vraca strijelu ili nullptr */
	AArrowProjectile* ReleaseUsing();

	/** Prekid bez hica (promjena predmeta u ruci, otvoren prozor) */
	void StopUsing();

	/** Zove ga lik svaki frame s predmetom u ruci: drugi predmet prekida napinjanje, ruka prati napetost */
	void TickBow(EItemType HeldItem);

	/** Jedan tick napinjanja (LivingEntity.updatingUsingItem); zove ga sat igre, a test i izravno */
	void StepUseTick();

	bool IsUsing() const { return bUsing; }
	int32 GetUseTicks() const { return UseTicks; }

	/** LocalPlayer.modifyInput: dok se predmet koristi, unos kretanja se mnozi s 0.2 (UseEffects luka) */
	float GetMoveInputMultiplier() const { return bUsing ? 0.2f : 1.f; }

	/** AbstractClientPlayer.getFieldOfViewModifier za luk: f = tickovi / 20, f > 1 ? 1 : f², vidno polje * (1 - f * 0.15) */
	float GetFieldOfViewModifier() const;

	/** Polje inventara s prvom strijelom (Minecraftov redoslijed: traka predmeta, pa inventar); INDEX_NONE = nema */
	int32 FindArrowSlot() const;

	/** Zadnji hitac (za test): jacina i pocetna brzina u blokovima po ticku */
	float LastShotPower = 0.f;
	FVector LastShotVelocity = FVector::ZeroVector;

	/** Rasipanje hica (Projectile.getMovementToShoot); test ga gasi da usporedi tocne brojke */
	bool bInaccuracy = true;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;

	bool bUsing = false;
	EItemType UsedItem = EItemType::None;
	int32 UseTicks = 0;

	FRandomStream Random;

	AFirstPersonCharacter* GetCharacter() const;
	void UpdateHandPose();
};
