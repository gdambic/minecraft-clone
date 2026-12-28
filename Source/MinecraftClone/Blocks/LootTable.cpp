// Tablica plijena po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2). Pravila su
// prepisana iz jara: LootPool.addRandomItem(s), CompositeEntryBase i njegove
// podklase, UniformGenerator, BinomialDistributionGenerator, SetItemCountFunction,
// ApplyBonusCount (OreDrops, UniformBonusCount, BinomialWithBonusCount),
// LimitCount, BonusLevelTableCondition, LootItemRandomChanceCondition, NestedLootTable,
// SmeltItemFunction i LootItemEntityPropertyCondition (zastavice, boja ovce).

#include "LootTable.h"
#include "BlockDefinition.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace
{
	/** Minecraftovi id-evi cije se ime u igri ne dobije iz id-a (kao NAME_OVERRIDES u minecraft_block_audit.py) */
	const TMap<FString, FString>& NameOverrides()
	{
		static const TMap<FString, FString> Overrides = { { TEXT("grass_block"), TEXT("Grass") } };
		return Overrides;
	}

	/** "minecraft:raw_iron" -> "RawIron" */
	FString OurName(const FString& Id)
	{
		FString Name = Id;
		int32 Colon = INDEX_NONE;
		if (Name.FindChar(TEXT(':'), Colon))
		{
			Name.RightChopInline(Colon + 1);
		}
		if (const FString* Override = NameOverrides().Find(Name))
		{
			return *Override;
		}
		TArray<FString> Parts;
		Name.ParseIntoArray(Parts, TEXT("_"));
		FString Result;
		for (FString& Part : Parts)
		{
			Result += Part.Left(1).ToUpper() + Part.Mid(1);
		}
		return Result;
	}

	/** Mth.nextInt: Min >= Max daje Min, inace nasumicno u [Min, Max] */
	int32 NextIntBetween(FRandomStream& Random, int32 Min, int32 Max)
	{
		return Min >= Max ? Min : Random.RandHelper(Max - Min + 1) + Min;
	}

	/** Minecraftov uvjet ili funkcija s imenom bez "minecraft:" */
	FString TypeOf(const FJsonObject& Json, const TCHAR* Field)
	{
		FString Type;
		Json.TryGetStringField(Field, Type);
		Type.RemoveFromStart(TEXT("minecraft:"));
		return Type;
	}

	struct FParser
	{
		TArray<FString>& Problems;
		const TMap<FString, TArray<EItemType>>* ItemTags;   // Oznake predmeta igre ("cluster_max_harvestables")
		TFunction<const FBlockDefinition*(EBlockType)> FindBlock;

		/** Svojstvo=vrijednost bloka Block -> polozaj u broju stanja; false ako ga blok nema */
		bool StateMatch(EBlockType Block, const FString& Name, const FString& Value, FLootStateMatch& Out)
		{
			const FBlockDefinition* Def = FindBlock ? FindBlock(Block) : nullptr;
			const FBlockStateProperty* Slot = Def ? Def->FindStatePropertyByName(Name) : nullptr;
			const int32 Index = Slot ? Slot->Values.IndexOfByKey(Value) : INDEX_NONE;
			if (Index == INDEX_NONE)
			{
				Problem(FString::Printf(TEXT("svojstvo %s=%s"), *Name, *Value));
				return false;
			}
			Out.Multiplier = Slot->Multiplier;
			Out.NumValues = Slot->Values.Num();
			Out.ValueIndex = Index;
			return true;
		}

		void Problem(const FString& What)
		{
			Problems.AddUnique(What);
		}

		FLootTable::FNumber Number(const TSharedPtr<FJsonValue>& Value)
		{
			FLootTable::FNumber Result;
			if (!Value.IsValid())
			{
				return Result;
			}
			double Literal = 0.0;
			if (Value->TryGetNumber(Literal))
			{
				Result.Value = (float)Literal;
				return Result;
			}
			const TSharedPtr<FJsonObject>* Object = nullptr;
			if (!Value->TryGetObject(Object))
			{
				Problem(TEXT("broj koji nije broj ni objekt"));
				return Result;
			}
			// Objekt bez "type" je uniform (NumberProviders.CODEC)
			const FString Type = (*Object)->HasField(TEXT("type")) ? TypeOf(**Object, TEXT("type")) : FString(TEXT("uniform"));
			if (Type == TEXT("constant"))
			{
				Result.Value = (float)(*Object)->GetNumberField(TEXT("value"));
			}
			else if (Type == TEXT("uniform"))
			{
				Result.Kind = FLootTable::FNumber::EKind::Uniform;
				Result.Args = { Number((*Object)->TryGetField(TEXT("min"))), Number((*Object)->TryGetField(TEXT("max"))) };
			}
			else if (Type == TEXT("binomial"))
			{
				Result.Kind = FLootTable::FNumber::EKind::Binomial;
				Result.Args = { Number((*Object)->TryGetField(TEXT("n"))), Number((*Object)->TryGetField(TEXT("p"))) };
			}
			else
			{
				Problem(TEXT("broj ") + Type);
			}
			return Result;
		}

		TArray<FLootTable::FCondition> Conditions(const FJsonObject& Owner, const TCHAR* Field = TEXT("conditions"))
		{
			TArray<FLootTable::FCondition> Result;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Owner.TryGetArrayField(Field, List))
			{
				for (const TSharedPtr<FJsonValue>& Value : *List)
				{
					Result.Add(Condition(Value->AsObject()));
				}
			}
			return Result;
		}

		FLootTable::FCondition Condition(const TSharedPtr<FJsonObject>& Json)
		{
			using EKind = FLootTable::FCondition::EKind;
			FLootTable::FCondition Result;
			if (!Json.IsValid())
			{
				return Result;
			}
			const FString Type = TypeOf(*Json, TEXT("condition"));
			if (Type == TEXT("survives_explosion"))
			{
				// ExplosionCondition: bez eksplozije uvijek prolazi
				Result.Kind = EKind::Always;
			}
			else if (Type == TEXT("entity_properties"))
			{
				Result = EntityProperties(*Json);
			}
			else if (Type == TEXT("any_of") || Type == TEXT("all_of"))
			{
				Result.Kind = Type == TEXT("any_of") ? EKind::AnyOf : EKind::AllOf;
				Result.Terms = Conditions(*Json, TEXT("terms"));
			}
			else if (Type == TEXT("inverted"))
			{
				Result.Kind = EKind::Inverted;
				Result.Terms.Add(Condition(Json->GetObjectField(TEXT("term"))));
			}
			else if (Type == TEXT("table_bonus"))
			{
				Result.Kind = EKind::TableBonus;
				for (const TSharedPtr<FJsonValue>& Chance : Json->GetArrayField(TEXT("chances")))
				{
					Result.Chances.Add((float)Chance->AsNumber());
				}
			}
			else if (Type == TEXT("random_chance"))
			{
				Result.Kind = EKind::RandomChance;
				Result.Chance = Number(Json->TryGetField(TEXT("chance")));
			}
			else if (Type == TEXT("block_state_property"))
			{
				Result.Kind = EKind::BlockState;
				Result.Block = FLootTable::BlockFromId(Json->GetStringField(TEXT("block")));
				const TSharedPtr<FJsonObject>* Properties = nullptr;
				if (Json->TryGetObjectField(TEXT("properties"), Properties))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Properties)->Values)
					{
						FString Value;
						if (!Pair.Value->TryGetString(Value))
						{
							Problem(TEXT("block_state_property s rasponom vrijednosti"));
							Result.Kind = EKind::Never;
						}
						else if (!StateMatch(Result.Block, Pair.Key, Value, Result.Properties.AddDefaulted_GetRef()))
						{
							Result.Kind = EKind::Never;
						}
					}
				}
			}
			else if (Type == TEXT("location_check"))
			{
				// LocationCheck: samo predikat bloka (blocks i state) na pomaku; Minecraftov y je nas Z, z nas Y
				Result.Kind = EKind::LocationCheck;
				int32 X = 0, Y = 0, Z = 0;
				Json->TryGetNumberField(TEXT("offsetX"), X);
				Json->TryGetNumberField(TEXT("offsetY"), Y);
				Json->TryGetNumberField(TEXT("offsetZ"), Z);
				Result.Offset = FIntVector(X, Z, Y);
				const TSharedPtr<FJsonObject>* Predicate = nullptr;
				const TSharedPtr<FJsonObject>* BlockPredicate = nullptr;
				FString Blocks;
				if (!Json->TryGetObjectField(TEXT("predicate"), Predicate) || (*Predicate)->Values.Num() != 1
					|| !(*Predicate)->TryGetObjectField(TEXT("block"), BlockPredicate)
					|| !(*BlockPredicate)->TryGetStringField(TEXT("blocks"), Blocks))
				{
					Problem(TEXT("location_check bez jednog bloka"));
					Result.Kind = EKind::Never;
					return Result;
				}
				Result.Block = FLootTable::BlockFromId(Blocks);
				const TSharedPtr<FJsonObject>* State = nullptr;
				if ((*BlockPredicate)->TryGetObjectField(TEXT("state"), State))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*State)->Values)
					{
						if (!StateMatch(Result.Block, Pair.Key, Pair.Value->AsString(), Result.Properties.AddDefaulted_GetRef()))
						{
							Result.Kind = EKind::Never;
						}
					}
				}
			}
			else if (Type == TEXT("match_tool"))
			{
				Result.Kind = EKind::MatchTool;
				const TSharedPtr<FJsonObject>* Predicate = nullptr;
				if (Json->TryGetObjectField(TEXT("predicate"), Predicate))
				{
					for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Predicate)->Values)
					{
						if (Pair.Key == TEXT("items"))
						{
							TArray<FString> Ids;
							FString Single;
							if (Pair.Value->TryGetString(Single))
							{
								Ids.Add(Single);
							}
							else
							{
								const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
								if (Pair.Value->TryGetArray(List))
								{
									for (const TSharedPtr<FJsonValue>& Item : *List)
									{
										Ids.Add(Item->AsString());
									}
								}
							}
							// Alat kojeg igra nema nitko ne moze drzati, pa se samo preskoci
							// Oznaka ("#minecraft:cluster_max_harvestables") vrijedi za svaki predmet igre koji je nosi
							for (const FString& Id : Ids)
							{
								if (Id.StartsWith(TEXT("#")))
								{
									FString Tag = Id.Mid(1);
									Tag.RemoveFromStart(TEXT("minecraft:"));
									const TArray<EItemType>* Members = ItemTags ? ItemTags->Find(Tag) : nullptr;
									if (!Members || Members->Num() == 0)
									{
										Problem(TEXT("alat ") + Id);
									}
									else
									{
										Result.Items.Append(*Members);
									}
									continue;
								}
								const EItemType Item = FLootTable::ItemFromId(Id);
								if (Item == EItemType::None)
								{
									Problem(TEXT("alat ") + Id);
								}
								else
								{
									Result.Items.Add(Item);
								}
							}
							if (Result.Items.Num() == 0)
							{
								Result.Kind = EKind::Never;
							}
						}
						else if (Pair.Key == TEXT("predicates")
							&& Pair.Value->AsObject()->Values.Num() == 1 && Pair.Value->AsObject()->HasField(TEXT("minecraft:enchantments")))
						{
							// Silk Touch: predmeti u igri nemaju zacaranja
							Result.bNeedsEnchantment = true;
						}
						else
						{
							Problem(TEXT("match_tool s ") + Pair.Key);
							Result.Kind = EKind::Never;
						}
					}
				}
			}
			else
			{
				Problem(TEXT("uvjet ") + Type);
			}
			return Result;
		}

		/**
		 * LootItemEntityPropertyCondition. Lik "this" (onaj koji je razbio blok ili stvorenje cija je tablica):
		 * prazan predikat = lik postoji, flags.is_on_fire, boja ovce (components minecraft:sheep/color) i
		 * ostrizenost (type_specific sheep). Napadacevo oruzje sa zacaranjem (direct_attacker, equipment)
		 * ne prolazi, jer predmeti u igri nemaju zacaranja.
		 */
		FLootTable::FCondition EntityProperties(const FJsonObject& Json)
		{
			using EKind = FLootTable::FCondition::EKind;
			FLootTable::FCondition Result;
			const FString Entity = Json.GetStringField(TEXT("entity"));
			const TSharedPtr<FJsonObject>* Predicate = nullptr;
			Json.TryGetObjectField(TEXT("predicate"), Predicate);
			if (Entity == TEXT("direct_attacker") && Predicate && (*Predicate)->Values.Num() == 1 && (*Predicate)->HasField(TEXT("equipment")))
			{
				return Result;
			}
			if (Entity != TEXT("this") || !Predicate)
			{
				Problem(TEXT("entity_properties za ") + Entity);
				return Result;
			}
			Result.Kind = EKind::EntityProperties;
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Predicate)->Values)
			{
				const TSharedPtr<FJsonObject>* Object = nullptr;
				Pair.Value->TryGetObject(Object);
				bool Flag = false;
				FString Color;
				FString SpecificType;
				if (Pair.Key == TEXT("flags") && Object && (*Object)->Values.Num() == 1 && (*Object)->TryGetBoolField(TEXT("is_on_fire"), Flag))
				{
					Result.OnFire = Flag;
				}
				else if (Pair.Key == TEXT("components") && Object && (*Object)->Values.Num() == 1
					&& (*Object)->TryGetStringField(TEXT("minecraft:sheep/color"), Color))
				{
					Result.SheepColor = Color;
				}
				else if (Pair.Key == TEXT("type_specific") && Object && (*Object)->Values.Num() == 2
					&& (*Object)->TryGetStringField(TEXT("type"), SpecificType) && SpecificType == TEXT("minecraft:sheep")
					&& (*Object)->TryGetBoolField(TEXT("sheared"), Flag))
				{
					Result.Sheared = Flag;
				}
				else
				{
					Problem(TEXT("entity_properties s ") + Pair.Key);
					Result.Kind = EKind::Never;
				}
			}
			return Result;
		}

		TArray<FLootTable::FFunction> Functions(const FJsonObject& Owner)
		{
			using EKind = FLootTable::FFunction::EKind;
			TArray<FLootTable::FFunction> Result;
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (!Owner.TryGetArrayField(TEXT("functions"), List))
			{
				return Result;
			}
			for (const TSharedPtr<FJsonValue>& Value : *List)
			{
				const TSharedPtr<FJsonObject> Json = Value->AsObject();
				FLootTable::FFunction Function;
				Function.Conditions = Conditions(*Json);
				const FString Type = TypeOf(*Json, TEXT("function"));
				if (Type == TEXT("set_count"))
				{
					Function.Kind = EKind::SetCount;
					Function.Count = Number(Json->TryGetField(TEXT("count")));
					Json->TryGetBoolField(TEXT("add"), Function.bAdd);
				}
				else if (Type == TEXT("apply_bonus"))
				{
					const FString Formula = TypeOf(*Json, TEXT("formula"));
					const TSharedPtr<FJsonObject>* Parameters = nullptr;
					Json->TryGetObjectField(TEXT("parameters"), Parameters);
					if (Formula == TEXT("ore_drops"))
					{
						Function.Kind = EKind::OreDrops;
					}
					else if (Formula == TEXT("uniform_bonus_count"))
					{
						Function.Kind = EKind::UniformBonusCount;
					}
					else if (Formula == TEXT("binomial_with_bonus_count") && Parameters)
					{
						Function.Kind = EKind::BinomialBonusCount;
						Function.Extra = (int32)(*Parameters)->GetNumberField(TEXT("extra"));
						Function.Probability = (float)(*Parameters)->GetNumberField(TEXT("probability"));
					}
					else
					{
						Problem(TEXT("apply_bonus ") + Formula);
					}
				}
				else if (Type == TEXT("limit_count"))
				{
					Function.Kind = EKind::LimitCount;
					const TSharedPtr<FJsonObject>* Limit = nullptr;
					if (Json->TryGetObjectField(TEXT("limit"), Limit))
					{
						if ((*Limit)->HasField(TEXT("min")))
						{
							Function.Min = Number((*Limit)->TryGetField(TEXT("min")));
						}
						if ((*Limit)->HasField(TEXT("max")))
						{
							Function.Max = Number((*Limit)->TryGetField(TEXT("max")));
						}
					}
				}
				else if (Type == TEXT("furnace_smelt"))
				{
					Function.Kind = EKind::FurnaceSmelt;
				}
				else if (Type != TEXT("explosion_decay") && Type != TEXT("copy_components") && Type != TEXT("copy_state")
					&& Type != TEXT("enchanted_count_increase"))
				{
					// explosion_decay bez eksplozije ne radi nista; copy_components i copy_state
					// prepisuju ime i stanje u predmet, a predmeti u igri to jos ne nose;
					// enchanted_count_increase (Looting) uz razinu 0 ne mijenja nista
					Problem(TEXT("funkcija ") + Type);
				}
				Result.Add(MoveTemp(Function));
			}
			return Result;
		}

		FLootTable::FEntry Entry(const TSharedPtr<FJsonObject>& Json)
		{
			using EKind = FLootTable::FEntry::EKind;
			FLootTable::FEntry Result;
			const FString Type = TypeOf(*Json, TEXT("type"));
			Result.Conditions = Conditions(*Json);
			Result.Functions = Functions(*Json);
			double Weight = 1.0;
			Json->TryGetNumberField(TEXT("weight"), Weight);
			Result.Weight = (int32)Weight;

			if (Type == TEXT("item"))
			{
				Result.Kind = EKind::Item;
				const FString Id = Json->GetStringField(TEXT("name"));
				Result.Item = FLootTable::ItemFromId(Id);
				if (Result.Item == EItemType::None)
				{
					Problem(TEXT("predmet ") + Id);
				}
			}
			else if (Type == TEXT("empty"))
			{
				Result.Kind = EKind::Empty;
			}
			else if (Type == TEXT("loot_table") && Json->TryGetStringField(TEXT("value"), Result.TableId))
			{
				// NestedLootTable s imenom tablice (ne s tablicom upisanom u unos)
				Result.Kind = EKind::LootTable;
				Result.TableId.RemoveFromStart(TEXT("minecraft:"));
			}
			else if (Type == TEXT("dynamic") && Json->TryGetStringField(TEXT("name"), Result.TableId))
			{
				// DynamicLoot: predmete daje sadrzaj bloka (krhotine ukrasne posude)
				Result.Kind = EKind::Dynamic;
				Result.TableId.RemoveFromStart(TEXT("minecraft:"));
			}
			else if (Type == TEXT("alternatives") || Type == TEXT("group") || Type == TEXT("sequence"))
			{
				Result.Kind = Type == TEXT("alternatives") ? EKind::Alternatives : Type == TEXT("group") ? EKind::Group : EKind::Sequence;
				for (const TSharedPtr<FJsonValue>& Child : Json->GetArrayField(TEXT("children")))
				{
					Result.Children.Add(Entry(Child->AsObject()));
				}
			}
			else
			{
				Problem(TEXT("unos ") + Type);
			}
			return Result;
		}
	};

	bool TestConditions(const TArray<FLootTable::FCondition>& Conditions, const FLootContext& Context);

	bool TestCondition(const FLootTable::FCondition& Condition, const FLootContext& Context)
	{
		using EKind = FLootTable::FCondition::EKind;
		switch (Condition.Kind)
		{
		case EKind::Always:
			return true;
		case EKind::EntityProperties:
			if (!Context.bHasEntity || (Condition.OnFire.IsSet() && Condition.OnFire.GetValue() != Context.bEntityOnFire))
			{
				return false;
			}
			if (!Condition.SheepColor.IsEmpty() || Condition.Sheared.IsSet())
			{
				// Predikat ovce na liku koji nije ovca ne prolazi
				return !Context.SheepColor.IsEmpty()
					&& (Condition.SheepColor.IsEmpty() || Condition.SheepColor == Context.SheepColor)
					&& (!Condition.Sheared.IsSet() || Condition.Sheared.GetValue() == Context.bSheared);
			}
			return true;
		case EKind::AllOf:
			return TestConditions(Condition.Terms, Context);
		case EKind::AnyOf:
			for (const FLootTable::FCondition& Term : Condition.Terms)
			{
				if (TestCondition(Term, Context))
				{
					return true;
				}
			}
			return false;
		case EKind::Inverted:
			return !TestCondition(Condition.Terms[0], Context);
		case EKind::LocationCheck:
			return Context.CheckLocation && Context.CheckLocation(Condition.Offset, Condition.Block, Condition.Properties);
		case EKind::TableBonus:
			// Razina zacaranja je 0: Chances[0]
			return Condition.Chances.Num() > 0 && Context.Random->GetFraction() < Condition.Chances[0];
		case EKind::RandomChance:
			return Context.Random->GetFraction() < Condition.Chance.GetFloat(*Context.Random);
		case EKind::BlockState:
			if (Context.Block != Condition.Block || !Context.BlockDef)
			{
				return false;
			}
			for (const FLootStateMatch& Property : Condition.Properties)
			{
				if (!Property.Matches(Context.State))
				{
					return false;
				}
			}
			return true;
		case EKind::MatchTool:
			if (Condition.bNeedsEnchantment || Context.Tool == EItemType::None)
			{
				return false;
			}
			return Condition.Items.Num() == 0 || Condition.Items.Contains(Context.Tool);
		default:
			return false;
		}
	}

	bool TestConditions(const TArray<FLootTable::FCondition>& Conditions, const FLootContext& Context)
	{
		for (const FLootTable::FCondition& Condition : Conditions)
		{
			if (!TestCondition(Condition, Context))
			{
				return false;
			}
		}
		return true;
	}

	/** Funkcije redom, svaka samo ako joj prolaze uvjeti (LootItemConditionalFunction); mijenjaju broj komada ili predmet */
	void ApplyFunctions(const TArray<FLootTable::FFunction>& Functions, FLootDrop& Drop, const FLootContext& Context)
	{
		int32& Count = Drop.Count;
		using EKind = FLootTable::FFunction::EKind;
		FRandomStream& Random = *Context.Random;
		for (const FLootTable::FFunction& Function : Functions)
		{
			if (!TestConditions(Function.Conditions, Context))
			{
				continue;
			}
			switch (Function.Kind)
			{
			case EKind::SetCount:
				Count = (Function.bAdd ? Count : 0) + Function.Count.GetInt(Random);
				break;
			case EKind::OreDrops:
				// Fortune 0: broj ostaje
				break;
			case EKind::UniformBonusCount:
				// count + nextInt(bonusMultiplier * 0 + 1) = count
				break;
			case EKind::BinomialBonusCount:
				// for (i < 0 + extra) if (nextFloat < probability) count++
				for (int32 i = 0; i < Function.Extra; i++)
				{
					Count += Random.GetFraction() < Function.Probability ? 1 : 0;
				}
				break;
			case EKind::LimitCount:
				if (Function.Min.IsSet())
				{
					Count = FMath::Max(Count, Function.Min->GetInt(Random));
				}
				if (Function.Max.IsSet())
				{
					Count = FMath::Min(Count, Function.Max->GetInt(Random));
				}
				break;
			case EKind::FurnaceSmelt:
			{
				// SmeltItemFunction: rezultat recepta taljenja (RecipeType.SMELTING) s istim brojem komada; bez recepta predmet ostaje
				const EItemType Smelted = Context.Smelt && Drop.Item != EItemType::None ? Context.Smelt(Drop.Item) : EItemType::None;
				if (Smelted != EItemType::None)
				{
					Drop.Item = Smelted;
				}
				break;
			}
			default:
				break;
			}
		}
	}

	/** LootPoolEntryContainer.expand: true = unos (ili dijete) se moze izvuci */
	bool Expand(const FLootTable::FEntry& Entry, const FLootContext& Context, TArray<const FLootTable::FEntry*>& Out)
	{
		using EKind = FLootTable::FEntry::EKind;
		if (Entry.Kind == EKind::Unknown || !TestConditions(Entry.Conditions, Context))
		{
			return false;
		}
		switch (Entry.Kind)
		{
		case EKind::Item:
		case EKind::Empty:
		case EKind::LootTable:
		case EKind::Dynamic:
			Out.Add(&Entry);
			return true;
		case EKind::Alternatives:
			for (const FLootTable::FEntry& Child : Entry.Children)
			{
				if (Expand(Child, Context, Out))
				{
					return true;
				}
			}
			return false;
		case EKind::Group:
			for (const FLootTable::FEntry& Child : Entry.Children)
			{
				Expand(Child, Context, Out);
			}
			return true;
		case EKind::Sequence:
			for (const FLootTable::FEntry& Child : Entry.Children)
			{
				if (!Expand(Child, Context, Out))
				{
					return false;
				}
			}
			return true;
		default:
			return false;
		}
	}
}

int32 FLootTable::FNumber::GetInt(FRandomStream& Random) const
{
	switch (Kind)
	{
	case EKind::Uniform:
		return NextIntBetween(Random, Args[0].GetInt(Random), Args[1].GetInt(Random));
	case EKind::Binomial:
	{
		const int32 N = Args[0].GetInt(Random);
		const float P = Args[1].GetFloat(Random);
		int32 Hits = 0;
		for (int32 i = 0; i < N; i++)
		{
			Hits += Random.GetFraction() < P ? 1 : 0;
		}
		return Hits;
	}
	default:
		// NumberProvider.getInt: Math.round(getFloat())
		return FMath::FloorToInt(Value + 0.5f);
	}
}

float FLootTable::FNumber::GetFloat(FRandomStream& Random) const
{
	switch (Kind)
	{
	case EKind::Uniform:
	{
		const float Min = Args[0].GetFloat(Random);
		const float Max = Args[1].GetFloat(Random);
		return Min >= Max ? Min : Min + Random.GetFraction() * (Max - Min);
	}
	case EKind::Binomial:
		return (float)GetInt(Random);
	default:
		return Value;
	}
}

TSharedPtr<FLootTable> FLootTable::Parse(const FJsonObject& Json, TArray<FString>& OutProblems, const TMap<FString, TArray<EItemType>>* ItemTags,
	TFunction<const FBlockDefinition*(EBlockType Block)> FindBlock)
{
	FParser Parser{ OutProblems, ItemTags, MoveTemp(FindBlock) };
	TSharedPtr<FLootTable> Table = MakeShared<FLootTable>();
	Table->Functions = Parser.Functions(Json);

	const TArray<TSharedPtr<FJsonValue>>* Pools = nullptr;
	if (Json.TryGetArrayField(TEXT("pools"), Pools))
	{
		for (const TSharedPtr<FJsonValue>& Value : *Pools)
		{
			const TSharedPtr<FJsonObject> PoolJson = Value->AsObject();
			FPool& Pool = Table->Pools.AddDefaulted_GetRef();
			Pool.Rolls = Parser.Number(PoolJson->TryGetField(TEXT("rolls")));
			Pool.BonusRolls = Parser.Number(PoolJson->TryGetField(TEXT("bonus_rolls")));
			Pool.Conditions = Parser.Conditions(*PoolJson);
			Pool.Functions = Parser.Functions(*PoolJson);
			for (const TSharedPtr<FJsonValue>& Entry : PoolJson->GetArrayField(TEXT("entries")))
			{
				Pool.Entries.Add(Parser.Entry(Entry->AsObject()));
			}
		}
	}
	return Table;
}

void FLootTable::GetRandomItems(const FLootContext& Context, TArray<FLootDrop>& OutDrops) const
{
	check(Context.Random);
	FRandomStream& Random = *Context.Random;
	for (const FPool& Pool : Pools)
	{
		if (!TestConditions(Pool.Conditions, Context))
		{
			continue;
		}
		// Sreca je 0: bonus_rolls ne dodaju izvlacenja
		const int32 Rolls = Pool.Rolls.GetInt(Random) + FMath::FloorToInt(Pool.BonusRolls.GetFloat(Random) * 0.f);
		for (int32 Roll = 0; Roll < Rolls; Roll++)
		{
			// LootPool.addRandomItem: skupi sve unose koji se mogu izvuci, pa jedan po tezini
			TArray<const FEntry*> Candidates;
			int32 TotalWeight = 0;
			for (const FEntry& Entry : Pool.Entries)
			{
				const int32 Before = Candidates.Num();
				Expand(Entry, Context, Candidates);
				for (int32 Index = Candidates.Num() - 1; Index >= Before; Index--)
				{
					if (Candidates[Index]->Weight <= 0)
					{
						Candidates.RemoveAt(Index);
					}
					else
					{
						TotalWeight += Candidates[Index]->Weight;
					}
				}
			}
			if (TotalWeight == 0 || Candidates.Num() == 0)
			{
				continue;
			}
			const FEntry* Chosen = Candidates[0];
			if (Candidates.Num() > 1)
			{
				int32 Pick = Random.RandHelper(TotalWeight);
				for (const FEntry* Candidate : Candidates)
				{
					Pick -= Candidate->Weight;
					if (Pick < 0)
					{
						Chosen = Candidate;
						break;
					}
				}
			}
			// Predmet nastaje s jednim komadom; unos loot_table daje sve sto izvuce njegova tablica
			// (NestedLootTable.createItemStack). Na svaki komad funkcije unosa, pa bazena, pa tablice.
			TArray<FLootDrop> Produced;
			if (Chosen->Kind == FEntry::EKind::Item)
			{
				Produced.Add({ Chosen->Item, 1 });
			}
			else if (Chosen->Kind == FEntry::EKind::LootTable && Context.ResolveTable)
			{
				if (const FLootTable* Nested = Context.ResolveTable(Chosen->TableId))
				{
					Nested->GetRandomItems(Context, Produced);
				}
			}
			else if (Chosen->Kind == FEntry::EKind::Dynamic && Context.DynamicDrops)
			{
				Context.DynamicDrops(Chosen->TableId, Produced);
			}
			for (FLootDrop& Drop : Produced)
			{
				ApplyFunctions(Chosen->Functions, Drop, Context);
				ApplyFunctions(Pool.Functions, Drop, Context);
				ApplyFunctions(Functions, Drop, Context);
				if (Drop.Item != EItemType::None && Drop.Count > 0)
				{
					OutDrops.Add(Drop);
				}
			}
		}
	}
}

EItemType FLootTable::ItemFromId(const FString& Id)
{
	const int64 Value = StaticEnum<EItemType>()->GetValueByNameString(OurName(Id));
	return Value == INDEX_NONE ? EItemType::None : (EItemType)Value;
}

EBlockType FLootTable::BlockFromId(const FString& Id)
{
	const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(OurName(Id));
	return Value == INDEX_NONE ? EBlockType::Air : (EBlockType)Value;
}
