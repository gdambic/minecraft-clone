#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "BlockType.h"
#include "ItemType.h"
#include "BlockInteractionComponent.generated.h"

class AFirstPersonCharacter;
class AVoxelWorld;
class ACreatureBase;
class UBlockRegistry;

/** Blok pod nisanom (Minecraftov BlockHitResult): polozaj, vrsta, kliknuta stranica i tocka pogotka */
struct FBlockHitResult
{
	bool bHit = false;
	FIntVector Pos = FIntVector::ZeroValue;
	EBlockType Type = EBlockType::Air;
	/** Normala pogodene plohe (svijet) */
	FVector Normal = FVector::ZeroVector;
	/** Tocka pogotka zrake na bloku (svijet); ploca po njoj bira gornju ili donju polovicu */
	FVector Location = FVector::ZeroVector;

	/** Kliknuta stranica kao smjer u mrezi (Minecraftov Direction) */
	FIntVector GetFace() const
	{
		return FIntVector(FMath::RoundToInt(Normal.X), FMath::RoundToInt(Normal.Y), FMath::RoundToInt(Normal.Z));
	}
};

/**
 * Interakcija igraca sa svijetom (Minecraftovi GameRenderer.pick, Minecraft.startAttack i startUseItem,
 * MultiPlayerGameMode.useItemOn): svaki frame nade blok pod nisanom, drzi obris na njemu i zadaje cilj kopanju;
 * lijeva tipka udara stvorenje ili pocinje kopanje, desna klikne blok ili upotrijebi predmet u ruci.
 * Fokus je samo podatak (FBlockHitResult): blok pod nisanom ostaje ISM instanca.
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class MINECRAFTCLONE_API UBlockInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UBlockInteractionComponent();

	/** Doseg do bloka (Player: block_interaction_range 4.5 bloka) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Block Interaction")
	float BlockInteractionRange = 450.0f;

	/** Doseg udarca stvorenja (Player: entity_interaction_range 3 bloka) */
	UPROPERTY(EditAnywhere, Category = "Combat")
	float MeleeRange = 300.0f;

	/** Nade blok pod nisanom, pomakne obris i cilj kopanja, pa pomakne kopanje za DeltaTime */
	void TickInteraction(float DeltaTime);

	/** Blok pod nisanom u ovom frameu */
	const FBlockHitResult& GetHitResult() const { return HitResult; }

	/** Lijeva tipka (Minecraft.startAttack): predmet koji napada sam (buzdovan), udarac stvorenja ili kopanje */
	void StartAttack();
	void StopAttack();

	/** Desna tipka (Minecraft.startUseItem): klik na blok pod nisanom, a kad ga nista ne potrosi Item.use (luk) */
	void StartUseItem();

	/** Pustena desna tipka (Minecraft.releaseUsingItem): luk ispali strijelu */
	void ReleaseUsingItem();

protected:
	virtual void BeginPlay() override;

private:
	/** GameRenderer.pick: zraka iz kamere do BlockInteractionRange */
	void Pick();

	/** Premjesti obrub na blok i upali ga; no-op ako je vec tamo */
	void ShowOutline(const FIntVector& Pos, EBlockType Type);

	/** Ugasi obrub (pogled ne drzi nijedan blok) */
	void HideOutline();

	/**
	 * Desni klik na blok pod nisanom (ServerPlayerGameMode.useItemOn): prozor bloka, useItemOn i useWithoutItem bloka,
	 * pa Item.useOn predmeta u ruci. true = klik je potrosen
	 */
	bool UseItemOnBlock();

	/** Stvorenje pod nisanom u dosegu udarca */
	ACreatureBase* MeleeTrace() const;

	/** Udarac stvorenja (Player.attack): steta po napunjenosti, knockback, sprint-hit */
	void PerformMeleeAttack();

	/**
	 * Steta i trajanje punjenja udarca predmetom u ruci (Player.getAttackStrengthDelay: 20 / attack_speed tickova);
	 * prazna ruka ima osnovne atribute igraca
	 */
	void GetEquippedAttack(float& OutDamage, float& OutCooldown) const;

	/** Minecraftova steta po napunjenosti: 0.2 + napunjenost^2 * 0.8 */
	static float CalculateDamageMultiplier(float CooldownProgress);

	AFirstPersonCharacter* GetCharacter() const;

	FBlockHitResult HitResult;

	/** Polozaj na kojem stoji obrub; OutlineHiddenPos = obrub je ugasen */
	static const FIntVector OutlineHiddenPos;
	FIntVector OutlinePos = OutlineHiddenPos;

	/** Predmet koji je preuzeo lijevu tipku (buzdovan); None = napad je kopanje ili udarac */
	EItemType AttackingItem = EItemType::None;

	/** Vrijeme zadnjeg udarca (punjenje udarca) */
	float LastAttackTime = 0.0f;

	UPROPERTY(Transient)
	TObjectPtr<AVoxelWorld> VoxelWorld;

	UPROPERTY(Transient)
	TObjectPtr<UBlockRegistry> Registry;
};
