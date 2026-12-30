#include "SpawnEggItem.h"
#include "BlockRegistry.h"
#include "ItemStack.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

EBlockUseResult FSpawnEggItem::UseOn(IVoxelLevelAccessor& Level, const FItemUseOnContext& Context, FInventorySlot& Held) const
{
	const FItemDefinition* ItemDef = Level.GetRegistry()->GetItemDefinition(Held.ItemType);
	if (!ItemDef || !ItemDef->SpawnEgg.IsValid())
	{
		return EBlockUseResult::Pass;
	}
	const FSpawnEggDefinition& Egg = ItemDef->SpawnEgg;
	const FIntVector Clicked = Context.ClickedPos;

	// Stvaratelj (Spawner) dobije vrstu iz jajeta (setEntityId), jaje se potrosi
	if (GetBehaviorAt(Level, Clicked) == EBlockBehavior::Spawner)
	{
		FSpawnerBlockEntity* Entity = CastBlockEntity<FSpawnerBlockEntity>(Level.GetBlockEntity(Clicked));
		if (!Entity)
		{
			return EBlockUseResult::Fail;
		}
		Entity->Spawner.Entity = Egg.Entity;
		Entity->SetChanged(Level, Clicked);
		Held.Shrink();
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] stvaratelj (%d, %d, %d) stvara %s"), Clicked.X, Clicked.Y, Clicked.Z, *Egg.Entity.ToString());
		return EBlockUseResult::Success;
	}

	// Inace stvorenje na kliknutom bloku ako mu je kolizija prazna, a na susjedu do kliknute stranice ako nije
	TArray<FBox> ClickedBoxes;
	Level.GetCellCollisionBoxes(Clicked, ClickedBoxes);
	const FIntVector Target = ClickedBoxes.Num() == 0 ? Clicked : Clicked + Context.ClickedFace;
	const bool bOffsetYMore = Target != Clicked && Context.ClickedFace == FIntVector(0, 0, 1);
	const FEntityTypeDefinition* Type = Level.GetRegistry()->GetEntityType(Egg.Entity);
	if (!Type || !Level.HasCreatureClass(Egg.Entity))
	{
		return EBlockUseResult::Fail;
	}

	// EntityType.create + getYOffset: kutija stvorenja od vrha celije spusti se do kolizije u celiji (i onoj ispod
	// kad je kliknuta gornja stranica), najvise 1 (2) bloka; stopala su na dnu celije + 1 + pomak
	const FVector StartFeet(Target.X, Target.Y, Target.Z + 0.5);
	const FBox Start(FVector(StartFeet.X - Type->Width * 0.5, StartFeet.Y - Type->Width * 0.5, StartFeet.Z),
		FVector(StartFeet.X + Type->Width * 0.5, StartFeet.Y + Type->Width * 0.5, StartFeet.Z + Type->Height));
	double Move = bOffsetYMore ? -2.0 : -1.0;
	TArray<FBox> Boxes;
	Level.GetCellCollisionBoxes(Target, Boxes);
	if (bOffsetYMore)
	{
		Level.GetCellCollisionBoxes(Target - FIntVector(0, 0, 1), Boxes);
	}
	for (const FBox& Box : Boxes)
	{
		const bool bOverlapsXY = Box.Min.X < Start.Max.X - VoxelConstants::TouchEpsilon && Box.Max.X > Start.Min.X + VoxelConstants::TouchEpsilon
			&& Box.Min.Y < Start.Max.Y - VoxelConstants::TouchEpsilon && Box.Max.Y > Start.Min.Y + VoxelConstants::TouchEpsilon;
		if (bOverlapsXY && Box.Max.Z <= Start.Min.Z + VoxelConstants::TouchEpsilon)
		{
			Move = FMath::Max(Move, Box.Max.Z - Start.Min.Z);
		}
	}
	const double YOffset = 1.0 + Move;
	// snapTo s nasumicnim kutom (Mth.wrapDegrees(random.nextFloat() * 360))
	const float McYaw = FRotator::NormalizeAxis(Level.GetSpawnerRandom().FRand() * 360.f);
	if (!Level.SpawnCreature(Egg.Entity, FVector(Target.X, Target.Y, Target.Z - 0.5 + YOffset), McYaw))
	{
		return EBlockUseResult::Fail;
	}
	Held.Shrink();
	return EBlockUseResult::Success;
}
