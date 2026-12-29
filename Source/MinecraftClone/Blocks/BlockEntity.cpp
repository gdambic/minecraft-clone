// Ticker i uklanjanje sadrzaja blokova (Docs/PLAN_Refactoring.md, korak 8): spremnik (Containers.dropContents),
// pec (AbstractFurnaceBlockEntity: serverTick, canBurn, burn, setItem; Docs/PLAN_Furnace.md) i gramofon
// (JukeboxBlockEntity, JukeboxSongPlayer). Stvaratelj je u SpawnerBlockEntity.cpp. Testovi su Tests/FurnaceTest.cpp,
// BlastFurnaceTest.cpp, LootTest.cpp i ShelfTest.cpp.

#include "BlockEntity.h"
#include "BlockRegistry.h"
#include "BlockStateProperties.h"
#include "ContainerBlock.h"
#include "CraftingRecipeRegistry.h"
#include "VoxelLevel.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** JukeboxSong.hasFinished: pjesma stane 20 tickova nakon svog trajanja */
	constexpr int32 GSongTailTicks = 20;

	/** ChestLidController.tickLid: poklopac se po ticku pomakne za 0.1 prema otvorenom ili zatvorenom */
	constexpr float GLidStep = 0.1f;

	/** Visina zvuka otvaranja i zatvaranja spremnika (playSound): nextFloat * 0.1 + 0.9 */
	float ContainerSoundPitch()
	{
		return FMath::FRand() * 0.1f + 0.9f;
	}

	const FBlockDefinition* DefinitionAt(const IVoxelLevelReader& Level, const FIntVector& Pos)
	{
		const EBlockType Type = Level.GetBlockTypeAt(Pos);
		return Level.GetRegistry() && Type != EBlockType::Air ? Level.GetRegistry()->GetBlockDefinition(Type) : nullptr;
	}

	/** Predmet s pjesmom za gramofon u polju, ili nullptr */
	const FItemDefinition* SongItem(const IVoxelLevelReader& Level, const FInventorySlot& Slot)
	{
		const FItemDefinition* ItemDef = Level.GetRegistry() && !Slot.IsEmpty() ? Level.GetRegistry()->GetItemDefinition(Slot.ItemType) : nullptr;
		return ItemDef && ItemDef->JukeboxSong.IsValid() ? ItemDef : nullptr;
	}
}

void FBlockEntity::SetChanged(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	Level.BlockEntityChanged(Pos);
}

// === SPREMNIK ===

void FContainerBlockEntity::PreRemoveSideEffects(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// Containers.dropContents: sve iz svih polja ispada na mjestu bloka
	for (const FInventorySlot& Slot : Slots)
	{
		for (int32 i = 0; !Slot.IsEmpty() && i < Slot.Quantity; i++)
		{
			const float X = FMath::FRandRange(-0.25f, 0.25f);
			const float Y = FMath::FRandRange(-0.25f, 0.25f);
			const float Z = FMath::FRandRange(-0.25f, 0.25f);
			Level.SpawnItemAt(FVector(Pos) + FVector(X, Y, Z), Slot.ItemType);
		}
	}
}

void FContainerBlockEntity::StartOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (OpenCount++ == 0)
	{
		OnOpen(Level, Pos);
	}
}

void FContainerBlockEntity::StopOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (OpenCount > 0 && --OpenCount == 0)
	{
		OnClose(Level, Pos);
	}
}

// === SKRINJA I BACVA ===

void FChestBlockEntity::PlaySound(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bOpen) const
{
	// Glasnoca 0.5; visina se izvlaci i kad lijeva polovica ne svira
	const float Pitch = ContainerSoundPitch();
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (!Def)
	{
		return;
	}
	const uint16 State = Level.GetBlockStateAt(Pos);
	const EChestType ChestType = Def->GetValue(State, BSP::ChestType);
	if (ChestType != EChestType::Left)
	{
		const FVector Offset = ChestType == EChestType::Right ? FVector(FChestBlock::GetConnectedDirection(*Def, State)) * 0.5 : FVector::ZeroVector;
		Level.PlayUseSound(Pos, Def->BlockType, bOpen, 0.5f, Pitch, Offset);
	}
}

void FChestBlockEntity::OnOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// openerCountChanged -> blockEvent(1, n) -> ChestLidController.shouldBeOpen
	bShouldBeOpen = true;
	PlaySound(Level, Pos, true);
}

void FChestBlockEntity::OnClose(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	bShouldBeOpen = false;
	PlaySound(Level, Pos, false);
}

bool FChestBlockEntity::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// ChestLidController.tickLid
	PrevOpenness = Openness;
	if (!bShouldBeOpen && Openness > 0.f)
	{
		Openness = FMath::Max(Openness - GLidStep, 0.f);
	}
	else if (bShouldBeOpen && Openness < 1.f)
	{
		Openness = FMath::Min(Openness + GLidStep, 1.f);
	}

	// Podignut poklopac crta zaseban mesh, a instanca bloka tada ima samo donji dio (stanje lid=open)
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (Def && Def->HasProperty(BSP::ChestLid))
	{
		const bool bRaised = Openness > 0.f || PrevOpenness > 0.f;
		const uint16 State = Level.GetBlockStateAt(Pos);
		const uint16 Wanted = Def->SetValue(State, BSP::ChestLid, bRaised ? EChestLid::Open : EChestLid::Closed);
		if (Wanted != State)
		{
			Level.SetBlockStateAt(Pos, Wanted);
		}
	}
	return true;
}

void FChestBlockEntity::SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	OpenCount = 0;
	bShouldBeOpen = false;
	Openness = 0.f;
	PrevOpenness = 0.f;
}

void FBarrelBlockEntity::SetOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bOpen) const
{
	const float Pitch = ContainerSoundPitch();
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (!Def)
	{
		return;
	}
	const uint16 State = Level.GetBlockStateAt(Pos);
	Level.SetBlockStateAt(Pos, Def->SetValue(State, BSP::Open, bOpen));
	// Zvuk na prednjoj stranici
	Level.PlayUseSound(Pos, Def->BlockType, bOpen, 0.5f, Pitch, FVector(Def->GetFacing(State)) * 0.5);
}

void FBarrelBlockEntity::OnOpen(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	SetOpen(Level, Pos, true);
}

void FBarrelBlockEntity::OnClose(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	SetOpen(Level, Pos, false);
}

// === PEC ===

ECookingRecipeType FFurnaceBlockEntity::GetRecipeType(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	return Def ? Def->FurnaceRecipeType : ECookingRecipeType::Smelting;
}

int32 FFurnaceBlockEntity::GetFuelBurnTime(const IVoxelLevelReader& Level, EItemType Item)
{
	const FItemDefinition* Def = Level.GetRegistry() && Item != EItemType::None ? Level.GetRegistry()->GetItemDefinition(Item) : nullptr;
	return Def ? FMath::Max(Def->BurnTime, 0) : 0;
}

void FFurnaceBlockEntity::ResetCooking(const IVoxelLevelReader& Level, const FIntVector& Pos)
{
	const UCraftingRecipeRegistry* Recipes = Level.GetRecipes();
	const FInventorySlot& Input = Slots[SlotInput];
	const FSmeltingRecipe* Recipe = Recipes && !Input.IsEmpty() ? Recipes->FindSmeltingRecipe(Input.ItemType, GetRecipeType(Level, Pos)) : nullptr;
	CookingTotalTime = Recipe ? Recipe->CookingTime : DefaultCookingTime;
	CookingTimer = 0;
}

bool FFurnaceBlockEntity::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	const UCraftingRecipeRegistry* Recipes = Level.GetRecipes();
	const UBlockRegistry* Registry = Level.GetRegistry();
	if (!Recipes || !Registry)
	{
		return true;
	}

	FInventorySlot& Input = Slots[SlotInput];
	FInventorySlot& Fuel = Slots[SlotFuel];
	FInventorySlot& Result = Slots[SlotResult];

	// Visoka pec i dimilica: samo recepti svoje vrste, gorivo upola krace (BlastFurnaceBlockEntity.getBurnDuration)
	const ECookingRecipeType RecipeType = GetRecipeType(Level, Pos);
	const int32 BurnDivisor = RecipeType == ECookingRecipeType::Smelting ? 1 : 2;

	const bool bWasLit = IsLit();
	if (bWasLit)
	{
		LitTimeRemaining--;
	}

	const bool bHasInput = !Input.IsEmpty();
	const bool bHasFuel = !Fuel.IsEmpty();

	if (IsLit() || (bHasFuel && bHasInput))
	{
		const FSmeltingRecipe* Recipe = bHasInput ? Recipes->FindSmeltingRecipe(Input.ItemType, RecipeType) : nullptr;

		// canBurn: ima sto taliti i rezultat ima kamo (prazno polje ili isti predmet koji jos stane)
		const auto CanBurn = [&]()
		{
			if (Input.IsEmpty() || !Recipe)
			{
				return false;
			}
			if (Result.IsEmpty())
			{
				return true;
			}
			if (Result.ItemType != Recipe->Result.ItemType)
			{
				return false;
			}
			const FItemDefinition* ResultDef = Registry->GetItemDefinition(Result.ItemType);
			return Result.Quantity < (ResultDef ? ResultDef->MaxStackSize : 64);
		};

		// Novi komad goriva pali se samo kad ima sto taliti
		if (!IsLit() && CanBurn())
		{
			LitTimeRemaining = GetFuelBurnTime(Level, Fuel.ItemType) / BurnDivisor;
			LitTotalTime = LitTimeRemaining;
			if (IsLit() && bHasFuel)
			{
				Fuel.Quantity--;
				if (Fuel.Quantity <= 0)
				{
					Fuel.Clear();
				}
			}
		}

		if (IsLit() && CanBurn())
		{
			CookingTimer++;
			if (CookingTimer == CookingTotalTime)
			{
				CookingTimer = 0;
				CookingTotalTime = Recipe->CookingTime;

				// burn: jedan predmet s ulaza postaje jedan rezultat
				if (Result.IsEmpty())
				{
					Result.ItemType = Recipe->Result.ItemType;
					Result.Quantity = Recipe->Result.Count;
				}
				else
				{
					Result.Quantity++;
				}
				Input.Quantity--;
				if (Input.Quantity <= 0)
				{
					Input.Clear();
				}
			}
		}
		else
		{
			CookingTimer = 0;
		}
	}
	else if (!IsLit() && CookingTimer > 0)
	{
		// Bez vatre se napredak vraca, dva ticka odjednom (BURN_COOL_SPEED)
		CookingTimer = FMath::Clamp(CookingTimer - 2, 0, CookingTotalTime);
	}

	// Vatra se upalila ili ugasila: stanje bloka nosi izgled i svjetlo
	if (bWasLit != IsLit())
	{
		const FBlockDefinition* Def = DefinitionAt(Level, Pos);
		if (Def && Def->HasProperty(BSP::Lit))
		{
			Level.SetBlockStateAt(Pos, Def->SetValue(Level.GetBlockStateAt(Pos), BSP::Lit, IsLit()));
		}
	}
	return true;
}

// === GRAMOFON ===

void FJukeboxBlockEntity::StartSong(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (Slots.Num() == 0 || !SongItem(Level, Slots[0]))
	{
		return;
	}
	// notifyItemChangedInJukebox(true): has_record
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (Def && Def->HasProperty(BSP::HasRecord))
	{
		Level.SetBlockStateAt(Pos, Def->SetValue(Level.GetBlockStateAt(Pos), BSP::HasRecord, true));
	}
	// JukeboxSongPlayer.play: od nule, dogadaj 1010 zaustavi prethodnu pjesmu i pusti novu
	bSongPlaying = true;
	SongTicks = 0;
	Level.PlayJukeboxSong(Pos, Slots[0].ItemType);
}

void FJukeboxBlockEntity::StopSong(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (!bSongPlaying)
	{
		return;
	}
	bSongPlaying = false;
	SongTicks = 0;
	Level.StopJukeboxSong(Pos);
}

FVector FJukeboxBlockEntity::GetPopOutPosition(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// Do 0.35 u stranu, 1.01 od dna bloka
	FRandomStream& Random = Level.GetParticleRandom();
	const float OffsetX = (Random.FRand() - 0.5f) * 0.7f;
	const float OffsetY = (Random.FRand() - 0.5f) * 0.7f;
	return FVector(Pos) + FVector(OffsetX, OffsetY, 0.51f);
}

void FJukeboxBlockEntity::PopOutTheItem(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (Slots.Num() == 0 || Slots[0].IsEmpty())
	{
		return;
	}
	const EItemType Item = Slots[0].ItemType;
	Slots[0] = FInventorySlot();
	SetChanged(Level, Pos);
	StopSong(Level, Pos);
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (Def && Def->HasProperty(BSP::HasRecord))
	{
		Level.SetBlockStateAt(Pos, Def->SetValue(Level.GetBlockStateAt(Pos), BSP::HasRecord, false));
	}
	Level.SpawnItemAt(GetPopOutPosition(Level, Pos), Item);
}

bool FJukeboxBlockEntity::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (!bSongPlaying || Slots.Num() == 0)
	{
		return true;
	}
	const FItemDefinition* ItemDef = SongItem(Level, Slots[0]);
	if (!ItemDef || SongTicks >= ItemDef->JukeboxSong.LengthInTicks() + GSongTailTicks)
	{
		// JukeboxSong.hasFinished: pjesma stane, ploca ostaje unutra
		StopSong(Level, Pos);
		return true;
	}
	// shouldEmitJukeboxPlayingEvent: svakih 20 tickova nota iznad gramofona (spawnMusicParticles), boja nextInt(4) / 24
	if (SongTicks % 20 == 0)
	{
		const float NotePitch = (float)Level.GetParticleRandom().RandHelper(4) / 24.f;
		Level.AddParticle(NoteParticleKind, FVector(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.2), FVector(NotePitch, 0., 0.));
	}
	SongTicks++;
	return true;
}

void FJukeboxBlockEntity::PreRemoveSideEffects(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// JukeboxBlockEntity.preRemoveSideEffects -> popOutTheItem: ploca iskoci iznad bloka
	if (Slots.Num() > 0 && !Slots[0].IsEmpty())
	{
		Level.SpawnItemAt(GetPopOutPosition(Level, Pos), Slots[0].ItemType);
	}
}

void FJukeboxBlockEntity::SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	Level.StopJukeboxSong(Pos);
}

// === UKRASNA POSUDA ===

void FDecoratedPotBlockEntity::Wobble(IVoxelLevelAccessor& Level, const FIntVector& Pos, int32 Style)
{
	WobbleStartTick = Level.GetGameTime();
	WobbleStyle = Style;
	Level.BlockEntityChanged(Pos);
}

// === ZVONO ===

void FBellBlockEntity::SetShakingState(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bInShaking)
{
	const FBlockDefinition* Def = DefinitionAt(Level, Pos);
	if (Def && Def->HasProperty(BSP::Shaking))
	{
		const uint16 State = Level.GetBlockStateAt(Pos);
		const uint16 Wanted = Def->SetValue(State, BSP::Shaking, bInShaking);
		if (Wanted != State)
		{
			Level.SetBlockStateAt(Pos, Wanted);
		}
	}
}

void FBellBlockEntity::OnHit(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FIntVector& Direction)
{
	// blockEvent(1, smjer) -> triggerEvent: ljuljanje iznova od nule
	ClickDirection = Direction;
	Ticks = 0;
	bShaking = true;
	SetShakingState(Level, Pos, true);
	Level.BlockEntityChanged(Pos);
}

bool FBellBlockEntity::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	if (!bShaking)
	{
		return true;
	}
	Ticks++;
	if (Ticks >= Duration)
	{
		bShaking = false;
		Ticks = 0;
		SetShakingState(Level, Pos, false);
	}
	return true;
}

void FBellBlockEntity::SetRemoved(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	bShaking = false;
	Ticks = 0;
}
