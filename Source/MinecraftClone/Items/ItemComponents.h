// Komponente podataka predmeta po Minecraftovim DataComponents (od 1.20.5): alat (TOOL), oruzje (WEAPON) i modifikatori
// atributa (ATTRIBUTE_MODIFIERS). Podatke iz jara pise Scripts/build_block_data.py u
// Content/Data/Generated/ItemComponents.json, a ucitava ih UBlockRegistry nakon oznaka blokova.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"

class FJsonObject;
class UBlockRegistry;

/** Tool.Rule: skup blokova (oznaka ili popis, razrijesen pri ucitavanju), brzina kopanja i pravo na plijen */
struct FToolRule
{
	TSet<EBlockType> Blocks;
	TOptional<float> Speed;
	TOptional<bool> bCorrectForDrops;
};

/** Komponenta TOOL: pravila redom kojim ih predmet navodi i brzina izvan pravila */
struct MINECRAFTCLONE_API FToolComponent
{
	TArray<FToolRule> Rules;
	float DefaultMiningSpeed = 1.f;
	int32 DamagePerBlock = 1;

	/** Tool.getMiningSpeed: brzina prvog pravila koje sadrzi blok i ima brzinu, inace DefaultMiningSpeed */
	float GetMiningSpeed(EBlockType Type) const;

	/** Tool.isCorrectForDrops: vrijednost prvog pravila koje sadrzi blok i odlucuje o plijenu, inace false */
	bool IsCorrectForDrops(EBlockType Type) const;

	/** Iz JSON-a komponente; oznake blokova razrjesava registar. nullptr = neispravan unos */
	static TSharedPtr<const FToolComponent> FromJson(const FJsonObject& Json, const UBlockRegistry& Registry);
};

/** Komponenta WEAPON: koliko se predmet istrosi po udarcu i koliko dugo onesposobi stit */
struct FWeaponComponent
{
	int32 ItemDamagePerAttack = 1;
	float DisableBlockingForSeconds = 0.f;
};

/** AttributeModifier.Operation */
enum class EAttributeOperation : uint8
{
	AddValue,
	AddMultipliedBase,
	AddMultipliedTotal
};

/** ItemAttributeModifiers.Entry: atribut (attack_damage, attack_speed), iznos, operacija i skupina polja (mainhand) */
struct FAttributeModifierEntry
{
	FName Attribute;
	double Amount = 0.0;
	EAttributeOperation Operation = EAttributeOperation::AddValue;
	FName Slot;
};

/** Komponenta ATTRIBUTE_MODIFIERS */
struct MINECRAFTCLONE_API FItemAttributeModifiers
{
	TArray<FAttributeModifierEntry> Modifiers;

	/**
	 * ItemAttributeModifiers.compute: vrijednost atributa s osnovom Base za predmet u polju Slot (mainhand). Redom
	 * unosa: add_value dodaje iznos, add_multiplied_base iznos puta osnova, add_multiplied_total iznos puta trenutna vrijednost.
	 */
	double Compute(FName Attribute, double Base, FName Slot) const;

	/** Iz JSON niza komponente; unos s nepoznatom operacijom se preskace uz Error */
	static FItemAttributeModifiers FromJson(const TArray<TSharedPtr<class FJsonValue>>& Json);
};

/** Imena atributa i polja kojima igra racuna napad (Attributes, EquipmentSlot) */
namespace ItemAttributes
{
	extern MINECRAFTCLONE_API const FName AttackDamage;
	extern MINECRAFTCLONE_API const FName AttackSpeed;
	extern MINECRAFTCLONE_API const FName MainHand;

	/** Osnovne vrijednosti igraca: Player.createAttributes (attack_damage 1) i Attributes.ATTACK_SPEED (4) */
	constexpr double PlayerBaseAttackDamage = 1.0;
	constexpr double PlayerBaseAttackSpeed = 4.0;
}
