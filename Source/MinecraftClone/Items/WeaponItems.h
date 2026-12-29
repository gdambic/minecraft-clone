// Oruzja koja preuzimaju tipku: luk (Minecraftov BowItem) i buzdovan (Terrarijin cep, Docs/PLAN_Mace.md). Oba zovu
// svoju komponentu na liku.

#pragma once

#include "ItemBehavior.h"

/** BowItem.use: igrac pocne napinjati luk (UBowComponent), ako ima strijelu */
class FBowItem : public FItemBehavior
{
public:
	virtual bool Use(AActor& Player, FInventorySlot& Held) const override;
};

/** Buzdovan: lijeva tipka vrti i baca kuglu (UMaceComponent) umjesto kopanja i udarca */
class FMaceItem : public FItemBehavior
{
public:
	virtual bool StartAttack(AActor& Player) const override;
	virtual void StopAttack(AActor& Player) const override;
};
