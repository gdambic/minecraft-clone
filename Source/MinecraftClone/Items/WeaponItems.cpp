#include "WeaponItems.h"
#include "BowComponent.h"
#include "MaceComponent.h"
#include "ItemStack.h"
#include "GameFramework/Actor.h"

bool FBowItem::Use(AActor& Player, FInventorySlot& Held) const
{
	UBowComponent* Bow = Player.FindComponentByClass<UBowComponent>();
	if (!Bow)
	{
		return false;
	}
	Bow->StartUsing(Held.ItemType);
	return true;
}

bool FMaceItem::StartAttack(AActor& Player) const
{
	UMaceComponent* Mace = Player.FindComponentByClass<UMaceComponent>();
	if (!Mace)
	{
		return false;
	}
	Mace->PressAttack();
	return true;
}

void FMaceItem::StopAttack(AActor& Player) const
{
	if (UMaceComponent* Mace = Player.FindComponentByClass<UMaceComponent>())
	{
		Mace->ReleaseAttack();
	}
}
