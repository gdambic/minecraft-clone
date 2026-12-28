// voxel.kbtest: knockback ([KB] u logu, Docs/PLAN_Knockback.md). Headless run nema inputa, pa se knockback ne moze
// izmjeriti kroz udarac. Test nadje stvorenje najblize igracu, pocaka da stoji na tlu i odbaci ga zadanom jacinom;
// domet ispise ACreatureBase::Tick kao "[KB] ... doskok". Headless run se nakon testa sam ugasi.
// Primjer: UnrealEditor-Cmd.exe ... -ExecCmds="voxel.kbtest 0.4 0.9"

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "CombatLibrary.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"

class FKnockbackTest : public FVoxelTest
{
public:
	FKnockbackTest() : FVoxelTest(TEXT("[KB]"), LogMinecraftClone) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Stvorenje najblize igracu (zombi koji ga lovi) odbaci jacinom Strength */
	void Begin(float Strength);

	/** Odbaci metu kad stane na tlo (ponavlja se svakih 0.1 s) */
	void KnockbackStep(TWeakObjectPtr<ACreatureBase> Target, float Strength, int32 Attempt);
};

static TVoxelTestCommand<FKnockbackTest> GKnockbackTestCommand(
	TEXT("voxel.kbtest"),
	TEXT("Izmjeri knockback: odbaci stvorenje najblize igracu zadanim jacinama (blokova/tick). Default: 0.4 0.9"),
	3.0f);

float FKnockbackTest::Run(const TArray<FString>& Args)
{
	TArray<float> Strengths;
	for (const FString& Arg : Args)
	{
		Strengths.Add(FCString::Atof(*Arg));
	}
	if (Strengths.Num() == 0)
	{
		Strengths = { UCombatLibrary::BaseKnockbackStrength,
			UCombatLibrary::BaseKnockbackStrength + UCombatLibrary::SprintKnockbackBonus };
	}

	// Testovi idu 8 s razmaka da se doskok jednog ne mjesa s drugim
	float Delay = 3.0f;
	for (float Strength : Strengths)
	{
		Schedule(Delay, [this, Strength]() { Begin(Strength); });
		Delay += 8.0f;
	}
	return Delay;
}

void FKnockbackTest::Begin(float Strength)
{
	AFirstPersonCharacter* P = Player.Get();
	if (!P)
	{
		Warn(TEXT("test: nema player pawna"));
		return;
	}

	ACreatureBase* Target = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();
	for (TActorIterator<ACreatureBase> It(VoxelWorld->GetWorld()); It; ++It)
	{
		const float DistSq = FVector::DistSquared(It->GetActorLocation(), P->GetActorLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Target = *It;
		}
	}
	if (!Target)
	{
		Warn(TEXT("test: u svijetu nema stvorenja"));
		return;
	}

	KnockbackStep(Target, Strength, 0);
}

void FKnockbackTest::KnockbackStep(TWeakObjectPtr<ACreatureBase> Target, float Strength, int32 Attempt)
{
	if (!Target.IsValid() || !Player.IsValid())
	{
		return;
	}

	UCharacterMovementComponent* Move = Target->GetCharacterMovement();
	if (!Move || !Move->IsMovingOnGround())
	{
		if (Attempt >= 50)   // 5 s cekanja na tlo
		{
			Warn(FString::Printf(TEXT("test: %s nije na tlu (mode=%d, pos=%s), odustajem"),
				*Target->GetName(), Move ? (int32)Move->MovementMode.GetValue() : -1,
				*Target->GetActorLocation().ToCompactString()));
			return;
		}

		Schedule(0.1f, [this, Target, Strength, Attempt]() { KnockbackStep(Target, Strength, Attempt + 1); });
		return;
	}

	Log(FString::Printf(TEXT("test: %s, jacina %.2f b/t, otpor %.2f"),
		*Target->GetName(), Strength, Target->KnockbackResistance));

	Target->ReceiveKnockback(Target->GetActorLocation() - Player->GetActorLocation(), Strength);
}

#endif
