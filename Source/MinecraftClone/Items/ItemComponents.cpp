#include "ItemComponents.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"
#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"

namespace ItemAttributes
{
	const FName AttackDamage(TEXT("attack_damage"));
	const FName AttackSpeed(TEXT("attack_speed"));
	const FName MainHand(TEXT("mainhand"));
}

float FToolComponent::GetMiningSpeed(EBlockType Type) const
{
	for (const FToolRule& Rule : Rules)
	{
		if (Rule.Speed.IsSet() && Rule.Blocks.Contains(Type))
		{
			return Rule.Speed.GetValue();
		}
	}
	return DefaultMiningSpeed;
}

bool FToolComponent::IsCorrectForDrops(EBlockType Type) const
{
	for (const FToolRule& Rule : Rules)
	{
		if (Rule.bCorrectForDrops.IsSet() && Rule.Blocks.Contains(Type))
		{
			return Rule.bCorrectForDrops.GetValue();
		}
	}
	return false;
}

TSharedPtr<const FToolComponent> FToolComponent::FromJson(const FJsonObject& Json, const UBlockRegistry& Registry)
{
	TSharedPtr<FToolComponent> Tool = MakeShared<FToolComponent>();
	double Number = 0.0;
	if (Json.TryGetNumberField(TEXT("defaultMiningSpeed"), Number))
	{
		Tool->DefaultMiningSpeed = (float)Number;
	}
	Json.TryGetNumberField(TEXT("damagePerBlock"), Tool->DamagePerBlock);

	const TArray<TSharedPtr<FJsonValue>>* Rules = nullptr;
	if (!Json.TryGetArrayField(TEXT("rules"), Rules))
	{
		return nullptr;
	}
	for (const TSharedPtr<FJsonValue>& Value : *Rules)
	{
		const TSharedPtr<FJsonObject>* RuleJson = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(RuleJson))
		{
			return nullptr;
		}
		FToolRule& Rule = Tool->Rules.AddDefaulted_GetRef();
		FString Tag;
		const TArray<TSharedPtr<FJsonValue>>* Blocks = nullptr;
		if ((*RuleJson)->TryGetStringField(TEXT("tag"), Tag))
		{
			// Oznaka bez ijednog bloka igre (mineable/hoe) je prazan skup, kao prazna oznaka u Minecraftu
			if (const TSet<EBlockType>* Members = Registry.GetBlockTagMembers(FName(*Tag)))
			{
				Rule.Blocks = *Members;
			}
		}
		else if ((*RuleJson)->TryGetArrayField(TEXT("blocks"), Blocks))
		{
			for (const TSharedPtr<FJsonValue>& Name : *Blocks)
			{
				const int64 Block = StaticEnum<EBlockType>()->GetValueByNameString(Name->AsString());
				if (Block != INDEX_NONE)
				{
					Rule.Blocks.Add((EBlockType)Block);
				}
			}
		}
		if ((*RuleJson)->TryGetNumberField(TEXT("speed"), Number))
		{
			// Float.MAX_VALUE (mac na bambusu) stane u float tek nakon pretvorbe iz double
			Rule.Speed = (float)FMath::Min(Number, (double)TNumericLimits<float>::Max());
		}
		bool bCorrect = false;
		if ((*RuleJson)->TryGetBoolField(TEXT("correctForDrops"), bCorrect))
		{
			Rule.bCorrectForDrops = bCorrect;
		}
	}
	return Tool;
}

double FItemAttributeModifiers::Compute(FName Attribute, double Base, FName Slot) const
{
	double Value = Base;
	for (const FAttributeModifierEntry& Entry : Modifiers)
	{
		// EquipmentSlotGroup.test: skupina "hand" pokriva obje ruke, "any" sva polja
		const bool bSlot = Entry.Slot == Slot || Entry.Slot == TEXT("any")
			|| (Entry.Slot == TEXT("hand") && (Slot == ItemAttributes::MainHand || Slot == TEXT("offhand")));
		if (!bSlot || Entry.Attribute != Attribute)
		{
			continue;
		}
		switch (Entry.Operation)
		{
		case EAttributeOperation::AddValue: Value += Entry.Amount; break;
		case EAttributeOperation::AddMultipliedBase: Value += Entry.Amount * Base; break;
		case EAttributeOperation::AddMultipliedTotal: Value += Entry.Amount * Value; break;
		}
	}
	return Value;
}

FItemAttributeModifiers FItemAttributeModifiers::FromJson(const TArray<TSharedPtr<FJsonValue>>& Json)
{
	FItemAttributeModifiers Result;
	for (const TSharedPtr<FJsonValue>& Value : Json)
	{
		const TSharedPtr<FJsonObject>* EntryJson = nullptr;
		if (!Value.IsValid() || !Value->TryGetObject(EntryJson))
		{
			continue;
		}
		FAttributeModifierEntry Entry;
		Entry.Attribute = FName(*(*EntryJson)->GetStringField(TEXT("attribute")));
		Entry.Amount = (*EntryJson)->GetNumberField(TEXT("amount"));
		Entry.Slot = FName(*(*EntryJson)->GetStringField(TEXT("slot")));
		const FString Operation = (*EntryJson)->GetStringField(TEXT("operation"));
		if (Operation == TEXT("add_value"))
		{
			Entry.Operation = EAttributeOperation::AddValue;
		}
		else if (Operation == TEXT("add_multiplied_base"))
		{
			Entry.Operation = EAttributeOperation::AddMultipliedBase;
		}
		else if (Operation == TEXT("add_multiplied_total"))
		{
			Entry.Operation = EAttributeOperation::AddMultipliedTotal;
		}
		else
		{
			UE_LOG(LogVoxelData, Error, TEXT("ItemComponents: nepoznata operacija atributa '%s' - preskacem"), *Operation);
			continue;
		}
		Result.Modifiers.Add(Entry);
	}
	return Result;
}
