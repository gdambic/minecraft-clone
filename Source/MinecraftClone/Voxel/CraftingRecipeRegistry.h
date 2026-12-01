#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeRegistry.generated.h"

/**
 * Registar svih crafting recepata.
 * Učitava recepte iz JSON fajlova i omogućuje pretragu recepata po gridu.
 */
class FJsonObject;

UCLASS()
class MINECRAFTCLONE_API UCraftingRecipeRegistry : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Inicijalizacija - učitava sve recepte */
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	/**
	 * Pronađi recept koji odgovara trenutnom stanju crafting grida.
	 * @param CraftingGrid - Array itema u gridu (linearno, row-major)
	 * @param GridSize - Veličina grida (2 za 2x2, 3 za 3x3)
	 * @return Pointer na recept ako postoji match, nullptr inače
	 */
	const FCraftingRecipe* FindMatchingRecipe(const TArray<EItemType>& CraftingGrid, int32 GridSize) const;

	/** Recept taljenja zadane vrste za predmet (nullptr = predmet se tom vrstom ne moze taliti) */
	const FSmeltingRecipe* FindSmeltingRecipe(EItemType Input, ECookingRecipeType Type = ECookingRecipeType::Smelting) const;

	const TArray<FSmeltingRecipe>& GetSmeltingRecipes() const { return SmeltingRecipes; }

	/**
	 * Recepti rezaca kamena za predmet u ulazu, redom kojim ih prozor prikazuje
	 * (SelectableRecipe$SingleInputSet.selectByInput; RecipeManager ih slaze po id-u recepta)
	 */
	void GetStonecutterRecipes(EItemType Input, TArray<const FStonecutterRecipe*>& Out) const;

	/** Ima li rezac kamena ijedan recept za predmet (SingleInputSet.acceptsInput) */
	bool IsStonecutterInput(EItemType Input) const;

	const TArray<FStonecutterRecipe>& GetAllStonecutterRecipes() const { return StonecutterRecipes; }

	/** Dohvati sve učitane recepte */
	UFUNCTION(BlueprintCallable, Category = "Crafting")
	const TArray<FCraftingRecipe>& GetAllRecipes() const { return Recipes; }

	/** Dohvati broj učitanih recepata */
	UFUNCTION(BlueprintPure, Category = "Crafting")
	int32 GetRecipeCount() const { return Recipes.Num(); }

	/** Static helper za dohvat iz bilo kojeg UObject konteksta */
	UFUNCTION(BlueprintCallable, Category = "Crafting", meta = (WorldContext = "WorldContextObject"))
	static UCraftingRecipeRegistry* Get(const UObject* WorldContextObject);

protected:
	/** Učitaj sve recepte iz Content/Data/Recipes/ */
	void LoadAllRecipes();

	/** Parsiraj pojedinačni JSON u recept */
	bool ParseRecipeFromJson(const FString& JsonString, FCraftingRecipe& OutRecipe);

	/** Provjeri odgovara li shapeless recept gridu */
	bool MatchesShapelessRecipe(const FCraftingRecipe& Recipe, const TArray<EItemType>& CraftingGrid) const;

	/** Provjeri odgovara li shaped recept gridu */
	bool MatchesShapedRecipe(const FCraftingRecipe& Recipe, const TArray<EItemType>& CraftingGrid, int32 GridSize) const;

	/**
	 * Pokušaj matchati pattern na određenom offsetu u gridu.
	 * @param Pattern - Normalizirani 2D pattern recepta
	 * @param CraftingGrid - Crafting grid (linearni, row-major)
	 * @param GridSize - Veličina grida
	 * @param OffsetX - X offset u gridu
	 * @param OffsetY - Y offset u gridu
	 * @return true ako pattern odgovara na tom offsetu
	 */
	bool TryMatchPatternAtOffset(
		const FCraftingRecipe& Recipe,
		const TArray<TArray<EItemType>>& Pattern,
		const TArray<EItemType>& CraftingGrid,
		int32 GridSize,
		int32 OffsetX,
		int32 OffsetY) const;

	/** Konvertiraj string ime itema u EItemType */
	EItemType StringToItemType(const FString& ItemName) const;

private:
	/** Svi učitani recepti */
	UPROPERTY()
	TArray<FCraftingRecipe> Recipes;

	TArray<FSmeltingRecipe> SmeltingRecipes;

	/** Svi recepti rezaca kamena, poredani po id-u recepta */
	TArray<FStonecutterRecipe> StonecutterRecipes;

	/** "item": "X" ili "items": ["X", "Y"] -> popis predmeta (prazan ako nista nije ispravno) */
	TArray<EItemType> ParseItemList(const TSharedPtr<FJsonObject>& Object) const;

	/** Procitaj recept taljenja; false ako nije potpun */
	bool ParseSmeltingRecipe(const TSharedPtr<FJsonObject>& JsonObject, FSmeltingRecipe& OutRecipe) const;
};
