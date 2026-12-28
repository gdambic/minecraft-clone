#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "ItemType.h"

class FJsonObject;
class FJsonValue;
struct FBlockDefinition;

class FLootTable;

/**
 * Jedno svojstvo Minecraftovog StatePropertiesPredicate, razrijeseno pri ucitavanju za
 * blok uvjeta: vrijednost svojstva je (State / Multiplier) % NumValues (FBlockStateProperty).
 */
struct FLootStateMatch
{
	int32 Multiplier = 1;
	int32 NumValues = 1;
	int32 ValueIndex = 0;

	bool Matches(uint16 State) const { return (State / Multiplier) % NumValues == ValueIndex; }
};

/** Jedan ispali predmet i broj komada */
struct FLootDrop
{
	EItemType Item = EItemType::None;
	int32 Count = 0;
};

/**
 * Ono sto tablica plijena zna o lomu bloka (Minecraft LootContext s parametrima
 * BLOCK_STATE i TOOL) ili o smrti stvorenja (THIS_ENTITY). Eksplozija ne postoji, a
 * predmeti nemaju zacaranja, pa survives_explosion uvijek prolazi i razina Fortunea,
 * Silk Toucha i Lootinga je 0.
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

	/** Tablica stvorenja: gori li stvorenje (EntityFlagsPredicate is_on_fire); vatre u igri jos nema */
	bool bEntityOnFire = false;

	/** Tablica ovce: boja (DyeColor, "white") i je li ostrizena; prazno = lik nije ovca */
	FString SheepColor;
	bool bSheared = false;

	/** Unos loot_table: tablica po id-u bez "minecraft:" ("entities/sheep/white"); bez njega unos ne daje nista */
	TFunction<const FLootTable*(const FString& TableId)> ResolveTable;

	/** Funkcija furnace_smelt: rezultat recepta taljenja za predmet (None = nema recepta, predmet ostaje) */
	TFunction<EItemType(EItemType Item)> Smelt;

	/**
	 * Uvjet location_check (LootContextParams.ORIGIN): je li na pomaku od bloka (nase osi, Z gore) blok
	 * zadane vrste sa zadanim svojstvima. Bez njega (tablica bez svijeta) uvjet ne prolazi.
	 */
	TFunction<bool(const FIntVector& Offset, EBlockType Block, const TArray<FLootStateMatch>& Properties)> CheckLocation;

	/**
	 * Unos dynamic (DynamicLoot, LootParams.addDynamicDrops): predmeti koje daje sadrzaj bloka pod tim imenom
	 * ("sherds" = cetiri strane ukrasne posude). Bez njega unos ne daje nista.
	 */
	TFunction<void(const FString& Name, TArray<FLootDrop>& OutDrops)> DynamicDrops;

	FRandomStream* Random = nullptr;
};

/**
 * Tablica plijena bloka ili stvorenja, procitana iz Minecraftovog JSON-a (Content/Data/LootTables,
 * prepisuje ih Scripts/build_loot_tables.py) i racunata kao Minecraftov LootTable:
 * bazeni s brojem izvlacenja, unosi s tezinom i uvjetima (alternatives, group,
 * sequence, loot_table), funkcije koje mijenjaju broj komada ili predmet.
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
		enum class EKind : uint8 { Never, Always, BlockState, MatchTool, AnyOf, AllOf, Inverted, TableBonus, RandomChance, EntityProperties, LocationCheck };
		EKind Kind = EKind::Never;
		TArray<FCondition> Terms;
		EBlockType Block = EBlockType::Air;                   // BlockState, LocationCheck
		TArray<FLootStateMatch> Properties;                   // BlockState, LocationCheck
		FIntVector Offset = FIntVector::ZeroValue;            // LocationCheck (Minecraftov offsetY je nas Z)
		TArray<EItemType> Items;                              // MatchTool; prazno = svaki predmet
		bool bNeedsEnchantment = false;                       // MatchTool s predicates.enchantments
		TArray<float> Chances;                                // TableBonus
		FNumber Chance;                                       // RandomChance
		TOptional<bool> OnFire;                               // EntityProperties: flags.is_on_fire
		FString SheepColor;                                   // EntityProperties: components minecraft:sheep/color
		TOptional<bool> Sheared;                              // EntityProperties: type_specific sheep sheared
	};

	struct FFunction
	{
		enum class EKind : uint8 { None, SetCount, OreDrops, UniformBonusCount, BinomialBonusCount, LimitCount, FurnaceSmelt };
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
		enum class EKind : uint8 { Item, Empty, Alternatives, Group, Sequence, LootTable, Dynamic, Unknown };
		EKind Kind = EKind::Unknown;
		EItemType Item = EItemType::None;   // None uz Item = predmet kojeg igra nema; zauzme mjesto, ne ispadne nista
		FString TableId;                    // LootTable: id tablice bez "minecraft:" (NestedLootTable); Dynamic: ime ("sherds")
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
	 * takva funkcija ne radi nista. ItemTags = oznake predmeta igre (match_tool s "#oznakom").
	 * FindBlock = definicija bloka, za svojstva stanja u uvjetima; bez nje (ili uz svojstvo koje
	 * blok nema) uvjet sa svojstvima nikad ne prolazi.
	 */
	static TSharedPtr<FLootTable> Parse(const FJsonObject& Json, TArray<FString>& OutProblems,
		const TMap<FString, TArray<EItemType>>* ItemTags = nullptr,
		TFunction<const FBlockDefinition*(EBlockType Block)> FindBlock = nullptr);

	/** Izvuci plijen (LootTable.getRandomItems); OutDrops dobiva samo predmete s barem jednim komadom */
	void GetRandomItems(const FLootContext& Context, TArray<FLootDrop>& OutDrops) const;

	/** Minecraftov id predmeta ili bloka ("minecraft:raw_iron") -> vrsta u igri; None/Air ako je igra nema */
	static EItemType ItemFromId(const FString& Id);
	static EBlockType BlockFromId(const FString& Id);

private:
	TArray<FPool> Pools;
	TArray<FFunction> Functions;
};
