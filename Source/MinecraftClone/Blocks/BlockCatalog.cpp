#include "BlockCatalog.h"

const FBlockDefinition* FBlockCatalog::FindForItem(EItemType Item) const
{
	const EBlockType* Type = ItemToBlock.Find(Item);
	return Type ? Find(*Type) : nullptr;
}

EBlockType FBlockCatalog::GetBlockTypeForItem(EItemType Item) const
{
	const EBlockType* Type = ItemToBlock.Find(Item);
	return Type ? *Type : EBlockType::Air;
}

EItemType FBlockCatalog::GetItemTypeForBlock(EBlockType Type) const
{
	const EItemType* Item = BlockToItem.Find(Type);
	return Item ? *Item : EItemType::None;
}

bool FBlockCatalog::HasTag(EBlockType Type, FName Tag) const
{
	const TSet<EBlockType>* Members = Tags.Find(Tag);
	return Members && Members->Contains(Type);
}

EBlockType FBlockCatalog::GetPottedBlock(EBlockType Plant) const
{
	const EBlockType* Potted = PottedByContent.Find(Plant);
	return Potted ? *Potted : EBlockType::Air;
}

int32 FBlockCatalog::GetCopperAge(EBlockType Type) const
{
	const FBlockDefinition* Def = Find(Type);
	if (Def && Def->WeatheringAge < 0 && Def->UnwaxedBlock != EBlockType::Air)
	{
		Def = Find(Def->UnwaxedBlock);
	}
	return Def ? Def->WeatheringAge : -1;
}
