#include "CraftingRecipeRegistry.h"
#include "Algo/Reverse.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/PlatformFileManager.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "MinecraftClone.h"

void UCraftingRecipeRegistry::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadAllRecipes();
	UE_LOG(LogVoxelData, Log, TEXT("CraftingRecipeRegistry: Initialized with %d recipes, %d smelting recipes and %d stonecutter recipes"),
		Recipes.Num(), SmeltingRecipes.Num(), StonecutterRecipes.Num());
}

void UCraftingRecipeRegistry::LoadAllRecipes()
{
	// Putanja do recepata
	FString RecipesPath = FPaths::ProjectContentDir() / TEXT("Data/Recipes");

	// Pronađi sve JSON fajlove
	TArray<FString> FoundFiles;
	IFileManager::Get().FindFiles(FoundFiles, *RecipesPath, TEXT("*.json"));

	for (const FString& FileName : FoundFiles)
	{
		FString FullPath = RecipesPath / FileName;
		FString JsonString;

		if (FFileHelper::LoadFileToString(JsonString, *FullPath))
		{
			// Recept taljenja (pec, visoka pec, dimilica) je druga vrsta recepta i ide u svoj popis
			TSharedPtr<FJsonObject> Peek;
			TSharedRef<TJsonReader<>> PeekReader = TJsonReaderFactory<>::Create(JsonString);
			const FString PeekType = FJsonSerializer::Deserialize(PeekReader, Peek) && Peek.IsValid() ? Peek->GetStringField(TEXT("type")) : FString();
			if (PeekType == TEXT("smelting") || PeekType == TEXT("blasting") || PeekType == TEXT("smoking"))
			{
				FSmeltingRecipe Smelting;
				Smelting.Type = PeekType == TEXT("blasting") ? ECookingRecipeType::Blasting
					: PeekType == TEXT("smoking") ? ECookingRecipeType::Smoking : ECookingRecipeType::Smelting;
				if (ParseSmeltingRecipe(Peek, Smelting))
				{
					SmeltingRecipes.Add(Smelting);
					UE_LOG(LogVoxelData, Log, TEXT("CraftingRecipeRegistry: Loaded smelting recipe '%s' from %s"), *Smelting.RecipeId, *FileName);
				}
				else
				{
					UE_LOG(LogVoxelData, Warning, TEXT("CraftingRecipeRegistry: Invalid smelting recipe in %s"), *FileName);
				}
				continue;
			}
			if (PeekType == TEXT("stonecutting"))
			{
				// Polja su ista kao kod taljenja, bez vremena
				FSmeltingRecipe Parsed;
				if (ParseSmeltingRecipe(Peek, Parsed))
				{
					StonecutterRecipes.Add({ Parsed.RecipeId, Parsed.Ingredients, Parsed.Result });
				}
				else
				{
					UE_LOG(LogVoxelData, Warning, TEXT("CraftingRecipeRegistry: Invalid stonecutting recipe in %s"), *FileName);
				}
				continue;
			}

			FCraftingRecipe Recipe;
			if (ParseRecipeFromJson(JsonString, Recipe))
			{
				if (Recipe.IsValid())
				{
					Recipes.Add(Recipe);
					UE_LOG(LogVoxelData, Log, TEXT("CraftingRecipeRegistry: Loaded recipe '%s' from %s"),
						*Recipe.RecipeId, *FileName);
				}
				else
				{
					UE_LOG(LogVoxelData, Warning, TEXT("CraftingRecipeRegistry: Invalid recipe in %s"), *FileName);
				}
			}
			else
			{
				UE_LOG(LogVoxelData, Warning, TEXT("CraftingRecipeRegistry: Failed to parse %s"), *FileName);
			}
		}
		else
		{
			UE_LOG(LogVoxelData, Warning, TEXT("CraftingRecipeRegistry: Failed to load %s"), *FullPath);
		}
	}

	// RecipeManager.prepare cita recepte u TreeMap po id-u (Identifier.compareTo: put, pa razlikuje velika slova)
	StonecutterRecipes.Sort([](const FStonecutterRecipe& A, const FStonecutterRecipe& B)
		{
			return A.RecipeId.Compare(B.RecipeId, ESearchCase::CaseSensitive) < 0;
		});
}

bool UCraftingRecipeRegistry::ParseRecipeFromJson(const FString& JsonString, FCraftingRecipe& OutRecipe)
{
	TSharedPtr<FJsonObject> JsonObject;
	TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);

	if (!FJsonSerializer::Deserialize(Reader, JsonObject) || !JsonObject.IsValid())
	{
		return false;
	}

	// ID
	OutRecipe.RecipeId = JsonObject->GetStringField(TEXT("id"));

	// Tip
	FString TypeStr = JsonObject->GetStringField(TEXT("type"));
	OutRecipe.Type = TypeStr.Equals(TEXT("shaped"), ESearchCase::IgnoreCase)
		? ECraftingRecipeType::Shaped
		: ECraftingRecipeType::Shapeless;

	// Grid size
	OutRecipe.GridSize = JsonObject->GetIntegerField(TEXT("gridSize"));

	// Result
	const TSharedPtr<FJsonObject>* ResultObject;
	if (JsonObject->TryGetObjectField(TEXT("result"), ResultObject))
	{
		OutRecipe.Result.ItemType = StringToItemType((*ResultObject)->GetStringField(TEXT("item")));
		OutRecipe.Result.Count = (*ResultObject)->GetIntegerField(TEXT("count"));
	}

	if (OutRecipe.Type == ECraftingRecipeType::Shapeless)
	{
		// Shapeless - parsiraj ingredients
		const TArray<TSharedPtr<FJsonValue>>* IngredientsArray;
		if (JsonObject->TryGetArrayField(TEXT("ingredients"), IngredientsArray))
		{
			for (const TSharedPtr<FJsonValue>& IngValue : *IngredientsArray)
			{
				const TSharedPtr<FJsonObject>& IngObject = IngValue->AsObject();
				if (IngObject.IsValid())
				{
					FCraftingIngredient Ingredient;
					Ingredient.Items = ParseItemList(IngObject);
					Ingredient.ItemType = Ingredient.Items.Num() > 0 ? Ingredient.Items[0] : EItemType::None;
					Ingredient.Count = IngObject->HasField(TEXT("count"))
						? IngObject->GetIntegerField(TEXT("count"))
						: 1;
					OutRecipe.Ingredients.Add(Ingredient);
				}
			}
		}
	}
	else
	{
		// Shaped - parsiraj pattern i key
		const TArray<TSharedPtr<FJsonValue>>* PatternArray;
		if (JsonObject->TryGetArrayField(TEXT("pattern"), PatternArray))
		{
			for (const TSharedPtr<FJsonValue>& PatternValue : *PatternArray)
			{
				OutRecipe.Pattern.Add(PatternValue->AsString());
			}
		}

		const TSharedPtr<FJsonObject>* KeyObject;
		if (JsonObject->TryGetObjectField(TEXT("key"), KeyObject))
		{
			for (const auto& Pair : (*KeyObject)->Values)
			{
				// "item": jedan predmet, ili "items": popis predmeta koji vrijede jednako
				const TArray<EItemType> Items = ParseItemList(Pair.Value->AsObject());
				if (Items.Num() > 0)
				{
					OutRecipe.Key.Add(Pair.Key, Items[0]);
					if (Items.Num() > 1)
					{
						OutRecipe.Alternatives.Add(Items[0], Items);
					}
				}
			}
		}
	}

	return true;
}

TArray<EItemType> UCraftingRecipeRegistry::ParseItemList(const TSharedPtr<FJsonObject>& Object) const
{
	TArray<EItemType> Items;
	if (!Object.IsValid())
	{
		return Items;
	}

	const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
	FString Single;
	if (Object->TryGetArrayField(TEXT("items"), List))
	{
		for (const TSharedPtr<FJsonValue>& Value : *List)
		{
			const EItemType Item = StringToItemType(Value->AsString());
			if (Item != EItemType::None)
			{
				Items.AddUnique(Item);
			}
		}
	}
	else if (Object->TryGetStringField(TEXT("item"), Single))
	{
		const EItemType Item = StringToItemType(Single);
		if (Item != EItemType::None)
		{
			Items.Add(Item);
		}
	}
	return Items;
}

bool UCraftingRecipeRegistry::ParseSmeltingRecipe(const TSharedPtr<FJsonObject>& JsonObject, FSmeltingRecipe& OutRecipe) const
{
	OutRecipe.RecipeId = JsonObject->GetStringField(TEXT("id"));

	const TSharedPtr<FJsonObject>* Ingredient = nullptr;
	if (JsonObject->TryGetObjectField(TEXT("ingredient"), Ingredient))
	{
		OutRecipe.Ingredients = ParseItemList(*Ingredient);
	}

	const TSharedPtr<FJsonObject>* ResultObject = nullptr;
	if (JsonObject->TryGetObjectField(TEXT("result"), ResultObject))
	{
		OutRecipe.Result.ItemType = StringToItemType((*ResultObject)->GetStringField(TEXT("item")));
		int32 Count = 1;
		(*ResultObject)->TryGetNumberField(TEXT("count"), Count);
		OutRecipe.Result.Count = Count;
	}

	int32 CookingTime = 200;
	JsonObject->TryGetNumberField(TEXT("cookingTime"), CookingTime);
	OutRecipe.CookingTime = FMath::Max(CookingTime, 1);

	return !OutRecipe.RecipeId.IsEmpty() && OutRecipe.Ingredients.Num() > 0 && OutRecipe.Result.IsValid();
}

const FSmeltingRecipe* UCraftingRecipeRegistry::FindSmeltingRecipe(EItemType Input, ECookingRecipeType Type) const
{
	if (Input == EItemType::None)
	{
		return nullptr;
	}
	for (const FSmeltingRecipe& Recipe : SmeltingRecipes)
	{
		if (Recipe.Type == Type && Recipe.Ingredients.Contains(Input))
		{
			return &Recipe;
		}
	}
	return nullptr;
}

void UCraftingRecipeRegistry::GetStonecutterRecipes(EItemType Input, TArray<const FStonecutterRecipe*>& Out) const
{
	Out.Reset();
	if (Input == EItemType::None)
	{
		return;
	}
	for (const FStonecutterRecipe& Recipe : StonecutterRecipes)
	{
		if (Recipe.Ingredients.Contains(Input))
		{
			Out.Add(&Recipe);
		}
	}
}

bool UCraftingRecipeRegistry::IsStonecutterInput(EItemType Input) const
{
	return Input != EItemType::None && StonecutterRecipes.ContainsByPredicate(
		[Input](const FStonecutterRecipe& Recipe) { return Recipe.Ingredients.Contains(Input); });
}

const FCraftingRecipe* UCraftingRecipeRegistry::FindMatchingRecipe(const TArray<EItemType>& CraftingGrid, int32 GridSize) const
{
	for (const FCraftingRecipe& Recipe : Recipes)
	{
		// Provjeri da recept odgovara veličini grida
		if (Recipe.GridSize > GridSize)
		{
			continue;
		}

		bool bMatches = false;
		if (Recipe.Type == ECraftingRecipeType::Shapeless)
		{
			bMatches = MatchesShapelessRecipe(Recipe, CraftingGrid);
		}
		else
		{
			bMatches = MatchesShapedRecipe(Recipe, CraftingGrid, GridSize);
		}

		if (bMatches)
		{
			return &Recipe;
		}
	}

	return nullptr;
}

bool UCraftingRecipeRegistry::MatchesShapelessRecipe(const FCraftingRecipe& Recipe, const TArray<EItemType>& CraftingGrid) const
{
	// ShapelessRecipe.matches: svaki predmet u mrezi pripada tocno jednom sastojku i
	// svaki sastojak dobije tocno jedan predmet. Sastojak moze primati vise predmeta
	// (oznaka), pa se trazi pridruzivanje (StackedContents) pretrazivanjem unatrag.
	TArray<EItemType> Placed;
	for (EItemType Item : CraftingGrid)
	{
		if (Item != EItemType::None)
		{
			Placed.Add(Item);
		}
	}
	TArray<const FCraftingIngredient*> Needed;
	for (const FCraftingIngredient& Ingredient : Recipe.Ingredients)
	{
		for (int32 i = 0; i < Ingredient.Count; i++)
		{
			Needed.Add(&Ingredient);
		}
	}
	if (Placed.Num() != Needed.Num())
	{
		return false;
	}

	TArray<bool> Used;
	Used.Init(false, Placed.Num());
	TFunction<bool(int32)> Assign = [&](int32 Index) -> bool
	{
		if (Index == Needed.Num())
		{
			return true;
		}
		for (int32 Slot = 0; Slot < Placed.Num(); Slot++)
		{
			if (!Used[Slot] && Needed[Index]->Accepts(Placed[Slot]))
			{
				Used[Slot] = true;
				if (Assign(Index + 1))
				{
					return true;
				}
				Used[Slot] = false;
			}
		}
		return false;
	};
	return Assign(0);
}

bool UCraftingRecipeRegistry::MatchesShapedRecipe(const FCraftingRecipe& Recipe, const TArray<EItemType>& CraftingGrid, int32 GridSize) const
{
	// Dohvati normalizirani pattern
	TArray<TArray<EItemType>> Pattern = Recipe.GetNormalizedPattern();
	if (Pattern.Num() == 0)
	{
		return false;
	}

	int32 PatternHeight = Pattern.Num();
	int32 PatternWidth = Pattern[0].Num();

	// Pronađi bounding box itema u gridu
	int32 MinRow = GridSize, MaxRow = -1, MinCol = GridSize, MaxCol = -1;
	for (int32 i = 0; i < CraftingGrid.Num(); ++i)
	{
		if (CraftingGrid[i] != EItemType::None)
		{
			int32 Row = i / GridSize;
			int32 Col = i % GridSize;
			MinRow = FMath::Min(MinRow, Row);
			MaxRow = FMath::Max(MaxRow, Row);
			MinCol = FMath::Min(MinCol, Col);
			MaxCol = FMath::Max(MaxCol, Col);
		}
	}

	// Ako grid je prazan, nema matcha
	if (MaxRow < 0)
	{
		return false;
	}

	int32 GridItemWidth = MaxCol - MinCol + 1;
	int32 GridItemHeight = MaxRow - MinRow + 1;

	// Ako dimenzije ne odgovaraju, nema matcha
	if (GridItemWidth != PatternWidth || GridItemHeight != PatternHeight)
	{
		return false;
	}

	// Pokušaj matchati pattern na offsetu (MinCol, MinRow)
	if (TryMatchPatternAtOffset(Recipe, Pattern, CraftingGrid, GridSize, MinCol, MinRow))
	{
		return true;
	}

	// Minecraft (ShapedRecipePattern.matches) prihvaca i zrcalnu sliku uzorka:
	// sjekira se moze sloziti s ostricom na lijevoj ili na desnoj strani
	TArray<TArray<EItemType>> Mirrored = Pattern;
	for (TArray<EItemType>& Row : Mirrored)
	{
		Algo::Reverse(Row);
	}
	return Mirrored != Pattern && TryMatchPatternAtOffset(Recipe, Mirrored, CraftingGrid, GridSize, MinCol, MinRow);
}

bool UCraftingRecipeRegistry::TryMatchPatternAtOffset(
	const FCraftingRecipe& Recipe,
	const TArray<TArray<EItemType>>& Pattern,
	const TArray<EItemType>& CraftingGrid,
	int32 GridSize,
	int32 OffsetX,
	int32 OffsetY) const
{
	int32 PatternHeight = Pattern.Num();
	int32 PatternWidth = Pattern[0].Num();

	// Provjeri da pattern stane u grid
	if (OffsetX + PatternWidth > GridSize || OffsetY + PatternHeight > GridSize)
	{
		return false;
	}

	// Provjeri svaku ćeliju grida
	for (int32 Row = 0; Row < GridSize; ++Row)
	{
		for (int32 Col = 0; Col < GridSize; ++Col)
		{
			int32 GridIndex = Row * GridSize + Col;
			EItemType GridItem = CraftingGrid[GridIndex];

			// Je li ova ćelija unutar patterna?
			bool bInPattern = (Col >= OffsetX && Col < OffsetX + PatternWidth &&
							   Row >= OffsetY && Row < OffsetY + PatternHeight);

			if (bInPattern)
			{
				// Dohvati očekivani item iz patterna
				int32 PatternRow = Row - OffsetY;
				int32 PatternCol = Col - OffsetX;
				EItemType PatternItem = Pattern[PatternRow][PatternCol];

				// Mjesto prima predmet iz recepta ili bilo koju njegovu zamjenu
				if (!Recipe.Accepts(PatternItem, GridItem))
				{
					return false;
				}
			}
			else
			{
				// Izvan patterna - mora biti prazno
				if (GridItem != EItemType::None)
				{
					return false;
				}
			}
		}
	}

	return true;
}

EItemType UCraftingRecipeRegistry::StringToItemType(const FString& ItemName) const
{
	// Refleksijski lookup - pokriva sve EItemType vrijednosti bez rucnog mapiranja
	const UEnum* Enum = StaticEnum<EItemType>();
	const int64 Value = Enum->GetValueByNameString(ItemName);
	if (Value == INDEX_NONE)
	{
		UE_LOG(LogVoxelData, Error, TEXT("StringToItemType: nepoznat item '%s' u receptu"), *ItemName);
		return EItemType::None;
	}
	return static_cast<EItemType>(Value);
}

UCraftingRecipeRegistry* UCraftingRecipeRegistry::Get(const UObject* WorldContextObject)
{
	if (!WorldContextObject)
	{
		return nullptr;
	}

	UWorld* World = WorldContextObject->GetWorld();
	if (!World)
	{
		return nullptr;
	}

	UGameInstance* GameInstance = World->GetGameInstance();
	if (!GameInstance)
	{
		return nullptr;
	}

	return GameInstance->GetSubsystem<UCraftingRecipeRegistry>();
}
