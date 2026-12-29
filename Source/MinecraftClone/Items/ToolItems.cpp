#include "ToolItems.h"
#include "BlockRegistry.h"
#include "CopperBlock.h"
#include "ItemStack.h"

namespace BSP = BlockStateProperties;

EBlockUseResult FAxeItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	const FIntVector Pos = Context.ClickedPos;
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return EBlockUseResult::Pass;
	}

	// AxeItem.evaluateNewBlockState: guljenje u oguljeni blok s istom osi (item.axe.strip)
	if (Def->StrippedBlock != EBlockType::Air)
	{
		const FBlockDefinition* StrippedDef = Level.GetRegistry()->GetBlockDefinition(Def->StrippedBlock);
		const TOptional<EBlockAxis> Axis = Def->GetOptionalValue(Level.GetBlockStateAt(Pos), BSP::Axis);
		const uint16 State = StrippedDef && Axis.IsSet() && StrippedDef->HasProperty(BSP::Axis) ? StrippedDef->SetValue(0, BSP::Axis, Axis.GetValue()) : 0;
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, Def->StrippedBlock, State);
		Level.PlayEventSoundAt(Pos, TEXT("item.axe.strip"));
		return EBlockUseResult::Success;
	}
	// Prethodni stupanj oksidacije (item.axe.scrape, dogadaj 3005)
	if (Def->WeatheringPrevious != EBlockType::Air)
	{
		WeatheringCopper::ChangeBlock(Level, Pos, *Def, Def->WeatheringPrevious);
		Level.PlayEventSoundAt(Pos, TEXT("item.axe.scrape"));
		Level.SpawnCopperParticles(Pos, ECopperParticle::Scrape);
		return EBlockUseResult::Success;
	}
	// Inacica bez voska (item.axe.wax_off, dogadaj 3004)
	if (Def->UnwaxedBlock != EBlockType::Air)
	{
		WeatheringCopper::ChangeBlock(Level, Pos, *Def, Def->UnwaxedBlock);
		Level.PlayEventSoundAt(Pos, TEXT("item.axe.wax_off"));
		Level.SpawnCopperParticles(Pos, ECopperParticle::WaxOff);
		return EBlockUseResult::Success;
	}
	return EBlockUseResult::Pass;
}

EBlockUseResult FShovelItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	// ShovelItem.useOn: ne klikom na donju stranicu i samo ako je iznad zrak; svira item.shovel.flatten
	const FIntVector Pos = Context.ClickedPos;
	if (Context.ClickedFace.Z < 0 || !Level.GetRegistry()->HasBlockTag(Level.GetBlockTypeAt(Pos), TEXT("shovel_flattenable"))
		|| Level.GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) != EBlockType::Air)
	{
		return EBlockUseResult::Pass;
	}
	Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::DirtPath);
	Level.PlayEventSoundAt(Pos, TEXT("item.shovel.flatten"));
	return EBlockUseResult::Success;
}
