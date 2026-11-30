#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemType.h"

class FJsonObject;
class FJsonValue;
struct FBlockDefinition;

/**
 * Ono sto tablica plijena zna o lomu bloka (Minecraft LootContext s parametrima
 * BLOCK_STATE i TOOL). Eksplozija ne postoji, a predmeti nemaju zacaranja, pa
 * survives_explosion uvijek prolazi i razina Fortunea i Silk Toucha je 0.
 */
struct FLootContext
{
	EBlockType Block = EBlockType::Air;
	uint16 State = 0;

	/** Definicija bloka, za svojstva stanja (block_state_property) */
	const FBlockDefinition* BlockDef = nullptr;

	/** Predmet kojim je blok razbijen; None = ruka ili bez razbijaca (lisce koje otpada) */
	EItemType Tool = EItemType::None;

	/** Je li blok razbio lik (LootContextParams.THIS_ENTITY); otapanje i otpadanje bez oslonca nemaju lika */
	bool bHasEntity = false;

	/**
	 * Uvjet location_check (LootContextParams.ORIGIN): je li na pomaku od bloka (nase osi, Z gore) blok
	 * zadane vrste sa zadanim svojstvima. Bez njega (tablica bez svijeta) uvjet ne prolazi.
	 */
	TFunction<bool(const FIntVector& Offset, EBlockType Block, const TArray<TPair<FString, FString>>& Properties)> CheckLocation;

	FRandomStream* Random = nullptr;
};

/** Jedan ispali predmet i broj komada */
struct FLootDrop
{
	EItemType Item = EItemType::None;
	int32 Count = 0;
};

/**
 * Tablica plijena bloka, procitana iz Minecraftovog JSON-a (Content/Data/LootTables,
 * prepisuje ih Scripts/build_loot_tables.py) i racunata kao Minecraftov LootTable:
 * bazeni s brojem izvlacenja, unosi s tezinom i uvjetima (alternatives, group,
 * sequence), funkcije koje mijenjaju broj komada.
 */
class MINECRAFTCLONE_API FLootTable
{
public:
	/** Broj (NumberProvider): konstanta, uniform ili binomial; Min/Max i N/P su opet brojevi */
	struct FNumber
	{
		enum class EKind : uint8 { Constant, Uniform, Binomial };
		EKind Kind = EKind::Constant;
		float Value = 0.f;
		TArray<FNumber> Args;   // Uniform: min, max; Binomial: n, p

		int32 GetInt(FRandomStream& Random) const;
		float GetFloat(FRandomStream& Random) const;
	};

	struct FCondition
	{
		enum class EKind : uint8 { Never, Always, BlockState, MatchTool, AnyOf, AllOf, Inverted, TableBonus, RandomChance, EntityPresent, LocationCheck };
		EKind Kind = EKind::Never;
		TArray<FCondition> Terms;
		EBlockType Block = EBlockType::Air;                   // BlockState, LocationCheck
		TArray<TPair<FString, FString>> Properties;           // BlockState, LocationCheck
		FIntVector Offset = FIntVector::ZeroValue;            // LocationCheck (Minecraftov offsetY je nas Z)
		TArray<EItemType> Items;                              // MatchTool; prazno = svaki predmet
		bool bNeedsEnchantment = false;                       // MatchTool s predicates.enchantments
		TArray<float> Chances;                                // TableBonus
		FNumber Chance;                                       // RandomChance
	};

	struct FFunction
	{
		enum class EKind : uint8 { None, SetCount, OreDrops, UniformBonusCount, BinomialBonusCount, LimitCount };
		EKind Kind = EKind::None;
		TArray<FCondition> Conditions;
		FNumber Count;                // SetCount
		bool bAdd = false;            // SetCount
		int32 Extra = 0;              // BinomialBonusCount
		float Probability = 0.f;      // BinomialBonusCount
		TOptional<FNumber> Min;       // LimitCount
		TOptional<FNumber> Max;       // LimitCount
	};

	struct FEntry
	{
		enum class EKind : uint8 { Item, Empty, Alternatives, Group, Sequence, Unknown };
		EKind Kind = EKind::Unknown;
		EItemType Item = EItemType::None;   // None uz Item = predmet kojeg igra nema; zauzme mjesto, ne ispadne nista
		int32 Weight = 1;
		TArray<FCondition> Conditions;
		TArray<FFunction> Functions;
		TArray<FEntry> Children;
	};

	struct FPool
	{
		FNumber Rolls;
		FNumber BonusRolls;
		TArray<FCondition> Conditions;
		TArray<FFunction> Functions;
		TArray<FEntry> Entries;
	};

	/**
	 * Procitaj tablicu iz Minecraftovog JSON-a. U OutProblems ide sve sto igra ne
	 * zna (predmet, uvjet, funkcija, vrsta unosa); takav uvjet nikad ne prolazi,
	 * takva funkcija ne radi nista.
	 */
	static TSharedPtr<FLootTable> Parse(const FJsonObject& Json, TArray<FString>& OutProblems);

	/** Izvuci plijen (LootTable.getRandomItems); OutDrops dobiva samo predmete s barem jednim komadom */
	void GetRandomItems(const FLootContext& Context, TArray<FLootDrop>& OutDrops) const;

	/** Minecraftov id predmeta ili bloka ("minecraft:raw_iron") -> vrsta u igri; None/Air ako je igra nema */
	static EItemType ItemFromId(const FString& Id);
	static EBlockType BlockFromId(const FString& Id);

private:
	TArray<FPool> Pools;
	TArray<FFunction> Functions;
};
