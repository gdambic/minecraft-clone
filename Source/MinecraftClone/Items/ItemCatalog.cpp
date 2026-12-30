#include "ItemCatalog.h"

float FItemCatalog::GetCompostChance(EItemType Item) const
{
	// Object2FloatMap.defaultReturnValue(-1)
	const float* Chance = CompostChances.Find(Item);
	return Chance ? *Chance : -1.f;
}
