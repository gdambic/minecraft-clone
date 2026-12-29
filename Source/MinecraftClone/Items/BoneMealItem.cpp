#include "BoneMealItem.h"
#include "BlockRegistry.h"
#include "CopperBlock.h"
#include "ItemStack.h"

EBlockUseResult FBoneMealItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	// BoneMealItem.useOn -> growCrop; cestice i zvuk su dogadaj 1505 u ApplyBoneMeal
	if (!Level.ApplyBoneMeal(Context.ClickedPos))
	{
		return EBlockUseResult::Pass;
	}
	Held.Shrink();
	return EBlockUseResult::Success;
}

EBlockUseResult FHoneycombItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	// HoneycombItem.useOn: blok iz WAXABLES postane inacica s voskom (withPropertiesOf), dogadaj 3003 (cestice WAX_ON i
	// item.honeycomb.wax_on); bez toga PASS i sace se ne trosi
	const FIntVector Pos = Context.ClickedPos;
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
	if (!Def || Def->WaxedBlock == EBlockType::Air)
	{
		return EBlockUseResult::Pass;
	}
	WeatheringCopper::ChangeBlock(Level, Pos, *Def, Def->WaxedBlock);
	Level.SpawnCopperParticles(Pos, ECopperParticle::WaxOn);
	Level.PlayEventSoundAt(Pos, TEXT("item.honeycomb.wax_on"));
	Held.Shrink();
	return EBlockUseResult::Success;
}
