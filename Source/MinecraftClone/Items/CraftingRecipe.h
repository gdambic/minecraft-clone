#pragma once

#include "CoreMinimal.h"
#include "ItemType.h"
#include "CraftingRecipe.generated.h"

/**
 * Ingredient za crafting recept
 */
USTRUCT(BlueprintType)
struct FCraftingIngredient
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	EItemType ItemType = EItemType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Count = 1;

	/** Svi predmeti koje sastojak prima (JSON "items", Minecraftova oznaka); prazno = samo ItemType */
	UPROPERTY(EditAnywhere)
	TArray<EItemType> Items;

	bool IsValid() const { return ItemType != EItemType::None && Count > 0; }

	bool Accepts(EItemType Item) const { return Items.Num() > 0 ? Items.Contains(Item) : Item == ItemType; }
};

/**
 * Rezultat craftanja
 */
USTRUCT(BlueprintType)
struct FCraftingResult
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere)
	EItemType ItemType = EItemType::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Count = 1;

	/** Svi predmeti koje sastojak prima (JSON "items", Minecraftova oznaka); prazno = samo ItemType */
	UPROPERTY(EditAnywhere)
	TArray<EItemType> Items;

	bool IsValid() const { return ItemType != EItemType::None && Count > 0; }

	bool Accepts(EItemType Item) const { return Items.Num() > 0 ? Items.Contains(Item) : Item == ItemType; }
};

/**
 * Tip recepta - shaped (oblik je bitan) ili shapeless (samo ingredijenti)
 */
UENUM(BlueprintType)
enum class ECraftingRecipeType : uint8
{
	Shapeless,  // Samo ingredijenti, pozicija nije bitna
	Shaped      // Oblik patterna je bitan
};

/**
 * Crafting recept
 */
USTRUCT(BlueprintType)
struct FCraftingRecipe
{
	GENERATED_BODY()

	/** Jedinstveni ID recepta */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString RecipeId;

	/** Tip recepta (shaped/shapeless) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ECraftingRecipeType Type = ECraftingRecipeType::Shapeless;

	/** Minimalna veličina grida potrebna za ovaj recept (2 ili 3) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 GridSize = 2;

	/** Rezultat craftanja */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FCraftingResult Result;

	// === Za Shapeless recepte ===

	/** Lista ingredijenata (za shapeless recepte) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FCraftingIngredient> Ingredients;

	// === Za Shaped recepte ===

	/** Pattern (npr. ["PP", "PP"] za 2x2 planks) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	TArray<FString> Pattern;

	/** Mapiranje simbola na iteme (npr. "P" -> OakPlanks); kod popisa predmeta ovdje je prvi s popisa */
	UPROPERTY(EditAnywhere)
	TMap<FString, EItemType> Key;

	/**
	 * Zamjene: predmeti koji na mjestu simbola vrijede jednako kao onaj iz Key
	 * (JSON "items": ["OakPlanks", "BirchPlanks"], kao Minecraftov popis ili
	 * oznaka u kljucu recepta). Kljuc mape je predmet iz Key. Miješanje je
	 * dopusteno: svako mjesto se provjerava zasebno.
	 */
	TMap<EItemType, TArray<EItemType>> Alternatives;

	/** Smije li GridItem stajati na mjestu na kojem recept trazi PatternItem */
	bool Accepts(EItemType PatternItem, EItemType GridItem) const
	{
		if (PatternItem == GridItem)
		{
			return true;
		}
		const TArray<EItemType>* Others = GridItem != EItemType::None ? Alternatives.Find(PatternItem) : nullptr;
		return Others && Others->Contains(GridItem);
	}

	/** Provjeri je li recept validan */
	bool IsValid() const;

	/** Dohvati dimenzije patterna (širina, visina) */
	FIntPoint GetPatternDimensions() const;

	/**
	 * Dohvati normalizirani pattern (ukloni prazne redove/stupce na rubovima)
	 * Vraća pattern kao 2D grid EItemType vrijednosti
	 */
	TArray<TArray<EItemType>> GetNormalizedPattern() const;
};

/**
 * Vrsta recepta taljenja (Minecraftov RecipeType): pec prima smelting, visoka pec
 * blasting, dimilica smoking (AbstractFurnaceBlockEntity.recipeType)
 */
enum class ECookingRecipeType : uint8
{
	Smelting,
	Blasting,
	Smoking
};

/**
 * Recept taljenja u peci (Minecraft "minecraft:smelting", "blasting", "smoking"):
 * jedan predmet ulazi, jedan izlazi. JSON: "type", "ingredient" (item ili items),
 * "result", "cookingTime" u tickovima (200 = 10 s).
 */
struct FSmeltingRecipe
{
	FString RecipeId;
	ECookingRecipeType Type = ECookingRecipeType::Smelting;
	TArray<EItemType> Ingredients;
	FCraftingResult Result;
	int32 CookingTime = 200;
};

/**
 * Recept rezaca kamena (Minecraft "minecraft:stonecutting", StonecutterRecipe): jedan predmet
 * ulazi, izlazi rezultat s brojem komada (ploca 2). JSON: "ingredient" (item ili items), "result".
 */
struct FStonecutterRecipe
{
	FString RecipeId;
	TArray<EItemType> Ingredients;
	FCraftingResult Result;
};
