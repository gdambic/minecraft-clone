#include "BlockRegistry.h"
#include "LootTable.h"
#include "BlockBehavior.h"
#include "ItemBehavior.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Texture2D.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "MinecraftClone.h"

namespace
{
	// Zajednicki defaulti - JSON ih navodi samo kad odstupa
	const TCHAR* GDefaultBlockMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** Attenuation za zvukove blokova (radi ga Scripts/import_block_sounds.py) */
	const TCHAR* GBlockSoundAttenuationPath = TEXT("/Game/Audio/SA_BlockSounds.SA_BlockSounds");

	/**
	 * JSON pise citljivu putanju paketa ("/Game/Audio/Blocks/Stone/Hit_1"), a
	 * FSoftObjectPath treba i ime objekta - dopisi ga ako fali.
	 */
	FSoftObjectPath MakeAssetPath(const FString& PackagePath)
	{
		if (PackagePath.Contains(TEXT(".")))
		{
			return FSoftObjectPath(PackagePath);
		}

		FString AssetName;
		PackagePath.Split(TEXT("/"), nullptr, &AssetName, ESearchCase::CaseSensitive, ESearchDir::FromEnd);
		return FSoftObjectPath(FString::Printf(TEXT("%s.%s"), *PackagePath, *AssetName));
	}

	/** Procitaj polje s listom putanja do zvukova iz jednog unosa BlockSounds.json */
	void ReadSoundPaths(const TSharedPtr<FJsonObject>& Entry, const TCHAR* Field,
		TArray<FSoftObjectPath>& OutPaths)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Entry->TryGetArrayField(Field, Values))
		{
			return;
		}

		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString PackagePath;
			if (Value.IsValid() && Value->TryGetString(PackagePath) && !PackagePath.IsEmpty())
			{
				OutPaths.Add(MakeAssetPath(PackagePath));
			}
		}
	}

	/**
	 * Polja bloka koja JsonObjectToUStruct ne zna procitati: boolovi s citljivim
	 * imenom, svojstva stanja, varijante, obris i model (Docs/PLAN_Torches.md).
	 */
	void ReadBlockExtras(const TSharedPtr<FJsonObject>& Entry, FBlockDefinition& Def)
	{
		const FString BlockName = StaticEnum<EBlockType>()->GetNameStringByValue((int64)Def.BlockType);

		Entry->TryGetBoolField(TEXT("requiresTool"), Def.bRequiresTool);
		Entry->TryGetBoolField(TEXT("collision"), Def.bHasCollision);
		Def.bFullCube = Def.bHasCollision;
		Entry->TryGetBoolField(TEXT("fullCube"), Def.bFullCube);
		Entry->TryGetBoolField(TEXT("blocksLight"), Def.bBlocksLight);
		Entry->TryGetBoolField(TEXT("sturdy"), Def.bSturdy);
		Entry->TryGetBoolField(TEXT("randomTicks"), Def.bRandomTicks);
		Entry->TryGetNumberField(TEXT("friction"), Def.Friction);
		Entry->TryGetNumberField(TEXT("containerSize"), Def.ContainerSize);
		FString RecipeType;
		if (Entry->TryGetStringField(TEXT("recipeType"), RecipeType))
		{
			Def.FurnaceRecipeType = RecipeType == TEXT("blasting") ? ECookingRecipeType::Blasting
				: RecipeType == TEXT("smoking") ? ECookingRecipeType::Smoking : ECookingRecipeType::Smelting;
		}

		// "sign": tekst znaka (build_block_data.py, SIGN_TEXT)
		const TSharedPtr<FJsonObject>* SignJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("sign"), SignJson))
		{
			const auto ReadVector3 = [&SignJson](const TCHAR* Field, FVector3f& Out)
			{
				const TArray<TSharedPtr<FJsonValue>>* V = nullptr;
				if ((*SignJson)->TryGetArrayField(Field, V) && V->Num() == 3)
				{
					Out = FVector3f((float)(*V)[0]->AsNumber(), (float)(*V)[1]->AsNumber(), (float)(*V)[2]->AsNumber());
				}
			};
			FSignTextParams& Sign = Def.Sign;
			Sign.bValid = true;
			(*SignJson)->TryGetNumberField(TEXT("lineHeight"), Sign.LineHeight);
			(*SignJson)->TryGetNumberField(TEXT("maxWidth"), Sign.MaxWidth);
			(*SignJson)->TryGetNumberField(TEXT("textScale"), Sign.TextScale);
			ReadVector3(TEXT("renderOrigin"), Sign.RenderOrigin);
			ReadVector3(TEXT("renderOffset"), Sign.RenderOffset);
			ReadVector3(TEXT("textOffset"), Sign.TextOffset);
			(*SignJson)->TryGetStringField(TEXT("editTitle"), Sign.EditTitle);
			(*SignJson)->TryGetStringField(TEXT("guiTexture"), Sign.GuiTexture);
		}
		Entry->TryGetBoolField(TEXT("supportsCenter"), Def.bSupportsCenter);
		FString Stripped;
		if (Entry->TryGetStringField(TEXT("strippedBlock"), Stripped))
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Stripped);
			Def.StrippedBlock = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
		}
		const TSharedPtr<FJsonObject>* Weathering = nullptr;
		if (Entry->TryGetObjectField(TEXT("weathering"), Weathering))
		{
			int32 Age = -1;
			(*Weathering)->TryGetNumberField(TEXT("age"), Age);
			Def.WeatheringAge = (int8)Age;
			(*Weathering)->TryGetNumberField(TEXT("chance"), Def.WeatheringChance);
			FString Next;
			if ((*Weathering)->TryGetStringField(TEXT("next"), Next))
			{
				const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Next);
				Def.WeatheringNext = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
			}
		}
		FString Waxed;
		if (Entry->TryGetStringField(TEXT("waxedBlock"), Waxed))
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Waxed);
			Def.WaxedBlock = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
		}
		FString Potted;
		if (Entry->TryGetStringField(TEXT("pottedPlant"), Potted))
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Potted);
			Def.PottedPlant = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
		}
		const TArray<TSharedPtr<FJsonValue>>* ShatterTools = nullptr;
		if (Entry->TryGetArrayField(TEXT("shatterTools"), ShatterTools))
		{
			for (const TSharedPtr<FJsonValue>& Tool : *ShatterTools)
			{
				const int64 Value = StaticEnum<EItemType>()->GetValueByNameString(Tool->AsString());
				if (Value != INDEX_NONE)
				{
					Def.ShatterTools.Add((EItemType)Value);
				}
			}
		}
		FString CrackedGroup;
		if (Entry->TryGetStringField(TEXT("crackedSoundGroup"), CrackedGroup))
		{
			const int64 Value = StaticEnum<EBlockSoundGroup>()->GetValueByNameString(CrackedGroup);
			Def.CrackedSoundGroup = Value == INDEX_NONE ? EBlockSoundGroup::None : (EBlockSoundGroup)Value;
		}
		FString Carved;
		if (Entry->TryGetStringField(TEXT("shearsCarve"), Carved))
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Carved);
			Def.ShearsCarveBlock = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
		}
		const TSharedPtr<FJsonObject>* BoneMealJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("bonemeal"), BoneMealJson))
		{
			const FString Kind = (*BoneMealJson)->GetStringField(TEXT("type"));
			Def.BoneMeal.Type = Kind == TEXT("Grass") ? EBoneMealType::Grass
				: Kind == TEXT("Grow") ? EBoneMealType::Grow
				: Kind == TEXT("Spread") ? EBoneMealType::Spread
				: Kind == TEXT("Drop") ? EBoneMealType::Drop
				: Kind == TEXT("Below") ? EBoneMealType::Below
				: Kind == TEXT("Age") ? EBoneMealType::Age
				: Kind == TEXT("Feature") ? EBoneMealType::Feature
				: Kind == TEXT("Segment") ? EBoneMealType::Segment
				: Kind == TEXT("Multiface") ? EBoneMealType::Multiface
				: Kind == TEXT("HangingMoss") ? EBoneMealType::HangingMoss
				: Kind == TEXT("MossyCarpet") ? EBoneMealType::MossyCarpet
				: Kind == TEXT("Cocoa") ? EBoneMealType::Cocoa
				: Kind == TEXT("CaveVines") ? EBoneMealType::CaveVines
				: Kind == TEXT("Bamboo") ? EBoneMealType::Bamboo
				: Kind == TEXT("BambooSapling") ? EBoneMealType::BambooSapling
				: Kind == TEXT("BigDripleaf") ? EBoneMealType::BigDripleaf
				: Kind == TEXT("BigDripleafStem") ? EBoneMealType::BigDripleafStem
				: Kind == TEXT("SmallDripleaf") ? EBoneMealType::SmallDripleaf : EBoneMealType::None;
			FString Grown;
			if ((*BoneMealJson)->TryGetStringField(TEXT("block"), Grown))
			{
				// Blok kojeg igra jos nema (viseci korijen) gasi pravilo dok ne dode
				const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Grown);
				Def.BoneMeal.Block = Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
				if (Def.BoneMeal.Block == EBlockType::Air)
				{
					Def.BoneMeal.Type = EBoneMealType::None;
				}
			}
			const TSharedPtr<FJsonObject>* Properties = nullptr;
			if ((*BoneMealJson)->TryGetObjectField(TEXT("properties"), Properties))
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Property : (*Properties)->Values)
				{
					Def.BoneMeal.Properties.Add(Property.Key, Property.Value->AsString());
				}
			}
			if (Def.BoneMeal.Type == EBoneMealType::Feature)
			{
				// VegetationPatchConfiguration iz jara (build_block_data.py bonemeal_feature)
				const TSharedPtr<FJsonObject>& Json = *BoneMealJson;
				FBoneMealFeature& Feature = Def.BoneMeal.Feature;
				const auto BlockByName = [](const FString& Name)
				{
					const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name);
					return Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
				};
				const auto Range = [&Json](const TCHAR* Field, FIntPoint& Out)
				{
					const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
					if (Json->TryGetArrayField(Field, Values) && Values->Num() == 2)
					{
						Out = FIntPoint((int32)(*Values)[0]->AsNumber(), (int32)(*Values)[1]->AsNumber());
					}
				};
				Feature.Ground = BlockByName(Json->GetStringField(TEXT("ground")));
				Feature.ReplaceableTag = Json->GetStringField(TEXT("replaceable"));
				Range(TEXT("depth"), Feature.Depth);
				Range(TEXT("xzRadius"), Feature.XZRadius);
				Feature.ExtraBottomBlockChance = (float)Json->GetNumberField(TEXT("extraBottomBlockChance"));
				Feature.ExtraEdgeColumnChance = (float)Json->GetNumberField(TEXT("extraEdgeColumnChance"));
				Feature.VerticalRange = (int32)Json->GetNumberField(TEXT("verticalRange"));
				Feature.VegetationChance = (float)Json->GetNumberField(TEXT("vegetationChance"));
				const TArray<TSharedPtr<FJsonValue>>* Entries = nullptr;
				if (Json->TryGetArrayField(TEXT("vegetation"), Entries))
				{
					for (const TSharedPtr<FJsonValue>& Value : *Entries)
					{
						const TSharedPtr<FJsonObject> Plant = Value->AsObject();
						FBoneMealVegetation& Out = Feature.Vegetation.AddDefaulted_GetRef();
						// Blok kojeg igra jos nema (blijedi mahovinasti tepih, dio 6e) zadrzi tezinu, a ne postavi se
						Out.Block = BlockByName(Plant->GetStringField(TEXT("block")));
						Out.Weight = (int32)Plant->GetNumberField(TEXT("weight"));
						const TSharedPtr<FJsonObject>* PlantProperties = nullptr;
						if (Plant->TryGetObjectField(TEXT("properties"), PlantProperties))
						{
							for (const TPair<FString, TSharedPtr<FJsonValue>>& Property : (*PlantProperties)->Values)
							{
								Out.Properties.Add(Property.Key, Property.Value->AsString());
							}
						}
					}
				}
				if (Feature.Ground == EBlockType::Air)
				{
					Def.BoneMeal.Type = EBoneMealType::None;
				}
			}
		}
		Entry->TryGetStringField(TEXT("placeOnTag"), Def.PlaceOnTag);
		Entry->TryGetBoolField(TEXT("replaceable"), Def.bReplaceable);
		const TSharedPtr<FJsonObject>* PlantOffset = nullptr;
		if (Entry->TryGetObjectField(TEXT("offset"), PlantOffset))
		{
			Def.OffsetType = (*PlantOffset)->GetStringField(TEXT("type")) == TEXT("XYZ") ? 2 : 1;
			(*PlantOffset)->TryGetNumberField(TEXT("maxHorizontal"), Def.MaxHorizontalOffset);
			(*PlantOffset)->TryGetNumberField(TEXT("maxVertical"), Def.MaxVerticalOffset);
		}
		Entry->TryGetBoolField(TEXT("shapeOffset"), Def.bShapeOffset);
		const TArray<TSharedPtr<FJsonValue>>* PlaceOn = nullptr;
		if (Entry->TryGetArrayField(TEXT("placeOn"), PlaceOn))
		{
			for (const TSharedPtr<FJsonValue>& Name : *PlaceOn)
			{
				const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name->AsString());
				if (Value != INDEX_NONE)
				{
					Def.PlaceOn.Add((EBlockType)Value);
				}
			}
		}

		// "properties": { "facing": ["north", "south", "west", "east"] }
		const TSharedPtr<FJsonObject>* Properties = nullptr;
		if (Entry->TryGetObjectField(TEXT("properties"), Properties))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Properties)->Values)
			{
				FBlockStateProperty Property;
				Property.Name = Pair.Key;
				const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
				if (Pair.Value.IsValid() && Pair.Value->TryGetArray(Values))
				{
					for (const TSharedPtr<FJsonValue>& Value : *Values)
					{
						Property.Values.Add(Value->AsString());
					}
				}
				if (Property.Values.Num() > 0)
				{
					Def.StateProperties.Add(Property);
				}
			}
			if (Def.GetNumStates() > 65535)
			{
				UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' ima vise od 65535 stanja - svojstva odbacena"), *BlockName);
				Def.StateProperties.Reset();
			}

			// Ruka svakog svojstva (BlockStateProperties) i polozaj u broju stanja
			int32 Multiplier = 1;
			for (FBlockStateProperty& Property : Def.StateProperties)
			{
				Property.Multiplier = Multiplier;
				Multiplier *= Property.Values.Num();
				Property.Property = FBlockProperty::Find(Property.Name, Property.Values);
				if (!Property.Property)
				{
					UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' ima nepoznato svojstvo '%s' [%s] - nema ga u BlockStateProperties"),
						*BlockName, *Property.Name, *FString::Join(Property.Values, TEXT(", ")));
					continue;
				}
				Property.FromPropertyIndex.Init(INDEX_NONE, Property.Property->GetValueNames().Num());
				for (const FString& Value : Property.Values)
				{
					const int32 PropertyIndex = Property.Property->IndexOfValueName(Value);
					Property.FromPropertyIndex[PropertyIndex] = (int8)Property.ToPropertyIndex.Num();
					Property.ToPropertyIndex.Add((int8)PropertyIndex);
				}
			}
		}

		// "model" (prvi, bez imena) i "models": { "ime": { model }, ... } - modeli na koje se
		// pozivaju "variants" i "multipart"
		TMap<FString, int32> ModelNames;
		const auto AddModel = [&Def, &ModelNames, &BlockName](const FString& Name, const TSharedPtr<FJsonObject>& Json)
		{
			TSharedPtr<FBlockModel> Model = MakeShared<FBlockModel>();
			FString Error;
			if (BlockModel::Parse(Json, *Model, Error))
			{
				ModelNames.Add(Name, Def.Models.Add(Model));
			}
			else
			{
				UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' - %s"), *BlockName, *Error);
			}
		};
		const TSharedPtr<FJsonObject>* ModelJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("model"), ModelJson))
		{
			AddModel(FString(), *ModelJson);
		}
		const TSharedPtr<FJsonObject>* ModelsJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("models"), ModelsJson))
		{
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*ModelsJson)->Values)
			{
				const TSharedPtr<FJsonObject>* Named = nullptr;
				if (Pair.Value.IsValid() && Pair.Value->TryGetObject(Named))
				{
					AddModel(Pair.Key, *Named);
				}
			}
		}
		if (Def.Models.Num() > 0)
		{
			Def.Model = Def.Models[0];
		}
		Def.ModelIndexByName = ModelNames;
		const TArray<TSharedPtr<FJsonValue>>* LidPivot = nullptr;
		if (Entry->TryGetArrayField(TEXT("chestLidPivot"), LidPivot) && LidPivot->Num() == 3)
		{
			Def.ChestLidPivot = FVector3f((float)(*LidPivot)[0]->AsNumber(), (float)(*LidPivot)[1]->AsNumber(), (float)(*LidPivot)[2]->AsNumber());
		}
		const TArray<TSharedPtr<FJsonValue>>* BellPivot = nullptr;
		if (Entry->TryGetArrayField(TEXT("bellPivot"), BellPivot) && BellPivot->Num() == 3)
		{
			Def.BellPivot = FVector3f((float)(*BellPivot)[0]->AsNumber(), (float)(*BellPivot)[1]->AsNumber(), (float)(*BellPivot)[2]->AsNumber());
		}

		// Zakret modela kao u blockstates JSON-u: prvo oko Minecraftove osi x (istok),
		// pa oko okomite osi. Za x = 90 donja strana modela dode na juznu stranu celije
		// (blockstates/lever.json: face=wall,facing=north), dakle nas +Z ide u -Y.
		const auto ModelRotation = [](double Pitch, double Yaw)
		{
			const float PitchRad = FMath::DegreesToRadians((float)Pitch);
			const float C = FMath::Cos(PitchRad);
			const float S = FMath::Sin(PitchRad);
			const FQuat AroundX(FMatrix(FVector(1., 0., 0.), FVector(0., C, S), FVector(0., -S, C), FVector::ZeroVector));
			return FQuat(FRotator(0., Yaw, 0.)) * AroundX;
		};

		// "variants": { "facing=east": { "yaw": 0 }, ... } - kao Minecraftov blockstates JSON
		const TSharedPtr<FJsonObject>* Variants = nullptr;
		// Varijanta s "uvlock": model se zakrene unaprijed (tekstura ostaje poravnata sa svijetom),
		// pa stanje nema zakreta; isti model i zakret dijele zakrenuti model
		TMap<FString, int32> UvLockModels;
		if (Entry->TryGetObjectField(TEXT("variants"), Variants))
		{
			Def.StateYaw.Init(0.f, Def.GetNumStates());
			Def.StateTransform.Init(FTransform::Identity, Def.GetNumStates());
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Variants)->Values)
			{
				const TSharedPtr<FJsonObject>* Variant = nullptr;
				if (!Pair.Value.IsValid() || !Pair.Value->TryGetObject(Variant))
				{
					continue;
				}

				// Kljuc "svojstvo=vrijednost[,svojstvo=vrijednost]" -> indeks stanja
				uint16 KeyState = 0;
				bool bKeyOk = true;
				TArray<FString> Parts;
				Pair.Key.ParseIntoArray(Parts, TEXT(","));
				TArray<TPair<FString, FString>> KeyValues;
				for (const FString& Part : Parts)
				{
					FString Name, Value;
					if (!Part.Split(TEXT("="), &Name, &Value) || Def.GetValueName(0, Name).IsEmpty())
					{
						bKeyOk = false;
						break;
					}
					const uint16 Before = KeyState;
					KeyState = Def.SetValueByName(KeyState, Name, Value);
					bKeyOk &= KeyState != Before || Def.GetValueName(KeyState, Name) == Value;
					KeyValues.Emplace(Name, Value);
				}
				if (!bKeyOk)
				{
					UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' ima nepoznatu varijantu '%s'"), *BlockName, *Pair.Key);
					continue;
				}

				// Kljuc koji ne navodi sva svojstva (spiljske vrijeze: samo berries, vrata bez powered) vrijedi za sva
				// stanja s tim vrijednostima, kao Minecraftov BlockModelDefinition
				TArray<uint16> Matches;
				for (int32 Candidate = 0; Candidate < Def.GetNumStates(); Candidate++)
				{
					bool bMatch = true;
					for (const TPair<FString, FString>& KeyValue : KeyValues)
					{
						bMatch &= Def.GetValueName((uint16)Candidate, KeyValue.Key) == KeyValue.Value;
					}
					if (bMatch)
					{
						Matches.Add((uint16)Candidate);
					}
				}
				for (const uint16 State : Matches)
				{
					double Yaw = 0.0;
					(*Variant)->TryGetNumberField(TEXT("yaw"), Yaw);
					Def.StateYaw[State] = (float)Yaw;

					double Pitch = 0.0;
					(*Variant)->TryGetNumberField(TEXT("x"), Pitch);

					// Model stanja ("model": ime iz "models"); bez njega stanje koristi prvi model
					FString ModelName;
					if ((*Variant)->TryGetStringField(TEXT("model"), ModelName))
					{
						if (const int32* ModelIndex = ModelNames.Find(ModelName))
						{
							if (Def.StateModel.Num() == 0)
							{
								Def.StateModel.Init(0, Def.GetNumStates());
							}
							Def.StateModel[State] = (uint16)*ModelIndex;
						}
						else
						{
							UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s', varijanta '%s' - nepoznat model '%s'"), *BlockName, *Pair.Key, *ModelName);
						}
					}

					bool bUvLock = false;
					(*Variant)->TryGetBoolField(TEXT("uvlock"), bUvLock);
					if (bUvLock && (Pitch != 0.0 || Yaw != 0.0) && Def.Models.Num() > 0)
					{
						if (Def.StateModel.Num() == 0)
						{
							Def.StateModel.Init(0, Def.GetNumStates());
						}
						const int32 BaseModel = Def.StateModel[State];
						const FString Key = FString::Printf(TEXT("%d:%d:%d"), BaseModel, FMath::RoundToInt32(Pitch), FMath::RoundToInt32(Yaw));
						int32* Baked = UvLockModels.Find(Key);
						if (!Baked)
						{
							TSharedPtr<FBlockModel> Rotated = MakeShared<FBlockModel>();
							BlockModel::AppendRotated(*Rotated, *Def.Models[BaseModel], ModelRotation(Pitch, Yaw), /*bUvLock=*/true);
							Rotated->Shape = Def.Models[BaseModel]->Shape;
							Rotated->bHasShape = Def.Models[BaseModel]->bHasShape;
							Baked = &UvLockModels.Add(Key, Def.Models.Add(Rotated));
						}
						Def.StateModel[State] = (uint16)*Baked;
						Pitch = 0.0;
						Yaw = 0.0;
						Def.StateYaw[State] = 0.f;
					}

					// Varijanta s vlastitim obrisom (znak): Minecraftov obris stanja se ne zakrece sa
					// stanjem (stojeci znak zakrenut za 22.5 stupnjeva ima isti obris), pa se model zakrene
					// unaprijed, a obris stanja je zadan u celiji, u Minecraftovim pikselima
					const TArray<TSharedPtr<FJsonValue>>* VariantShape = nullptr;
					if ((*Variant)->TryGetArrayField(TEXT("shape"), VariantShape) && VariantShape->Num() == 6 && Def.Models.Num() > 0)
					{
						if (Def.StateModel.Num() == 0)
						{
							Def.StateModel.Init(0, Def.GetNumStates());
						}
						const FVector A = BlockModel::McToLocal(FVector3f((float)(*VariantShape)[0]->AsNumber(), (float)(*VariantShape)[1]->AsNumber(), (float)(*VariantShape)[2]->AsNumber()), 1.f);
						const FVector B = BlockModel::McToLocal(FVector3f((float)(*VariantShape)[3]->AsNumber(), (float)(*VariantShape)[4]->AsNumber(), (float)(*VariantShape)[5]->AsNumber()), 1.f);
						const FBox StateShape(A.ComponentMin(B), A.ComponentMax(B));
						const int32 BaseModel = Def.StateModel[State];
						const FString Key = FString::Printf(TEXT("shape:%d:%g:%g:%s:%s"), BaseModel, Pitch, Yaw, *StateShape.Min.ToString(), *StateShape.Max.ToString());
						int32* Baked = UvLockModels.Find(Key);
						if (!Baked)
						{
							TSharedPtr<FBlockModel> Rotated = MakeShared<FBlockModel>();
							BlockModel::AppendRotated(*Rotated, *Def.Models[BaseModel], ModelRotation(Pitch, Yaw));
							Rotated->Shape = StateShape;
							Rotated->bHasShape = true;
							Baked = &UvLockModels.Add(Key, Def.Models.Add(Rotated));
						}
						Def.StateModel[State] = (uint16)*Baked;
						if (Def.StateBakedYaw.Num() == 0)
						{
							Def.StateBakedYaw.Init(0.f, Def.GetNumStates());
						}
						Def.StateBakedYaw[State] = (float)Yaw;
						Pitch = 0.0;
						Yaw = 0.0;
						Def.StateYaw[State] = 0.f;
					}

					FVector Offset = FVector::ZeroVector;
					const TArray<TSharedPtr<FJsonValue>>* OffsetJson = nullptr;
					if ((*Variant)->TryGetArrayField(TEXT("offset"), OffsetJson) && OffsetJson->Num() == 3)
					{
						// Minecraftove osi (x, y gore, z) -> nase (X, Y, Z gore), pikseli -> blok
						Offset = FVector((*OffsetJson)[0]->AsNumber(), (*OffsetJson)[2]->AsNumber(), (*OffsetJson)[1]->AsNumber()) / 16.0;
					}
					Def.StateTransform[State] = FTransform(ModelRotation(Pitch, Yaw), Offset);

					// Svjetlo i inacica izgleda po stanju (pec koja gori); nizovi nastaju tek kad ih neka varijanta zada
					double Light = 0.0;
					if ((*Variant)->TryGetNumberField(TEXT("lightLevel"), Light))
					{
						if (Def.StateLightLevel.Num() == 0)
						{
							Def.StateLightLevel.Init((uint8)FMath::Clamp(Def.LightLevel, 0, 15), Def.GetNumStates());
						}
						Def.StateLightLevel[State] = (uint8)FMath::Clamp((int32)Light, 0, 15);
					}
					double Look = 0.0;
					if ((*Variant)->TryGetNumberField(TEXT("variant"), Look))
					{
						if (Def.StateVariant.Num() == 0)
						{
							Def.StateVariant.Init(0.f, Def.GetNumStates());
						}
						Def.StateVariant[State] = (float)Look;
					}
				}
			}
		}

		// "collision": { "kljuc stanja": [[x1, y1, z1, x2, y2, z2], ...] } - Minecraftova kolizija
		// u svijetu; u prostor modela se vraca obrnutim zakretom stanja (mesh je zakrenut instancom)
		const TSharedPtr<FJsonObject>* CollisionJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("collision"), CollisionJson))
		{
			Def.StateCollision.SetNum(Def.GetNumStates());
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*CollisionJson)->Values)
			{
				uint16 State = 0;
				TArray<FString> Parts;
				Pair.Key.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Part : Parts)
				{
					FString Name, Value;
					if (Part.Split(TEXT("="), &Name, &Value))
					{
						State = Def.SetValueByName(State, Name, Value);
					}
				}
				const FQuat Inverse = Def.StateTransform.IsValidIndex(State) ? Def.StateTransform[State].GetRotation().Inverse() : FQuat::Identity;
				TArray<FBox>& Boxes = Def.StateCollision[State];
				Boxes.Reset();
				for (const TSharedPtr<FJsonValue>& BoxJson : Pair.Value->AsArray())
				{
					const TArray<TSharedPtr<FJsonValue>>& V = BoxJson->AsArray();
					if (V.Num() != 6)
					{
						continue;
					}
					const FVector A = Inverse.RotateVector(BlockModel::McToLocal(FVector3f((float)V[0]->AsNumber(), (float)V[1]->AsNumber(), (float)V[2]->AsNumber()), 1.f));
					const FVector B = Inverse.RotateVector(BlockModel::McToLocal(FVector3f((float)V[3]->AsNumber(), (float)V[4]->AsNumber(), (float)V[5]->AsNumber()), 1.f));
					Boxes.Add(FBox(A.ComponentMin(B), A.ComponentMax(B)));
				}
			}
		}

		// "centerSupport": { "kljuc stanja": "du" } - sredina donje i gornje stranice kao oslonac po stanju
		const TSharedPtr<FJsonObject>* CenterJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("centerSupport"), CenterJson))
		{
			Def.StateCenterSupport.Init(0, Def.GetNumStates());
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*CenterJson)->Values)
			{
				uint16 State = 0;
				TArray<FString> Parts;
				Pair.Key.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Part : Parts)
				{
					FString Name, Value;
					if (Part.Split(TEXT("="), &Name, &Value))
					{
						State = Def.SetValueByName(State, Name, Value);
					}
				}
				const FString Bits = Pair.Value->AsString();
				if (Def.StateCenterSupport.IsValidIndex(State) && Bits.Len() == 2)
				{
					Def.StateCenterSupport[State] = (Bits[0] == TEXT('1') ? 1 : 0) | (Bits[1] == TEXT('1') ? 2 : 0);
				}
			}
		}

		// "stateShapes": { "kljuc stanja": [x1, y1, z1, x2, y2, z2] } - obris svakog stanja (latice, lisaj)
		const TSharedPtr<FJsonObject>* StateShapesJson = nullptr;
		if (Entry->TryGetObjectField(TEXT("stateShapes"), StateShapesJson))
		{
			Def.StateShapes.Init(FBox(ForceInit), Def.GetNumStates());
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*StateShapesJson)->Values)
			{
				uint16 State = 0;
				TArray<FString> Parts;
				Pair.Key.ParseIntoArray(Parts, TEXT(","));
				for (const FString& Part : Parts)
				{
					FString Name, Value;
					if (Part.Split(TEXT("="), &Name, &Value))
					{
						State = Def.SetValueByName(State, Name, Value);
					}
				}
				const TArray<TSharedPtr<FJsonValue>>& V = Pair.Value->AsArray();
				if (V.Num() == 6 && Def.StateShapes.IsValidIndex(State))
				{
					const FVector A = BlockModel::McToLocal(FVector3f((float)V[0]->AsNumber(), (float)V[1]->AsNumber(), (float)V[2]->AsNumber()), 1.f);
					const FVector B = BlockModel::McToLocal(FVector3f((float)V[3]->AsNumber(), (float)V[4]->AsNumber(), (float)V[5]->AsNumber()), 1.f);
					Def.StateShapes[State] = FBox(A.ComponentMin(B), A.ComponentMax(B));
				}
			}
		}

		// "shape": [x1, y1, z1, x2, y2, z2] u Minecraftovim pikselima celije
		const TArray<TSharedPtr<FJsonValue>>* Shape = nullptr;
		if (Entry->TryGetArrayField(TEXT("shape"), Shape))
		{
			if (Shape->Num() == 6)
			{
				const FVector A = BlockModel::McToLocal(FVector3f((float)(*Shape)[0]->AsNumber(), (float)(*Shape)[1]->AsNumber(), (float)(*Shape)[2]->AsNumber()), 1.f);
				const FVector B = BlockModel::McToLocal(FVector3f((float)(*Shape)[3]->AsNumber(), (float)(*Shape)[4]->AsNumber(), (float)(*Shape)[5]->AsNumber()), 1.f);
				Def.Shape = FBox(A.ComponentMin(B), A.ComponentMax(B));
				Def.bHasShape = true;
			}
			else
			{
				UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' - 'shape' treba 6 brojeva"), *BlockName);
			}
		}

		// "multipart": [ { "when": { "north": "true" }, "apply": { "model": "side", "yaw": 0 } }, ... ]
		// - kao Minecraftov blockstates JSON: stanje dobije sve dijelove ciji uvjet zadovoljava.
		// Za svaku razlicitu kombinaciju dijelova slaze se jedan model, pa celija i dalje
		// ima jednu instancu jednog mesha.
		const TArray<TSharedPtr<FJsonValue>>* Multipart = nullptr;
		if (Entry->TryGetArrayField(TEXT("multipart"), Multipart))
		{
			struct FPart
			{
				TSharedPtr<FJsonObject> When;
				int32 Model = INDEX_NONE;
				double Pitch = 0.0;
				double Yaw = 0.0;
				bool bUvLock = false;
			};
			TArray<FPart> Parts;
			for (const TSharedPtr<FJsonValue>& Value : *Multipart)
			{
				const TSharedPtr<FJsonObject>* PartJson = nullptr;
				const TSharedPtr<FJsonObject>* Apply = nullptr;
				FString ModelName;
				if (!Value.IsValid() || !Value->TryGetObject(PartJson) || !(*PartJson)->TryGetObjectField(TEXT("apply"), Apply)
					|| !(*Apply)->TryGetStringField(TEXT("model"), ModelName) || !ModelNames.Contains(ModelName))
				{
					UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' - dio 'multipart' nema 'apply' s poznatim modelom"), *BlockName);
					continue;
				}
				FPart Part;
				Part.Model = ModelNames[ModelName];
				(*Apply)->TryGetNumberField(TEXT("x"), Part.Pitch);
				(*Apply)->TryGetNumberField(TEXT("yaw"), Part.Yaw);
				(*Apply)->TryGetBoolField(TEXT("uvlock"), Part.bUvLock);
				const TSharedPtr<FJsonObject>* When = nullptr;
				if ((*PartJson)->TryGetObjectField(TEXT("when"), When))
				{
					Part.When = *When;
				}
				Parts.Add(Part);
			}

			// Uvjet: sva navedena svojstva imaju jednu od vrijednosti ("a|b"); "OR" i
			// "AND" su popisi takvih uvjeta
			TFunction<bool(const TSharedPtr<FJsonObject>&, uint16)> Matches;
			Matches = [&Def, &Matches](const TSharedPtr<FJsonObject>& When, uint16 State)
			{
				for (const TPair<FString, TSharedPtr<FJsonValue>>& Condition : When->Values)
				{
					const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
					if ((Condition.Key == TEXT("OR") || Condition.Key == TEXT("AND")) && Condition.Value->TryGetArray(List))
					{
						const bool bAny = Condition.Key == TEXT("OR");
						bool bResult = !bAny;
						for (const TSharedPtr<FJsonValue>& Item : *List)
						{
							const TSharedPtr<FJsonObject>* Sub = nullptr;
							const bool bSub = Item.IsValid() && Item->TryGetObject(Sub) && Matches(*Sub, State);
							bResult = bAny ? (bResult || bSub) : (bResult && bSub);
						}
						if (!bResult)
						{
							return false;
						}
						continue;
					}
					TArray<FString> Allowed;
					Condition.Value->AsString().ParseIntoArray(Allowed, TEXT("|"));
					if (!Allowed.Contains(Def.GetValueName(State, Condition.Key)))
					{
						return false;
					}
				}
				return true;
			};

			TMap<FString, int32> Composites;
			Def.StateModel.Init(0, Def.GetNumStates());
			for (int32 State = 0; State < Def.GetNumStates(); State++)
			{
				FString Signature;
				TArray<const FPart*> Active;
				for (const FPart& Part : Parts)
				{
					if (!Part.When.IsValid() || Matches(Part.When, (uint16)State))
					{
						Active.Add(&Part);
						Signature += FString::Printf(TEXT("%d:%d:%d:%d;"), Part.Model, FMath::RoundToInt32(Part.Pitch), FMath::RoundToInt32(Part.Yaw), Part.bUvLock ? 1 : 0);
					}
				}
				if (Active.Num() == 0)
				{
					continue;
				}
				int32* Existing = Composites.Find(Signature);
				if (!Existing)
				{
					TSharedPtr<FBlockModel> Composite = MakeShared<FBlockModel>();
					for (const FPart* Part : Active)
					{
						BlockModel::AppendRotated(*Composite, *Def.Models[Part->Model], ModelRotation(Part->Pitch, Part->Yaw), Part->bUvLock);
					}
					Existing = &Composites.Add(Signature, Def.Models.Add(Composite));
				}
				Def.StateModel[State] = (uint16)*Existing;
			}
		}
	}

	/** Ucitaj Content/Data/<FileName> i deserijaliziraj kao JSON array. */
	bool LoadJsonArrayFromContentData(const FString& FileName, TArray<TSharedPtr<FJsonValue>>& OutEntries)
	{
		const FString FullPath = FPaths::ProjectContentDir() / TEXT("Data") / FileName;

		FString JsonString;
		if (!FFileHelper::LoadFileToString(JsonString, *FullPath))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: ne mogu ucitati %s - svi tipovi ce dobiti fallback definicije"), *FullPath);
			return false;
		}

		TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(JsonString);
		if (!FJsonSerializer::Deserialize(Reader, OutEntries))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: neispravan JSON u %s - svi tipovi ce dobiti fallback definicije"), *FullPath);
			return false;
		}

		return true;
	}

	/**
	 * Dodaj unose iz Content/Data/Generated/<FileName> (pise ih Scripts/build_block_data.py
	 * iz Minecrafta) iza rucno pisanih. Datoteke smije i ne biti.
	 */
	void AppendGeneratedEntries(const FString& FileName, TArray<TSharedPtr<FJsonValue>>& InOutEntries)
	{
		const FString Generated = TEXT("Generated/") + FileName;
		TArray<TSharedPtr<FJsonValue>> Entries;
		if (FPaths::FileExists(FPaths::ProjectContentDir() / TEXT("Data") / Generated)
			&& LoadJsonArrayFromContentData(Generated, Entries))
		{
			InOutEntries.Append(Entries);
		}
	}
}

void UBlockRegistry::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	LoadBlocksFromJson();
	LoadItemsFromJson();
	LoadBiomesFromJson();
	LoadBlockSoundsFromJson();
	LoadBlockTagsFromJson();
	LoadItemTagsFromJson();
	LoadItemComponentsFromJson();
	LoadLootTablesFromJson();
	LoadUseSoundsFromJson();
	LoadCompostablesFromJson();

	// Fallback nakon oba loadera - rupa u JSON-u ne smije znaciti rupu u igri
	RegisterFallbackBlocks();
	RegisterFallbackItems();

	// FlowerPotBlock: svaka tegla s biljkom upise se pod svoju biljku (POTTED_BY_CONTENT)
	for (const TPair<EBlockType, FBlockDefinition>& Pair : BlockDefinitions)
	{
		if (Pair.Value.PottedPlant != EBlockType::Air)
		{
			PottedByContent.Add(Pair.Value.PottedPlant, Pair.Key);
		}
	}
	// WeatheringCopper.PREVIOUS_BY_BLOCK i HoneycombItem.WAX_OFF_BY_BLOCK su obrnute tablice NEXT_BY_BLOCK i WAXABLES
	for (TPair<EBlockType, FBlockDefinition>& Pair : BlockDefinitions)
	{
		if (FBlockDefinition* Next = Pair.Value.WeatheringNext != EBlockType::Air ? BlockDefinitions.Find(Pair.Value.WeatheringNext) : nullptr)
		{
			Next->WeatheringPrevious = Pair.Key;
		}
		if (FBlockDefinition* Waxed = Pair.Value.WaxedBlock != EBlockType::Air ? BlockDefinitions.Find(Pair.Value.WaxedBlock) : nullptr)
		{
			Waxed->UnwaxedBlock = Pair.Key;
		}
	}

	// Ponasanje dobiva svoju definiciju tek sada, kad se definicije vise ne sele (fallback blok dobiva osnovu)
	for (TPair<EBlockType, FBlockDefinition>& Pair : BlockDefinitions)
	{
		if (!Pair.Value.BlockBehavior.IsValid())
		{
			Pair.Value.BlockBehavior = FBlockBehavior::Create(Pair.Value.Behavior, nullptr);
		}
		Pair.Value.BlockBehavior->Bind(Pair.Value);
	}

	// Ponasanje predmeta: po imenu iz podataka, inace BlockItem za predmet koji postavlja blok
	for (TPair<EItemType, FItemDefinition>& Pair : ItemDefinitions)
	{
		Pair.Value.ItemBehavior = FItemBehavior::Create(Pair.Value.BehaviorName, CanItemBePlaced(Pair.Key));
	}

	StateCache = MakeUnique<FBlockStateCache>();
	StateCache->Build(BlockDefinitions);

	UE_LOG(LogVoxelData, Log, TEXT("BlockRegistry: Initialized with %d blocks, %d items, %d biomes, %d sound grupa and %d tablica plijena"),
		BlockDefinitions.Num(), ItemDefinitions.Num(), BiomeDefinitions.Num(), BlockSoundSets.Num(), LootTables.Num());
}

void UBlockRegistry::RegisterBlock(const FBlockDefinition& Definition)
{
	if (Definition.BlockType == EBlockType::Air)
	{
		return;
	}

	BlockDefinitions.Add(Definition.BlockType, Definition);

	// Dodaj u cache mape
	if (Definition.DropItemType != EItemType::None)
	{
		BlockToItemMap.Add(Definition.BlockType, Definition.DropItemType);
	}

	if (Definition.PlaceableFromItem != EItemType::None)
	{
		ItemToBlockMap.Add(Definition.PlaceableFromItem, Definition.BlockType);
	}
}

void UBlockRegistry::RegisterItem(const FItemDefinition& Definition)
{
	if (Definition.ItemType == EItemType::None)
	{
		return;
	}

	ItemDefinitions.Add(Definition.ItemType, Definition);
}

void UBlockRegistry::LoadBlocksFromJson()
{
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (!LoadJsonArrayFromContentData(TEXT("Blocks.json"), Entries))
	{
		return;
	}
	AppendGeneratedEntries(TEXT("Blocks.json"), Entries);

	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* EntryObject = nullptr;
		FBlockDefinition Def;

		// Neispravan unos preskacemo pojedinacno - jedan tipfeler ne smije
		// srusiti cijelu datoteku (blok dobije fallback u RegisterFallbackBlocks)
		if (!Entries[Index].IsValid() || !Entries[Index]->TryGetObject(EntryObject) ||
			!FJsonObjectConverter::JsonObjectToUStruct(EntryObject->ToSharedRef(), &Def))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: Blocks.json unos #%d se ne moze parsirati - preskacem"), Index);
			continue;
		}

		if (Def.BlockType == EBlockType::Air)
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: Blocks.json unos #%d nema 'blockType' (ili je Air) - preskacem"), Index);
			continue;
		}

		if (BlockDefinitions.Contains(Def.BlockType))
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: Blocks.json unos #%d duplicira blok '%s' - gazim prethodni"),
				Index, *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Def.BlockType));
		}

		// JsonObjectToUStruct trazi polje imena "bRequiresTool" (authored name
		// bool propertyja); JSON koristi citljiviji "requiresTool" pa se boolovi
		// i slozena polja ucitavaju rucno.
		ReadBlockExtras(*EntryObject, Def);
		Def.BlockBehavior = FBlockBehavior::Create(Def.Behavior, *EntryObject);

		if (Def.Mesh.IsNull())
		{
			Def.Mesh = FSoftObjectPath(GDefaultBlockMeshPath);
		}
		RegisterBlock(Def);
	}
}

void UBlockRegistry::LoadItemsFromJson()
{
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (!LoadJsonArrayFromContentData(TEXT("Items.json"), Entries))
	{
		return;
	}
	AppendGeneratedEntries(TEXT("Items.json"), Entries);

	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* EntryObject = nullptr;
		FItemDefinition Def;

		if (!Entries[Index].IsValid() || !Entries[Index]->TryGetObject(EntryObject) ||
			!FJsonObjectConverter::JsonObjectToUStruct(EntryObject->ToSharedRef(), &Def))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: Items.json unos #%d se ne moze parsirati - preskacem"), Index);
			continue;
		}

		if (Def.ItemType == EItemType::None)
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: Items.json unos #%d nema 'itemType' (ili je None) - preskacem"), Index);
			continue;
		}

		if (ItemDefinitions.Contains(Def.ItemType))
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: Items.json unos #%d duplicira item '%s' - gazim prethodni"),
				Index, *StaticEnum<EItemType>()->GetNameStringByValue((int64)Def.ItemType));
		}

		if (Def.Mesh.IsNull())
		{
			Def.Mesh = FSoftObjectPath(GDefaultBlockMeshPath);
		}

		const TSharedPtr<FJsonObject>* SpawnEgg = nullptr;
		if ((*EntryObject)->TryGetObjectField(TEXT("spawnEgg"), SpawnEgg))
		{
			(*SpawnEgg)->TryGetBoolField(TEXT("friendly"), Def.SpawnEgg.bFriendly);
		}
		(*EntryObject)->TryGetBoolField(TEXT("showcase"), Def.bShowcase);

		RegisterItem(Def);
	}
}

void UBlockRegistry::LoadBlockSoundsFromJson()
{
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (!LoadJsonArrayFromContentData(TEXT("BlockSounds.json"), Entries))
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: bez BlockSounds.json blokovi nemaju zvuk"));
		return;
	}
	AppendGeneratedEntries(TEXT("BlockSounds.json"), Entries);

	const UEnum* GroupEnum = StaticEnum<EBlockSoundGroup>();

	for (int32 Index = 0; Index < Entries.Num(); ++Index)
	{
		const TSharedPtr<FJsonObject>* EntryObject = nullptr;
		if (!Entries[Index].IsValid() || !Entries[Index]->TryGetObject(EntryObject))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: BlockSounds.json unos #%d se ne moze parsirati - preskacem"), Index);
			continue;
		}

		FString GroupName;
		const int64 GroupValue = (*EntryObject)->TryGetStringField(TEXT("group"), GroupName)
			? GroupEnum->GetValueByNameString(GroupName)
			: INDEX_NONE;

		if (GroupValue == INDEX_NONE || (EBlockSoundGroup)GroupValue == EBlockSoundGroup::None)
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: BlockSounds.json unos #%d ima nepoznatu grupu '%s' - preskacem"),
				Index, *GroupName);
			continue;
		}

		FBlockSoundSet Set;
		ReadSoundPaths(*EntryObject, TEXT("hit"), Set.HitSounds);
		ReadSoundPaths(*EntryObject, TEXT("break"), Set.BreakSounds);
		ReadSoundPaths(*EntryObject, TEXT("place"), Set.PlaceSounds);

		BlockSoundSets.Add((EBlockSoundGroup)GroupValue, Set);
	}
}

EBlockSoundGroup UBlockRegistry::GetBlockSoundGroup(EBlockType BlockType) const
{
	const FBlockDefinition* Def = GetBlockDefinition(BlockType);
	const EBlockSoundGroup Group = Def ? Def->SoundGroup : EBlockSoundGroup::None;

	// Blok bez grupe (ili s grupom koje nema u JSON-u) zvuci kao kamen -
	// radije kriv zvuk nego tisina, ista logika kao sivi fallback blok.
	return BlockSoundSets.Contains(Group) ? Group : EBlockSoundGroup::Stone;
}

USoundBase* UBlockRegistry::GetRandomBlockSound(EBlockType BlockType, EBlockSoundEvent Event, EBlockSoundGroup GroupOverride)
{
	// Zvuk po stanju (razbijena ukrasna posuda): grupa stanja umjesto grupe bloka
	const EBlockSoundGroup Group = GroupOverride != EBlockSoundGroup::None && BlockSoundSets.Contains(GroupOverride)
		? GroupOverride : GetBlockSoundGroup(BlockType);

	const FBlockDefinition* Def = GetBlockDefinition(BlockType);
	if ((!Def || (Def->SoundGroup != Group && Group != GroupOverride)) && !ReportedSoundFallbacks.Contains(BlockType))
	{
		ReportedSoundFallbacks.Add(BlockType);
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: blok '%s' nema sound grupu - koristim Stone"),
			*StaticEnum<EBlockType>()->GetNameStringByValue((int64)BlockType));
	}

	const FBlockSoundSet* Set = BlockSoundSets.Find(Group);
	if (!Set)
	{
		return nullptr;
	}

	const TArray<FSoftObjectPath>& Paths = Set->GetSounds(Event);
	if (Paths.Num() == 0)
	{
		return nullptr;
	}

	const FSoftObjectPath& Path = Paths[FMath::RandRange(0, Paths.Num() - 1)];
	const FName CacheKey(*Path.ToString());
	if (const TObjectPtr<USoundBase>* Cached = BlockSoundCache.Find(CacheKey))
	{
		return *Cached;
	}

	USoundBase* Sound = Cast<USoundBase>(Path.TryLoad());
	if (!Sound)
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: zvuk ne postoji na %s"), *Path.ToString());
	}

	BlockSoundCache.Add(CacheKey, Sound);
	return Sound;
}

USoundAttenuation* UBlockRegistry::GetBlockSoundAttenuation()
{
	if (!bBlockSoundAttenuationLoaded)
	{
		bBlockSoundAttenuationLoaded = true;
		BlockSoundAttenuation = Cast<USoundAttenuation>(
			FSoftObjectPath(GBlockSoundAttenuationPath).TryLoad());

		if (!BlockSoundAttenuation)
		{
			UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - zvukovi blokova bit ce bez prostornog pada"),
				GBlockSoundAttenuationPath);
		}
	}

	return BlockSoundAttenuation;
}

void UBlockRegistry::LoadBiomesFromJson()
{
	TArray<TSharedPtr<FJsonValue>> Entries;
	if (LoadJsonArrayFromContentData(TEXT("Biomes.json"), Entries))
	{
		for (int32 Index = 0; Index < Entries.Num(); ++Index)
		{
			const TSharedPtr<FJsonObject>* EntryObject = nullptr;
			FBiomeDefinition Def;

			if (!Entries[Index].IsValid() || !Entries[Index]->TryGetObject(EntryObject) ||
				!FJsonObjectConverter::JsonObjectToUStruct(EntryObject->ToSharedRef(), &Def))
			{
				UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: Biomes.json unos #%d se ne moze parsirati - preskacem"), Index);
				continue;
			}

			if (!Def.IsValid())
			{
				UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: Biomes.json unos #%d nema 'name' - preskacem"), Index);
				continue;
			}

			BiomeDefinitions.Add(Def);
		}
	}

	// Lista nikad nije prazna: bijeli fallback biom = danasnji izgled bez tinta
	if (BiomeDefinitions.IsEmpty())
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: nijedan biom nije ucitan - koristim fallback (bijeli tint, bez bioma)"));
		FBiomeDefinition Fallback;
		Fallback.Name = TEXT("Fallback");
		Fallback.DisplayName = FText::FromString(TEXT("Fallback"));
		BiomeDefinitions.Add(Fallback);
	}
}

void UBlockRegistry::LoadLootTablesFromJson()
{
	const FString Folder = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("LootTables");
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.json")), /*Files=*/true, /*Directories=*/false);
	Files.Sort();
	const auto FindBlock = [this](EBlockType Block) { return GetBlockDefinition(Block); };

	for (const FString& File : Files)
	{
		const FString BlockId = FPaths::GetBaseFilename(File);
		const EBlockType Block = FLootTable::BlockFromId(BlockId);
		FString JsonString;
		TSharedPtr<FJsonObject> Json;
		if (Block == EBlockType::Air)
		{
			UE_LOG(LogVoxelData, Error, TEXT("[LOOT] %s: igra nema blok %s - preskacem"), *File, *BlockId);
			continue;
		}
		if (!FFileHelper::LoadFileToString(JsonString, *(Folder / File))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
		{
			UE_LOG(LogVoxelData, Error, TEXT("[LOOT] %s: neispravan JSON - preskacem"), *File);
			continue;
		}

		// Ono sto igra ne zna (predmet, alat, uvjet) ne daje nista; ispis jednom po tablici
		TArray<FString> Problems;
		LootTables.Add(Block, FLootTable::Parse(*Json, Problems, &ItemTags, FindBlock));
		if (Problems.Num() > 0)
		{
			UE_LOG(LogVoxelData, Log, TEXT("[LOOT] tablica %s: igra jos nema %s"), *BlockId, *FString::Join(Problems, TEXT(", ")));
		}
	}

	// Tablice branja (harvest/<ime>): plijen desnog klika, ne loma
	const FString HarvestFolder = Folder / TEXT("Harvest");
	TArray<FString> HarvestFiles;
	IFileManager::Get().FindFiles(HarvestFiles, *(HarvestFolder / TEXT("*.json")), /*Files=*/true, /*Directories=*/false);
	for (const FString& File : HarvestFiles)
	{
		FString JsonString;
		TSharedPtr<FJsonObject> Json;
		if (!FFileHelper::LoadFileToString(JsonString, *(HarvestFolder / File))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
		{
			UE_LOG(LogVoxelData, Error, TEXT("[LOOT] Harvest/%s: neispravan JSON - preskacem"), *File);
			continue;
		}
		TArray<FString> Problems;
		HarvestLootTables.Add(FPaths::GetBaseFilename(File), FLootTable::Parse(*Json, Problems, &ItemTags, FindBlock));
	}

	// Tablice stvorenja (Entities/<put>.json -> "entities/<put>", npr. entities/sheep/white), s podmapama
	const FString EntityFolder = Folder / TEXT("Entities");
	TArray<FString> EntityFiles;
	IFileManager::Get().FindFilesRecursive(EntityFiles, *EntityFolder, TEXT("*.json"), /*Files=*/true, /*Directories=*/false);
	for (const FString& Path : EntityFiles)
	{
		FString Relative = Path;
		FPaths::MakePathRelativeTo(Relative, *(EntityFolder + TEXT("/")));
		const FString TableId = TEXT("entities/") + FPaths::ChangeExtension(Relative, TEXT("")).Replace(TEXT("\\"), TEXT("/"));
		FString JsonString;
		TSharedPtr<FJsonObject> Json;
		if (!FFileHelper::LoadFileToString(JsonString, *Path)
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
		{
			UE_LOG(LogVoxelData, Error, TEXT("[LOOT] %s: neispravan JSON - preskacem"), *TableId);
			continue;
		}
		TArray<FString> Problems;
		EntityLootTables.Add(TableId, FLootTable::Parse(*Json, Problems, &ItemTags, FindBlock));
		if (Problems.Num() > 0)
		{
			UE_LOG(LogVoxelData, Log, TEXT("[LOOT] tablica %s: igra jos nema %s"), *TableId, *FString::Join(Problems, TEXT(", ")));
		}
	}
}

void UBlockRegistry::LoadCompostablesFromJson()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated") / TEXT("Compostables.json");
	FString JsonString;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(JsonString, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
	{
		UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - nista se ne kompostira"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		const int64 Value = StaticEnum<EItemType>()->GetValueByNameString(Pair.Key);
		if (Value != INDEX_NONE)
		{
			CompostChances.Add((EItemType)Value, (float)Pair.Value->AsNumber());
		}
	}
}

float UBlockRegistry::GetCompostChance(EItemType Item) const
{
	// Object2FloatMap.defaultReturnValue(-1)
	const float* Chance = CompostChances.Find(Item);
	return Chance ? *Chance : -1.f;
}

EBlockType UBlockRegistry::GetPottedBlock(EBlockType Plant) const
{
	const EBlockType* Potted = PottedByContent.Find(Plant);
	return Potted ? *Potted : EBlockType::Air;
}

const FLootTable* UBlockRegistry::GetEntityLootTable(const FString& TableId) const
{
	const TSharedPtr<FLootTable>* Table = EntityLootTables.Find(TableId);
	return Table ? Table->Get() : nullptr;
}

void UBlockRegistry::LoadBlockTagsFromJson()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated") / TEXT("BlockTags.json");
	FString JsonString;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(JsonString, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
	{
		UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - blokovi nemaju oznake"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		TSet<EBlockType>& Members = BlockTags.FindOrAdd(FName(*Pair.Key));
		for (const TSharedPtr<FJsonValue>& Name : Pair.Value->AsArray())
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name->AsString());
			if (Value != INDEX_NONE)
			{
				Members.Add((EBlockType)Value);
			}
		}
	}
}

void UBlockRegistry::LoadItemTagsFromJson()
{
	// Oznake predmeta (Content/Data/Generated/ItemTags.json): samo predmeti koje igra ima
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated") / TEXT("ItemTags.json");
	FString JsonString;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(JsonString, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
	{
		UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - predmeti nemaju oznake"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		TArray<EItemType>& Members = ItemTags.FindOrAdd(Pair.Key);
		for (const TSharedPtr<FJsonValue>& Name : Pair.Value->AsArray())
		{
			const int64 Value = StaticEnum<EItemType>()->GetValueByNameString(Name->AsString());
			if (Value != INDEX_NONE)
			{
				Members.Add((EItemType)Value);
			}
		}
	}
}

void UBlockRegistry::LoadItemComponentsFromJson()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated") / TEXT("ItemComponents.json");
	FString JsonString;
	TSharedPtr<FJsonObject> Json;
	if (!FFileHelper::LoadFileToString(JsonString, *Path)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) || !Json.IsValid())
	{
		UE_LOG(LogVoxelData, Warning, TEXT("BlockRegistry: nema %s - predmeti nemaju komponente alata i oruzja"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
	{
		const int64 Value = StaticEnum<EItemType>()->GetValueByNameString(Pair.Key);
		FItemDefinition* Def = Value != INDEX_NONE ? ItemDefinitions.Find((EItemType)Value) : nullptr;
		const TSharedPtr<FJsonObject>* Components = nullptr;
		if (!Def || !Pair.Value->TryGetObject(Components))
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: ItemComponents.json ima predmet '%s' koji igra nema - preskacem"), *Pair.Key);
			continue;
		}
		FString Behavior;
		if ((*Components)->TryGetStringField(TEXT("behavior"), Behavior))
		{
			Def->BehaviorName = FName(*Behavior);
		}
		const TSharedPtr<FJsonObject>* Tool = nullptr;
		if ((*Components)->TryGetObjectField(TEXT("tool"), Tool))
		{
			Def->Tool = FToolComponent::FromJson(**Tool, *this);
			if (!Def->Tool.IsValid())
			{
				UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: neispravna komponenta alata predmeta '%s'"), *Pair.Key);
			}
		}
		const TSharedPtr<FJsonObject>* Weapon = nullptr;
		if ((*Components)->TryGetObjectField(TEXT("weapon"), Weapon))
		{
			FWeaponComponent& Component = Def->Weapon.Emplace();
			(*Weapon)->TryGetNumberField(TEXT("itemDamagePerAttack"), Component.ItemDamagePerAttack);
			double Seconds = 0.0;
			if ((*Weapon)->TryGetNumberField(TEXT("disableBlockingForSeconds"), Seconds))
			{
				Component.DisableBlockingForSeconds = (float)Seconds;
			}
		}
		const TArray<TSharedPtr<FJsonValue>>* Modifiers = nullptr;
		if ((*Components)->TryGetArrayField(TEXT("attributeModifiers"), Modifiers))
		{
			Def->AttributeModifiers = FItemAttributeModifiers::FromJson(*Modifiers);
		}
	}
}

void UBlockRegistry::LoadUseSoundsFromJson()
{
	const FString Folder = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated");
	FString JsonString;
	TSharedPtr<FJsonObject> Json;
	if (FFileHelper::LoadFileToString(JsonString, *(Folder / TEXT("SoundEvents.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) && Json.IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
		{
			TArray<FSoundEventSample>& Samples = SoundEvents.FindOrAdd(FName(*Pair.Key));
			for (const TSharedPtr<FJsonValue>& Value : Pair.Value->AsArray())
			{
				const TSharedPtr<FJsonObject> Sample = Value->AsObject();
				Samples.Add({ FSoftObjectPath(Sample->GetStringField(TEXT("asset"))),
					(float)Sample->GetNumberField(TEXT("volume")), (float)Sample->GetNumberField(TEXT("pitch")) });
			}
		}
	}
	Json.Reset();
	if (FFileHelper::LoadFileToString(JsonString, *(Folder / TEXT("BlockUseSounds.json")))
		&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Json) && Json.IsValid())
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : Json->Values)
		{
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Pair.Key);
			if (Value != INDEX_NONE)
			{
				const TSharedPtr<FJsonObject> Sounds = Pair.Value->AsObject();
				UseSounds.Add((EBlockType)Value, TPair<FName, FName>(FName(*Sounds->GetStringField(TEXT("on"))), FName(*Sounds->GetStringField(TEXT("off")))));
			}
		}
	}
}

USoundBase* UBlockRegistry::GetUseSound(EBlockType BlockType, bool bOn, float& OutVolume, float& OutPitch)
{
	const TPair<FName, FName>* Events = UseSounds.Find(BlockType);
	return Events ? GetEventSound(bOn ? Events->Key : Events->Value, OutVolume, OutPitch) : nullptr;
}

USoundBase* UBlockRegistry::GetEventSound(FName Event, float& OutVolume, float& OutPitch)
{
	const TArray<FSoundEventSample>* Samples = SoundEvents.Find(Event);
	if (!Samples || Samples->Num() == 0)
	{
		return nullptr;
	}
	const FSoundEventSample& Sample = (*Samples)[FMath::RandRange(0, Samples->Num() - 1)];
	OutVolume = Sample.Volume;
	OutPitch = Sample.Pitch;
	const FName CacheKey(*Sample.Asset.ToString());
	if (const TObjectPtr<USoundBase>* Cached = BlockSoundCache.Find(CacheKey))
	{
		return *Cached;
	}
	USoundBase* Sound = Cast<USoundBase>(Sample.Asset.TryLoad());
	if (!Sound)
	{
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: zvuk ne postoji na %s"), *Sample.Asset.ToString());
	}
	BlockSoundCache.Add(CacheKey, Sound);
	return Sound;
}

bool UBlockRegistry::HasBlockTag(EBlockType BlockType, FName Tag) const
{
	const TSet<EBlockType>* Members = BlockTags.Find(Tag);
	return Members && Members->Contains(BlockType);
}

bool UBlockRegistry::IsPlantOnGround(EBlockBehavior Behavior)
{
	return Behavior == EBlockBehavior::Vegetation || Behavior == EBlockBehavior::MangrovePropagule
		|| Behavior == EBlockBehavior::Eyeblossom || Behavior == EBlockBehavior::DoublePlant || Behavior == EBlockBehavior::FlowerBed;
}

bool UBlockRegistry::PlantMayPlaceOn(const FBlockDefinition& Def, EBlockType Below) const
{
	const TCHAR* GroundTag = Def.PlaceOnTag.IsEmpty() ? TEXT("dirt") : *Def.PlaceOnTag;
	return HasBlockTag(Below, GroundTag) || Def.PlaceOn.Contains(Below);
}

const FLootTable* UBlockRegistry::GetLootTable(EBlockType BlockType) const
{
	const TSharedPtr<FLootTable>* Table = LootTables.Find(BlockType);
	return Table ? Table->Get() : nullptr;
}

const FLootTable* UBlockRegistry::GetHarvestLootTable(const FString& Name) const
{
	const TSharedPtr<FLootTable>* Table = HarvestLootTables.Find(Name);
	return Table ? Table->Get() : nullptr;
}

void UBlockRegistry::RegisterFallbackBlocks()
{
	const UEnum* Enum = StaticEnum<EBlockType>();

	// NumEnums()-1 preskace autogenerirani _MAX unos
	for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
	{
		const EBlockType Type = (EBlockType)Enum->GetValueByIndex(Index);
		if (Type == EBlockType::Air || BlockDefinitions.Contains(Type))
		{
			continue;
		}

		const FString TypeName = Enum->GetNameStringByIndex(Index);
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: nema JSON definicije za blok '%s' - koristim fallback (siva kocka)"), *TypeName);

		// Bez materijala - ISM/mesh ostaje na default sivom engine materijalu.
		// Bez dropa i placementa: fallback blok postoji u svijetu, ali nije item.
		FBlockDefinition Def;
		Def.BlockType = Type;
		Def.DisplayName = FText::FromString(TypeName);
		Def.Mesh = FSoftObjectPath(GDefaultBlockMeshPath);
		RegisterBlock(Def);
	}
}

void UBlockRegistry::RegisterFallbackItems()
{
	const UEnum* Enum = StaticEnum<EItemType>();

	for (int32 Index = 0; Index < Enum->NumEnums() - 1; ++Index)
	{
		const EItemType Type = (EItemType)Enum->GetValueByIndex(Index);
		if (Type == EItemType::None || ItemDefinitions.Contains(Type))
		{
			continue;
		}

		const FString TypeName = Enum->GetNameStringByIndex(Index);
		UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: nema JSON definicije za item '%s' - koristim fallback (siva kocka)"), *TypeName);

		FItemDefinition Def;
		Def.ItemType = Type;
		Def.DisplayName = FText::FromString(TypeName);
		Def.Mesh = FSoftObjectPath(GDefaultBlockMeshPath);
		RegisterItem(Def);
	}
}

// === Block API ===

const FBlockDefinition* UBlockRegistry::GetBlockDefinition(EBlockType BlockType) const
{
	return BlockDefinitions.Find(BlockType);
}

FBlockDefinition UBlockRegistry::GetBlockDefinitionCopy(EBlockType BlockType) const
{
	const FBlockDefinition* Found = BlockDefinitions.Find(BlockType);
	return Found ? *Found : FBlockDefinition();
}

const FBlockDefinition* UBlockRegistry::GetBlockForItem(EItemType ItemType) const
{
	const EBlockType* BlockType = ItemToBlockMap.Find(ItemType);
	if (BlockType)
	{
		return GetBlockDefinition(*BlockType);
	}
	return nullptr;
}

EBlockType UBlockRegistry::GetBlockTypeForItem(EItemType ItemType) const
{
	const EBlockType* BlockType = ItemToBlockMap.Find(ItemType);
	return BlockType ? *BlockType : EBlockType::Air;
}

TArray<FBlockDefinition> UBlockRegistry::GetAllBlockDefinitions() const
{
	TArray<FBlockDefinition> Result;
	BlockDefinitions.GenerateValueArray(Result);
	return Result;
}

// === Item API ===

const FItemDefinition* UBlockRegistry::GetItemDefinition(EItemType ItemType) const
{
	return ItemDefinitions.Find(ItemType);
}

FItemDefinition UBlockRegistry::GetItemDefinitionCopy(EItemType ItemType) const
{
	const FItemDefinition* Found = ItemDefinitions.Find(ItemType);
	return Found ? *Found : FItemDefinition();
}

EItemType UBlockRegistry::GetItemTypeForBlock(EBlockType BlockType) const
{
	const EItemType* ItemType = BlockToItemMap.Find(BlockType);
	return ItemType ? *ItemType : EItemType::None;
}

bool UBlockRegistry::CanItemBePlaced(EItemType ItemType) const
{
	return ItemToBlockMap.Contains(ItemType);
}

TArray<FItemDefinition> UBlockRegistry::GetAllItemDefinitions() const
{
	TArray<FItemDefinition> Result;
	ItemDefinitions.GenerateValueArray(Result);
	return Result;
}

UTexture2D* UBlockRegistry::GetItemIconTexture(EItemType ItemType)
{
	if (const TObjectPtr<UTexture2D>* Cached = ItemIconCache.Find(ItemType))
	{
		return *Cached;
	}

	UTexture2D* Texture = nullptr;
	FString Path;
	if (const FItemDefinition* Def = GetItemDefinition(ItemType))
	{
		if (Def->Display.Type == TEXT("block") && !Def->Display.Block.IsEmpty())
		{
			// Generirana izometrijska kocka: /Game/Items/Generated/T_Item_<Block>
			// (generira je Tools > MinecraftClone > Generate Items Sprites)
			Path = FString::Printf(
				TEXT("/Game/Items/Generated/T_Item_%s.T_Item_%s"),
				*Def->Display.Block, *Def->Display.Block);
		}
		else if (Def->Display.Type == TEXT("sprite") && !Def->Display.Texture.IsEmpty())
		{
			// Rucno nacrtan sprite: /Game/Items/Textures/T_Item_<Texture>
			Path = FString::Printf(
				TEXT("/Game/Items/Textures/T_Item_%s.T_Item_%s"),
				*Def->Display.Texture, *Def->Display.Texture);
		}
	}

	if (!Path.IsEmpty())
	{
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: ikona itema ne postoji na %s"), *Path);
		}
	}

	ItemIconCache.Add(ItemType, Texture);
	return Texture;
}

UMaterialInterface* UBlockRegistry::GetItemSpriteMaterial()
{
	if (!bItemSpriteMaterialLoaded)
	{
		bItemSpriteMaterialLoaded = true;
		ItemSpriteMaterial = Cast<UMaterialInterface>(FSoftObjectPath(
			TEXT("/Game/Items/Generated/Materials/M_ItemSprite.M_ItemSprite")).TryLoad());
		if (!ItemSpriteMaterial)
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: M_ItemSprite ne postoji - pokreni Tools > MinecraftClone > Build Block Materials"));
		}
	}

	return ItemSpriteMaterial;
}

const FItemExtrudedMeshData* UBlockRegistry::GetItemExtrudedMesh(EItemType ItemType)
{
	if (const TSharedPtr<FItemExtrudedMeshData>* Cached = ItemExtrudedMeshCache.Find(ItemType))
	{
		return Cached->Get();
	}

	TSharedPtr<FItemExtrudedMeshData> MeshData;
	const FItemDefinition* Def = GetItemDefinition(ItemType);
	if (Def && Def->Display.Type == TEXT("sprite"))
	{
		if (UTexture2D* Texture = GetItemIconTexture(ItemType))
		{
			FItemExtrudedMeshData Built = FItemMeshExtruder::Extrude(Texture);
			if (Built.IsValid())
			{
				MeshData = MakeShared<FItemExtrudedMeshData>(MoveTemp(Built));
			}
			// Neuspjeh je vec logiran u Extrude(); nullptr u cacheu znaci
			// da pozivatelji trajno padaju na flat quad
		}
	}

	ItemExtrudedMeshCache.Add(ItemType, MeshData);
	return MeshData.Get();
}

UTexture2D* UBlockRegistry::GetItemPoseTexture(EItemType ItemType, int32 Pose)
{
	const FIntPoint Key((int32)ItemType, Pose);
	if (const TObjectPtr<UTexture2D>* Cached = ItemPoseTextureCache.Find(Key))
	{
		return *Cached;
	}
	UTexture2D* Texture = nullptr;
	const FItemDefinition* Def = GetItemDefinition(ItemType);
	if (Def && Def->Display.Type == TEXT("sprite") && !Def->Display.Texture.IsEmpty())
	{
		const FString Name = FString::Printf(TEXT("T_Item_%s_Pulling%d"), *Def->Display.Texture, Pose);
		const FString Path = FString::Printf(TEXT("/Game/Items/Textures/%s.%s"), *Name, *Name);
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: slika napinjanja ne postoji na %s - Tools > MinecraftClone > Import Custom Textures"), *Path);
		}
	}
	ItemPoseTextureCache.Add(Key, Texture);
	return Texture;
}

const FItemExtrudedMeshData* UBlockRegistry::GetItemPoseExtrudedMesh(EItemType ItemType, int32 Pose)
{
	const FIntPoint Key((int32)ItemType, Pose);
	if (const TSharedPtr<FItemExtrudedMeshData>* Cached = ItemPoseMeshCache.Find(Key))
	{
		return Cached->Get();
	}
	TSharedPtr<FItemExtrudedMeshData> MeshData;
	if (UTexture2D* Texture = GetItemPoseTexture(ItemType, Pose))
	{
		FItemExtrudedMeshData Built = FItemMeshExtruder::Extrude(Texture);
		if (Built.IsValid())
		{
			MeshData = MakeShared<FItemExtrudedMeshData>(MoveTemp(Built));
		}
	}
	ItemPoseMeshCache.Add(Key, MeshData);
	return MeshData.Get();
}

UTexture2D* UBlockRegistry::GetProjectileTexture(EItemType ItemType)
{
	if (const TObjectPtr<UTexture2D>* Cached = ProjectileTextureCache.Find(ItemType))
	{
		return *Cached;
	}
	UTexture2D* Texture = nullptr;
	const FItemDefinition* Def = GetItemDefinition(ItemType);
	if (Def && !Def->ProjectileTexture.IsEmpty())
	{
		const FString Path = FString::Printf(TEXT("/Game/Items/Textures/T_Projectile_%s.T_Projectile_%s"),
			*Def->ProjectileTexture, *Def->ProjectileTexture);
		Texture = Cast<UTexture2D>(FSoftObjectPath(Path).TryLoad());
		if (!Texture)
		{
			UE_LOG(LogVoxelData, Error, TEXT("BlockRegistry: slika strijele u letu ne postoji na %s - Tools > MinecraftClone > Import Custom Textures"), *Path);
		}
	}
	ProjectileTextureCache.Add(ItemType, Texture);
	return Texture;
}

UMaterialInterface* UBlockRegistry::GetBlockMaterialForItem(EItemType ItemType)
{
	if (const TObjectPtr<UMaterialInterface>* Cached = ItemBlockMaterialCache.Find(ItemType))
	{
		return *Cached;
	}

	UMaterialInterface* Material = nullptr;
	const FBlockDefinition* Def = GetBlockForItem(ItemType);
	if (Def && Def->Material.IsValid())
	{
		Material = Cast<UMaterialInterface>(Def->Material.TryLoad());
	}

	// Blok s biome tintom: item u ruci nosi default tint (prvi biom u JSON-u),
	// kao Minecraft - item je apstraktan, tek blok u svijetu ima biom
	if (Material && Def->BiomeTint != EBiomeTintType::None)
	{
		UMaterialInstanceDynamic* TintedMID = UMaterialInstanceDynamic::Create(Material, this);
		TintedMID->SetVectorParameterValue(TEXT("TintFallback"), GetDefaultBiomeTint(Def->BiomeTint));
		Material = TintedMID;
	}

	ItemBlockMaterialCache.Add(ItemType, Material);
	return Material;
}

// === Biome API ===

const FBiomeDefinition& UBlockRegistry::GetBiome(int32 Index) const
{
	// BiomeDefinitions nikad nije prazan (fallback u LoadBiomesFromJson);
	// indeks izvan raspona pada na prvi biom umjesto crasha
	return BiomeDefinitions.IsValidIndex(Index) ? BiomeDefinitions[Index] : BiomeDefinitions[0];
}

FBiomeDefinition UBlockRegistry::GetBiomeCopy(int32 Index) const
{
	return GetBiome(Index);
}

int32 UBlockRegistry::GetBiomeCount() const
{
	return BiomeDefinitions.Num();
}

FLinearColor UBlockRegistry::GetDefaultBiomeTint(EBiomeTintType TintType) const
{
	FLinearColor Fixed;
	if (GetFixedTint(TintType, Fixed))
	{
		return Fixed;
	}
	return GetBiome(0).GetTint(TintType);
}

// === Static Helper ===

UBlockRegistry* UBlockRegistry::Get(const UObject* WorldContextObject)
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

	return GameInstance->GetSubsystem<UBlockRegistry>();
}

int32 UBlockRegistry::GetCopperAge(EBlockType Type) const
{
	const FBlockDefinition* Def = GetBlockDefinition(Type);
	if (Def && Def->WeatheringAge < 0 && Def->UnwaxedBlock != EBlockType::Air)
	{
		Def = GetBlockDefinition(Def->UnwaxedBlock);
	}
	return Def ? Def->WeatheringAge : -1;
}
