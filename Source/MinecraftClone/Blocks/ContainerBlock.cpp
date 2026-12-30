#include "ContainerBlock.h"
#include "BlockEntity.h"
#include "BlockRegistry.h"
#include "ChestMenu.h"
#include "FurnaceMenu.h"
#include "MinecraftClone.h"
#include "VegetationBlock.h"

using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

namespace
{
	constexpr int32 GComposterReadyLevel = 8;

	/** Dim i plamen na prednjoj stranici: 0.52 bloka od sredine prema naprijed, do 0.3 bloka lijevo ili desno */
	FVector FrontFacePosition(const FIntVector& Pos, const FIntVector& Facing, FRandomStream& Random, double MaxUp)
	{
		const double Sideways = Random.FRand() * 0.6 - 0.3;
		const double Up = Random.FRand() * MaxUp;
		return FVector(
			Pos.X + (Facing.X != 0 ? Facing.X * 0.52 : Sideways),
			Pos.Y + (Facing.Y != 0 ? Facing.Y * 0.52 : Sideways),
			Pos.Z - 0.5 + Up);
	}
}

// === PEC ===

bool FFurnaceBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	if (UInventoryComponent* Inventory = Context.MenuOpener ? Context.MenuOpener->GetMenuInventory() : nullptr)
	{
		const TSharedRef<FFurnaceMenu> Menu = MakeShared<FFurnaceMenu>(*Inventory, Pos);
		Menu->SetTitle(GetDefinition().DisplayName);
		Context.MenuOpener->OpenMenu(Menu);
		UE_LOG(LogMinecraftClone, Log, TEXT("Interact: Furnace na (%d,%d,%d)"), Pos.X, Pos.Y, Pos.Z);
	}
	return true;
}

bool ContainerBlock::OpenContainerMenu(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, const FBlockUseContext& Context)
{
	TArray<FIntVector> Positions;
	if (!Level.GetContainerPositions(Pos, Positions))
	{
		UE_LOG(LogMinecraftClone, Log, TEXT("Interact: skrinja na (%d,%d,%d) je blokirana"), Pos.X, Pos.Y, Pos.Z);
		return true;
	}
	if (UInventoryComponent* Inventory = Context.MenuOpener ? Context.MenuOpener->GetMenuInventory() : nullptr)
	{
		const TSharedRef<FChestMenu> Menu = MakeShared<FChestMenu>(*Inventory, Positions);
		// container.chestDouble, container.chest, container.barrel (en_us)
		Menu->SetTitle(Positions.Num() > 1 ? FText::FromString(TEXT("Large Chest")) : Def.DisplayName);
		Context.MenuOpener->OpenMenu(Menu);
		UE_LOG(LogMinecraftClone, Log, TEXT("Interact: spremnik na (%d,%d,%d), polja %d"), Pos.X, Pos.Y, Pos.Z, Menu->GetContainerSlotCount());
	}
	return true;
}

bool FChestBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	return ContainerBlock::OpenContainerMenu(Level, Pos, GetDefinition(), Context);
}

bool FBarrelBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	return ContainerBlock::OpenContainerMenu(Level, Pos, GetDefinition(), Context);
}

TOptional<uint16> FFurnaceBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// AbstractFurnaceBlock.getStateForPlacement: prednja stranica gleda suprotno od vodoravnog smjera u kojem igrac
	// gleda, dakle prema njemu
	return GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection * -1);
}

bool FFurnaceBlock::AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// FurnaceBlock.animateTick: samo dok gori. Dim i plamen nastaju na prednjoj stranici, do 6 piksela iznad dna
	// celije. U svakom desetom pozivu pucketa.
	const FBlockDefinition& Def = GetDefinition();
	if (!Def.GetValue(State, BSP::Lit))
	{
		return false;
	}
	const FIntVector Facing = Def.GetFacing(State);
	if (Def.FurnaceRecipeType != ECookingRecipeType::Smelting)
	{
		// BlastFurnaceBlock.animateTick: samo dim na prednjoj stranici, do 9 piksela iznad dna celije.
		// SmokerBlock.animateTick: dim nad sredinom, 1.1 bloka iznad dna. Oba u svakom desetom pozivu sviraju svoj zvuk.
		const bool bBlast = Def.FurnaceRecipeType == ECookingRecipeType::Blasting;
		if (Random.FRand() < 0.1f)
		{
			Level.PlayLocalSoundAt(Pos, bBlast ? TEXT("block.blastfurnace.fire_crackle") : TEXT("block.smoker.smoke"));
		}
		if (!bBlast)
		{
			Level.AddParticle(SmokeParticleKind, FVector(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.1));
			return true;
		}
		Level.AddParticle(SmokeParticleKind, FrontFacePosition(Pos, Facing, Random, 9.0 / 16.0));
		return true;
	}
	if (Random.FRand() < 0.1f)
	{
		Level.PlayFurnaceCrackle(Pos);
	}
	const FVector Position = FrontFacePosition(Pos, Facing, Random, 6.0 / 16.0);
	Level.AddParticle(SmokeParticleKind, Position);
	Level.AddParticle(FlameParticleKind, Position);
	return true;
}

// === SKRINJA ===

TOptional<FBlockCellState> FChestBlock::GetBlockForPlacement(const FBlockPlaceContext& Context) const
{
	// ChestBlock.getStateForPlacement; uz bakrenu skrinju nova polovica postane manje oksidirana od dvije, a druga
	// polovica zatim isti blok (SetPlacedBy)
	uint16 State = GetPlacementState(Context);
	const EBlockType Type = ResolveCopperPlacement(Context.Level, Context.Pos, State);
	return FBlockCellState{ Type, State };
}

void FChestBlock::SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	SyncPartner(Level, Pos);
}

FBlockCellState FChestBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// ChestBlock.updateShape: polovica ciji par vise nije skrinja postaje jednostruka; jednostruka postaje
	// suprotna polovica susjedne skrinje istog smjera koja je u paru prema njoj
	const FBlockDefinition& Def = GetDefinition();
	const EBlockType Type = Def.BlockType;
	const EChestType ChestType = Def.GetValue(State, BSP::ChestType);
	if (ChestType != EChestType::Single)
	{
		return { Type, CanConnectTo(Level, Type, Level.GetBlockTypeAt(Pos + GetConnectedDirection(Def, State)))
			? State : Def.SetValue(State, BSP::ChestType, EChestType::Single) };
	}
	const FIntVector Facing = Def.GetFacing(State);
	for (const FIntVector& Side : { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) })
	{
		if (!CanConnectTo(Level, Type, Level.GetBlockTypeAt(Pos + Side)))
		{
			continue;
		}
		const uint16 Other = Level.GetBlockStateAt(Pos + Side);
		const EChestType OtherType = Def.GetValue(Other, BSP::ChestType);
		if (OtherType != EChestType::Single && Def.GetFacing(Other) == Facing && GetConnectedDirection(Def, Other) == Side * -1)
		{
			return { Type, Def.SetValue(State, BSP::ChestType, OtherType == EChestType::Left ? EChestType::Right : EChestType::Left) };
		}
	}
	return { Type, State };
}

bool FChestBlock::CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	return GetDefinition().GetValue(State, BSP::ChestType) != EChestType::Right && !Level.IsContainerOpen(Pos);
}

bool FChestBlock::CanConnectTo(const IVoxelLevelReader& Level, EBlockType Type, EBlockType Other)
{
	if (Type == Other)
	{
		return true;
	}
	const UBlockRegistry* Registry = Level.GetRegistry();
	const FBlockDefinition* OtherDef = Registry && Other != EBlockType::Air ? Registry->GetBlockDefinition(Other) : nullptr;
	return OtherDef && OtherDef->Behavior == EBlockBehavior::Chest && Registry->HasBlockTag(Type, TEXT("copper_chests"))
		&& Registry->HasBlockTag(Other, TEXT("copper_chests"));
}

FIntVector FChestBlock::GetConnectedDirection(const FBlockDefinition& Def, uint16 State)
{
	const FIntVector Facing = Def.GetFacing(State);
	return Def.GetValue(State, BSP::ChestType) == EChestType::Left ? ClockWise(Facing) : CounterClockWise(Facing);
}

void FChestBlock::SyncPartner(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	const UBlockRegistry* Registry = Level.GetRegistry();
	const EBlockType Type = Level.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || Def->Behavior != EBlockBehavior::Chest)
	{
		return;
	}
	const uint16 State = Level.GetBlockStateAt(Pos);
	if (Def->GetValue(State, BSP::ChestType) == EChestType::Single)
	{
		return;
	}
	const FIntVector Other = Pos + GetConnectedDirection(*Def, State);
	const EBlockType OtherType = Level.GetBlockTypeAt(Other);
	const FBlockDefinition* OtherDef = OtherType != Type && CanConnectTo(Level, Type, OtherType) ? Registry->GetBlockDefinition(OtherType) : nullptr;
	if (!OtherDef)
	{
		return;
	}
	// Sadrzaj ostaje (shouldChangedStateKeepBlockEntity: nova vrsta je u oznaci copper_chests)
	if (FBlockEntity* Entity = Level.GetBlockEntity(Other, /*bCreate=*/false))
	{
		Entity->Type = Type;
	}
	Level.SetBlockType(Other.X, Other.Y, Other.Z, Type, Def->WithPropertiesOf(*OtherDef, Level.GetBlockStateAt(Other)));
}

uint16 FChestBlock::GetPlacementState(const FBlockPlaceContext& Context) const
{
	const FBlockDefinition& Def = GetDefinition();
	const EBlockType Type = Def.BlockType;
	const IVoxelLevelReader& Level = Context.Level;
	const FIntVector& Pos = Context.Pos;
	const FIntVector& ClickedFace = Context.ClickedFace;
	const bool bSecondaryUse = Context.bSecondaryUse;

	// ChestBlock.candidatePartnerFacing: jednostruka skrinja iste vrste na At daje svoj smjer
	const auto CandidatePartnerFacing = [&Level, &Def, Type](const FIntVector& At)
	{
		if (!CanConnectTo(Level, Type, Level.GetBlockTypeAt(At)))
		{
			return FIntVector::ZeroValue;
		}
		const uint16 Other = Level.GetBlockStateAt(At);
		return Def.GetValue(Other, BSP::ChestType) == EChestType::Single ? Def.GetFacing(Other) : FIntVector::ZeroValue;
	};

	FIntVector Facing = Context.HorizontalDirection * -1;
	EChestType ChestType = EChestType::Single;
	// Shift i klik na bocnu stranicu jednostruke skrinje: nova se spoji s njom ako ona ne gleda duz kliknute osi
	const bool bHorizontalFace = ClickedFace.Z == 0 && ClickedFace != FIntVector::ZeroValue;
	if (bHorizontalFace && bSecondaryUse)
	{
		const FIntVector Partner = CandidatePartnerFacing(Pos - ClickedFace);
		if (Partner != FIntVector::ZeroValue && (Partner.X == 0) != (ClickedFace.X == 0))
		{
			Facing = Partner;
			ChestType = CounterClockWise(Facing) == ClickedFace * -1 ? EChestType::Right : EChestType::Left;
		}
	}
	// ChestBlock.getChestType: bez Shifta se spoji s jednostrukom skrinjom istog smjera lijevo ili desno
	if (ChestType == EChestType::Single && !bSecondaryUse)
	{
		if (Facing == CandidatePartnerFacing(Pos + ClockWise(Facing)))
		{
			ChestType = EChestType::Left;
		}
		else if (Facing == CandidatePartnerFacing(Pos + CounterClockWise(Facing)))
		{
			ChestType = EChestType::Right;
		}
	}
	const uint16 State = Def.SetValue(0, BSP::Facing, Facing);
	return Def.SetValue(State, BSP::ChestType, ChestType);
}

EBlockType FChestBlock::ResolveCopperPlacement(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16& InOutState) const
{
	// getLeastOxidizedChestOfConnectedBlocks: druga polovica je bakrena skrinja; ako vosak ima samo jedna, obje se
	// gledaju bez voska (unwaxBlock); pobjeduje manje oksidirana, a nova pri jednakom stupnju zadrzi svoju vrstu
	const FBlockDefinition& Def = GetDefinition();
	const UBlockRegistry* Registry = Level.GetRegistry();
	if (!Registry || Def.GetValue(InOutState, BSP::ChestType) == EChestType::Single || !Registry->HasBlockTag(Def.BlockType, TEXT("copper_chests")))
	{
		return Def.BlockType;
	}
	const EBlockType PartnerType = Level.GetBlockTypeAt(Pos + GetConnectedDirection(Def, InOutState));
	const FBlockDefinition* Partner = Registry->GetBlockDefinition(PartnerType);
	if (!Partner || !Registry->HasBlockTag(PartnerType, TEXT("copper_chests")))
	{
		return Def.BlockType;
	}
	EBlockType Mine = Def.BlockType;
	EBlockType Theirs = PartnerType;
	const bool bMineWaxed = Def.UnwaxedBlock != EBlockType::Air;
	if (bMineWaxed != (Partner->UnwaxedBlock != EBlockType::Air))
	{
		Mine = bMineWaxed ? Def.UnwaxedBlock : Mine;
		Theirs = bMineWaxed ? Theirs : Partner->UnwaxedBlock;
	}
	const EBlockType Result = Registry->GetCopperAge(Mine) <= Registry->GetCopperAge(Theirs) ? Mine : Theirs;
	const FBlockDefinition* ResultDef = Registry->GetBlockDefinition(Result);
	if (!ResultDef)
	{
		return Def.BlockType;
	}
	InOutState = ResultDef->WithPropertiesOf(Def, InOutState);
	return Result;
}

// === BACVA, POLICA, POSUDA ===

TOptional<uint16> FBarrelBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// BarrelBlock.getStateForPlacement: facing = getNearestLookingDirection().getOpposite(), svih sest smjerova
	const FIntVector Directions[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, -1, 0), FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
	FIntVector Nearest = Directions[0];
	for (const FIntVector& Direction : Directions)
	{
		if ((FVector(Direction) | Context.LookDirection) > (FVector(Nearest) | Context.LookDirection))
		{
			Nearest = Direction;
		}
	}
	return GetDefinition().SetValue(0, BSP::Facing, Nearest * -1);
}

TOptional<uint16> FShelfBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// ShelfBlock.getStateForPlacement: facing = getHorizontalDirection().getOpposite(); powered = hasNeighborSignal,
	// a struje u igri nema
	return GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection * -1);
}

TOptional<uint16> FDecoratedPotBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// DecoratedPotBlock.getStateForPlacement: facing = getHorizontalDirection (bez okretanja), cracked = false
	return GetDefinition().SetValue(0, BSP::Facing, Context.HorizontalDirection);
}

// === KOMPOSTISTE, TEGLA, STVARATELJ ===

void FComposterBlock::OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// ComposterBlock.onPlace: postavljeno puno kompostiste (razina 7) postaje spremno za 20 tickova
	if (GetDefinition().GetValue(State, BSP::Level) == ComposterFullLevel)
	{
		Level.ScheduleBlockTick(Pos, ComposterReadyTicks);
	}
}

void FComposterBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// ComposterBlock.tick: razina 7 prelazi u sljedecu (cycle), uz block.composter.ready
	if (GetDefinition().GetOptionalValue(State, BSP::Level).Get(0) == ComposterFullLevel)
	{
		Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Level, GComposterReadyLevel));
		Level.PlayEventSoundAt(Pos, TEXT("block.composter.ready"));
	}
}

EBlockUseResult FComposterBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	const int32 Fill = GetDefinition().GetOptionalValue(State, BSP::Level).Get(0);
	const float Chance = InOutHeld.IsEmpty() ? -1.f : Level.GetRegistry()->GetCompostChance(InOutHeld.ItemType);
	if (Fill < GComposterReadyLevel && Chance >= 0.f)
	{
		if (Fill < ComposterFullLevel)
		{
			// levelEvent 1500 (handleFill): zvuk punjenja i deset iskri
			Level.PlayComposterFill(Pos, AddItem(Level, Pos, GetDefinition(), State, Chance));
			InOutHeld.Shrink();
		}
		return EBlockUseResult::Success;
	}
	return FBlockBehavior::UseItemOn(Level, Pos, State, InOutHeld, Context);
}

bool FComposterBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	if (GetDefinition().GetOptionalValue(State, BSP::Level).Get(0) != GComposterReadyLevel)
	{
		return false;
	}
	// extractProduce: ItemEntity na kutu celije + (0.5, 1.01, 0.5), pomaknut offsetRandomXZ(random, 0.7)
	FRandomStream& Random = Level.GetComposterRandom();
	const double OffsetX = (Random.FRand() - 0.5) * 0.7;
	const double OffsetY = (Random.FRand() - 0.5) * 0.7;
	Level.SpawnItemAt(FVector(Pos) + FVector(OffsetX, OffsetY, 0.51), EItemType::BoneMeal);
	Level.SetBlockStateAt(Pos, GetDefinition().SetValue(State, BSP::Level, 0));
	Level.PlayEventSoundAt(Pos, TEXT("block.composter.empty"));
	return true;
}

bool FComposterBlock::AddItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, uint16 State, float Chance)
{
	const int32 Fill = Def.GetOptionalValue(State, BSP::Level).Get(0);
	if (!((Fill == 0 && Chance > 0.f) || Level.GetComposterRandom().FRand() < Chance))
	{
		return false;
	}
	const int32 NewFill = Fill + 1;
	Level.SetBlockStateAt(Pos, Def.SetValue(State, BSP::Level, NewFill));
	if (NewFill == ComposterFullLevel)
	{
		Level.ScheduleBlockTick(Pos, ComposterReadyTicks);
	}
	return true;
}

EBlockUseResult FFlowerPotBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	const UBlockRegistry* Registry = Level.GetRegistry();
	const EBlockType Plant = InOutHeld.IsEmpty() ? EBlockType::Air : Registry->GetBlockTypeForItem(InOutHeld.ItemType);
	const EBlockType Potted = Plant != EBlockType::Air ? Registry->GetPottedBlock(Plant) : EBlockType::Air;
	if (Potted == EBlockType::Air)
	{
		return FBlockBehavior::UseItemOn(Level, Pos, State, InOutHeld, Context);
	}
	if (GetDefinition().PottedPlant == EBlockType::Air)
	{
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, Potted);
		InOutHeld.Shrink();
	}
	return EBlockUseResult::Success;
}

bool FFlowerPotBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// Prazna tegla klik potrosi (CONSUME)
	const EBlockType Plant = GetDefinition().PottedPlant;
	if (Plant != EBlockType::Air)
	{
		Level.GiveItemToPlayer(Context.Player, Level.GetRegistry()->GetItemTypeForBlock(Plant), Pos);
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::FlowerPot);
	}
	return true;
}

void FFlowerPotBlock::RandomTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const
{
	// FlowerPotBlock.randomTick: tegla s oko-cvijetom koja ne odgovara dobu dana postane suprotna (opposite) i svira
	// dugi zvuk nove vrste (Type.transform().longSwitchSound); vala prema susjedima nema
	const EBlockType Plant = GetDefinition().PottedPlant;
	if (Plant != EBlockType::OpenEyeblossom && Plant != EBlockType::ClosedEyeblossom)
	{
		return;
	}
	const bool bOpen = Plant == EBlockType::OpenEyeblossom;
	if (FEyeblossomBlock::IsOpenTime(Level.GetDayTime()) == bOpen)
	{
		return;
	}
	const EBlockType Opposite = Level.GetRegistry()->GetPottedBlock(bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);
	if (Opposite != EBlockType::Air)
	{
		Level.SetBlockType(Pos.X, Pos.Y, Pos.Z, Opposite);
		Level.PlayEventSoundAt(Pos, bOpen ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.open_long"));
	}
}

void FSpawnerBlock::OnPlace(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// SpawnerBlock je BaseEntityBlock: sadrzaj (i s njim kasnjenje) nastaje kad se blok postavi, pa tece od tada
	Level.GetBlockEntity(Pos);
}

TUniquePtr<FBlockEntity> FChestBlock::NewBlockEntity() const
{
	return MakeUnique<FChestBlockEntity>(Definition->ContainerSize);
}

TUniquePtr<FBlockEntity> FBarrelBlock::NewBlockEntity() const
{
	return MakeUnique<FBarrelBlockEntity>(Definition->ContainerSize);
}

TUniquePtr<FBlockEntity> FShelfBlock::NewBlockEntity() const
{
	return MakeUnique<FContainerBlockEntity>(Definition->ContainerSize);
}

// === POLICA, GRAMOFON I UKRASNA POSUDA ===

int32 FShelfBlock::GetHitSlot(const FIntVector& Pos, uint16 State, const FVector& HitLocation, const FVector& HitNormal) const
{
	// getRelativeHitCoordinatesForBlockFace: samo stranica u smjeru facing
	const FIntVector Facing = GetDefinition().GetFacing(State);
	const FIntVector Face(FMath::RoundToInt(HitNormal.X), FMath::RoundToInt(HitNormal.Y), FMath::RoundToInt(HitNormal.Z));
	if (Face != Facing || Facing == FIntVector::ZeroValue)
	{
		return INDEX_NONE;
	}
	// Tocka pogotka unutar bloka (0..1); Minecraftov x je nas X, z nas Y, y nas Z
	const FVector Local = HitLocation - (FVector(Pos) - FVector(0.5));
	// NORTH 1 - x, SOUTH x, WEST z, EAST 1 - z
	const double U = Facing.Y < 0 ? 1.0 - Local.X : Facing.Y > 0 ? Local.X : Facing.X < 0 ? Local.Y : 1.0 - Local.Y;
	// getSection: floor(u * 16 / (16 / stupaca)), jedan red (getRows 1, getColumns 3)
	return FMath::Clamp(FMath::FloorToInt((float)U * 16.f / (16.f / 3.f)), 0, 2);
}

EBlockUseResult FShelfBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	FContainerBlockEntity* Entity = CastBlockEntity<FContainerBlockEntity>(Level.GetBlockEntity(Pos));
	const int32 Slot = Entity && Context.HitLocation.IsSet() ? GetHitSlot(Pos, State, *Context.HitLocation, Context.HitNormal) : INDEX_NONE;
	if (Slot == INDEX_NONE || !Entity->Slots.IsValidIndex(Slot))
	{
		return EBlockUseResult::Pass;
	}
	const FInventorySlot Held = InOutHeld;
	const FInventorySlot OnShelf = Entity->Slots[Slot];
	Entity->Slots[Slot] = Held.IsEmpty() ? FInventorySlot() : Held;
	InOutHeld = OnShelf.IsEmpty() ? FInventorySlot() : OnShelf;
	Entity->SetChanged(Level, Pos);
	if (!OnShelf.IsEmpty())
	{
		Level.PlayEventSoundAt(Pos, Held.IsEmpty() ? FName(TEXT("block.shelf.take_item")) : FName(TEXT("block.shelf.single_swap")));
		return EBlockUseResult::Success;
	}
	if (!Held.IsEmpty())
	{
		Level.PlayEventSoundAt(Pos, TEXT("block.shelf.place_item"));
		return EBlockUseResult::Success;
	}
	return EBlockUseResult::Pass;
}

EBlockUseResult FJukeboxBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	FJukeboxBlockEntity* Jukebox = CastBlockEntity<FJukeboxBlockEntity>(Level.GetBlockEntity(Pos));
	if (!Jukebox)
	{
		return EBlockUseResult::Pass;
	}
	// S plocom unutra ide dalje na useWithoutItem, koji je izbaci
	if (GetDefinition().GetValue(State, BSP::HasRecord))
	{
		Jukebox->PopOutTheItem(Level, Pos);
		return EBlockUseResult::Success;
	}
	// JukeboxPlayable.tryInsertIntoJukebox: predmet s pjesmom, jedan komad ide unutra i svira
	const FItemDefinition* ItemDef = !InOutHeld.IsEmpty() ? Level.GetRegistry()->GetItemDefinition(InOutHeld.ItemType) : nullptr;
	if (!ItemDef || !ItemDef->JukeboxSong.IsValid())
	{
		return EBlockUseResult::TryWithEmptyHand;
	}
	Jukebox->Slots[0].ItemType = InOutHeld.ItemType;
	Jukebox->Slots[0].Quantity = 1;
	InOutHeld.Quantity--;
	if (InOutHeld.Quantity <= 0)
	{
		InOutHeld = FInventorySlot();
	}
	Jukebox->StartSong(Level, Pos);
	return EBlockUseResult::Success;
}

EBlockUseResult FDecoratedPotBlock::UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
	const FBlockUseContext& Context) const
{
	FDecoratedPotBlockEntity* Pot = CastBlockEntity<FDecoratedPotBlockEntity>(Level.GetBlockEntity(Pos));
	if (!Pot)
	{
		return EBlockUseResult::Pass;
	}
	FInventorySlot& Inside = Pot->Slots[0];
	const FItemDefinition* HeldDef = !InOutHeld.IsEmpty() ? Level.GetRegistry()->GetItemDefinition(InOutHeld.ItemType) : nullptr;
	const int32 MaxStack = HeldDef ? HeldDef->MaxStackSize : 64;
	if (!InOutHeld.IsEmpty() && (Inside.IsEmpty() || (Inside.ItemType == InOutHeld.ItemType && Inside.Quantity < MaxStack)))
	{
		Pot->Wobble(Level, Pos, FDecoratedPotBlockEntity::WobblePositive);
		const EItemType Item = InOutHeld.ItemType;
		InOutHeld.Quantity--;
		if (InOutHeld.Quantity <= 0)
		{
			InOutHeld = FInventorySlot();
		}
		Inside.Quantity = Inside.IsEmpty() ? 1 : Inside.Quantity + 1;
		Inside.ItemType = Item;
		Pot->SetChanged(Level, Pos);
		// Visina tona raste s punocom: 0.7 + 0.5 * komada / najvise
		const float Fill = (float)Inside.Quantity / (float)FMath::Max(MaxStack, 1);
		Level.PlayEventSoundAt(Pos, TEXT("block.decorated_pot.insert"), 1.f, 0.7f + 0.5f * Fill);
		// ServerLevel.sendParticles(DUST_PLUME, x + 0.5, y + 1.2, z + 0.5, 7, 0, 0, 0, 0): sedam oblaka na istom mjestu
		const FVector Top(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.2);
		for (int32 Index = 0; Index < 7; Index++)
		{
			Level.AddDustPlumeParticle(Top);
		}
		return EBlockUseResult::Success;
	}
	// TRY_WITH_EMPTY_HAND -> useWithoutItem: posuda ne prima, zvuk neuspjeha i ljuljanje u stranu
	Level.PlayEventSoundAt(Pos, TEXT("block.decorated_pot.insert_fail"));
	Pot->Wobble(Level, Pos, FDecoratedPotBlockEntity::WobbleNegative);
	return EBlockUseResult::Success;
}
