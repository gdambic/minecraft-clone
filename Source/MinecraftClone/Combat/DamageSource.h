#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "DamageSource.generated.h"

/** Vrsta stete po Minecraftovim DamageTypes (data/minecraft/damage_type) koje igra koristi */
enum class EDamageType : uint8
{
	/** Udarac igraca rukom ili oruzjem (player_attack) */
	PlayerAttack,
	/** Udarac stvorenja (mob_attack) */
	MobAttack,
	/** Strijela (arrow): izravni entitet je strijela, uzrok onaj tko ju je ispalio */
	Arrow,
	/** Bez izvora (generic), npr. test koji ubije stvorenje */
	Generic
};

/**
 * Izvor stete po Minecraftovom DamageSource: vrsta, uzrok (causingEntity, tko je napao) i izravni entitet
 * (directEntity, ono sto je pogodilo; kod udarca isto sto i uzrok, kod strijele strijela).
 */
struct FDamageSource
{
	EDamageType Type = EDamageType::Generic;
	TWeakObjectPtr<AActor> Attacker;
	TWeakObjectPtr<AActor> DirectEntity;

	static FDamageSource PlayerAttack(AActor* Player) { return { EDamageType::PlayerAttack, Player, Player }; }
	static FDamageSource MobAttack(AActor* Mob) { return { EDamageType::MobAttack, Mob, Mob }; }
	static FDamageSource Arrow(AActor* Projectile, AActor* Shooter) { return { EDamageType::Arrow, Shooter, Projectile }; }
	static FDamageSource Generic() { return {}; }
};

UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UHurtable : public UInterface
{
	GENERATED_BODY()
};

/** Sve sto prima stetu (Minecraftov LivingEntity.hurtServer): stvorenja i igrac */
class MINECRAFTCLONE_API IHurtable
{
	GENERATED_BODY()

public:
	/**
	 * Primi stetu Amount iz izvora Source. Unutar prozora nepovredivosti ne radi nista.
	 * Vraca true ako je primatelj od toga umro.
	 */
	virtual bool Hurt(const FDamageSource& Source, float Amount) = 0;
};
