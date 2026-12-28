// Polica, gramofon i ukrasna posuda (Docs/PLAN_AllBlocks.md, korak 7, dio 7e): ShelfBlock, ShelfBlockEntity
// i ShelfRenderer; JukeboxBlock, JukeboxBlockEntity i JukeboxSongPlayer; DecoratedPotBlock,
// DecoratedPotBlockEntity i DecoratedPotRenderer. Pravila su procitana iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "ShelfItemsActor.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "TimerManager.h"

using namespace VoxelGrid;

namespace
{
	/** DecoratedPotBlockEntity.WobbleStyle: POSITIVE 7 tickova, NEGATIVE 10 tickova */
	constexpr int32 GWobbleDurations[2] = { 7, 10 };
	constexpr int32 GWobblePositive = 0;
	constexpr int32 GWobbleNegative = 1;

	/** Gui.setOverlayMessage: natpis traje 60 tickova */
	constexpr int32 GNowPlayingTicks = 60;

	/** JukeboxSong.hasFinished: pjesma stane 20 tickova nakon svog trajanja */
	constexpr int32 GSongTailTicks = 20;

	/** SimpleSoundInstance.forJukeboxSong: glasnoca 4, LINEAR pad do max(glasnoca, 1) * 16 blokova */
	constexpr float GJukeboxRangeBlocks = 64.f;

	/**
	 * Vektor u nasim osima zakrenut Minecraftovim zakretom oko osi (0 = x, 1 = y gore, 2 = z jug) za kut u
	 * radijanima (Axis.rotation, desna ruka). Minecraftov y je nas Z, a z nas Y.
	 */
	FVector RotateMc(int32 McAxis, float Angle, const FVector& Ours)
	{
		const double C = FMath::Cos(Angle);
		const double S = FMath::Sin(Angle);
		double X = Ours.X, Y = Ours.Z, Z = Ours.Y;
		double RX = X, RY = Y, RZ = Z;
		if (McAxis == 0)
		{
			RY = Y * C - Z * S;
			RZ = Y * S + Z * C;
		}
		else if (McAxis == 1)
		{
			RX = X * C + Z * S;
			RZ = -X * S + Z * C;
		}
		else
		{
			RX = X * C - Y * S;
			RY = X * S + Y * C;
		}
		return FVector(RX, RZ, RY);
	}

	/** Minecraftov zakret oko osi kao nas kvaternion (redovi matrice su slike baznih vektora) */
	FQuat McQuat(int32 McAxis, float Angle)
	{
		return FQuat(FMatrix(RotateMc(McAxis, Angle, FVector(1., 0., 0.)), RotateMc(McAxis, Angle, FVector(0., 1., 0.)),
			RotateMc(McAxis, Angle, FVector(0., 0., 1.)), FVector::ZeroVector));
	}

	/** Direction.toYRot u stupnjevima po smjeru u nasim osima (jug 0, zapad 90, sjever 180, istok 270) */
	float ToYRot(const FIntVector& Facing)
	{
		return Facing.Y > 0 ? 0.f : Facing.X < 0 ? 90.f : Facing.Y < 0 ? 180.f : 270.f;
	}

	FInventorySlot MakeSlot(EItemType Item, int32 Quantity)
	{
		FInventorySlot Slot;
		Slot.ItemType = Item;
		Slot.Quantity = Quantity;
		return Slot;
	}

	/** ARGB.red/green/blue kao boja cestice: Minecraft mnozi u prikaznom prostoru, nas materijal u linearnom */
	FLinearColor DisplayToLinear(float R, float G, float B)
	{
		return FLinearColor(FMath::Pow(FMath::Max(R, 0.f), 2.2f), FMath::Pow(FMath::Max(G, 0.f), 2.2f), FMath::Pow(FMath::Max(B, 0.f), 2.2f));
	}
}

int32 AVoxelWorld::GetShelfHitSlot(const FIntVector& Pos, const FVector& HitLocation, const FVector& HitNormal)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Shelf ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return INDEX_NONE;
	}
	// getRelativeHitCoordinatesForBlockFace: samo stranica u smjeru facing
	const FIntVector Facing = Def->GetFacing(GetBlockStateAt(Pos));
	const FIntVector Face(FMath::RoundToInt(HitNormal.X), FMath::RoundToInt(HitNormal.Y), FMath::RoundToInt(HitNormal.Z));
	if (Face != Facing || Facing == FIntVector::ZeroValue)
	{
		return INDEX_NONE;
	}
	// Tocka pogotka unutar bloka (0..1); Minecraftov x je nas X, z nas Y, y nas Z
	const FVector Corner = GridToWorld(Pos.X, Pos.Y, Pos.Z) - FVector(BlockSize * 0.5f);
	const FVector Local = (HitLocation - Corner) / BlockSize;
	// NORTH 1 - x, SOUTH x, WEST z, EAST 1 - z
	const double U = Facing.Y < 0 ? 1.0 - Local.X : Facing.Y > 0 ? Local.X : Facing.X < 0 ? Local.Y : 1.0 - Local.Y;
	// getSection: floor(u * 16 / (16 / stupaca)), jedan red (getRows 1, getColumns 3)
	return FMath::Clamp(FMath::FloorToInt((float)U * 16.f / (16.f / 3.f)), 0, 2);
}

bool AVoxelWorld::UseBlockWithStack(FIntVector Pos, const FVector& HitLocation, const FVector& HitNormal, FInventorySlot& InOutHeld)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || (Def->Behavior != EBlockBehavior::Shelf && Def->Behavior != EBlockBehavior::Jukebox && Def->Behavior != EBlockBehavior::DecoratedPot))
	{
		return false;
	}
	FBlockEntity* Entity = GetBlockEntity(Pos);
	if (!Entity || Entity->Slots.Num() == 0)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);

	if (Def->Behavior == EBlockBehavior::Shelf)
	{
		// ShelfBlock.useItemOn: polje pod nisanom; bez struje (powered=false) swapSingleItem zamijeni cijelu hrpu
		const int32 Slot = GetShelfHitSlot(Pos, HitLocation, HitNormal);
		if (Slot == INDEX_NONE || !Entity->Slots.IsValidIndex(Slot))
		{
			return false;
		}
		const FInventorySlot Held = InOutHeld;
		const FInventorySlot OnShelf = Entity->Slots[Slot];
		Entity->Slots[Slot] = Held.IsEmpty() ? FInventorySlot() : Held;
		InOutHeld = OnShelf.IsEmpty() ? FInventorySlot() : OnShelf;
		Entity->Revision++;
		if (!OnShelf.IsEmpty())
		{
			PlayEventSoundAt(Pos, Held.IsEmpty() ? FName(TEXT("block.shelf.take_item")) : FName(TEXT("block.shelf.single_swap")));
			return true;
		}
		if (!Held.IsEmpty())
		{
			PlayEventSoundAt(Pos, TEXT("block.shelf.place_item"));
			return true;
		}
		return false;
	}

	if (Def->Behavior == EBlockBehavior::Jukebox)
	{
		// JukeboxBlock.useItemOn: s plocom unutra ide dalje na useWithoutItem, koji je izbaci
		if (Def->GetStatePropertyValue(State, TEXT("has_record")) == TEXT("true"))
		{
			PopOutJukeboxItem(Pos, *Entity);
			return true;
		}
		// JukeboxPlayable.tryInsertIntoJukebox: predmet s pjesmom, jedan komad ide unutra i svira
		const FItemDefinition* ItemDef = !InOutHeld.IsEmpty() ? Registry->GetItemDefinition(InOutHeld.ItemType) : nullptr;
		if (!ItemDef || !ItemDef->JukeboxSong.IsValid())
		{
			return false;
		}
		Entity->Slots[0] = MakeSlot(InOutHeld.ItemType, 1);
		InOutHeld.Quantity--;
		if (InOutHeld.Quantity <= 0)
		{
			InOutHeld = FInventorySlot();
		}
		StartJukeboxSong(Pos, *Entity);
		return true;
	}

	// DecoratedPotBlock.useItemOn: hrpa iz ruke ulazi komad po komad dok je ista i nije puna
	FInventorySlot& Inside = Entity->Slots[0];
	const FItemDefinition* HeldDef = !InOutHeld.IsEmpty() ? Registry->GetItemDefinition(InOutHeld.ItemType) : nullptr;
	const int32 MaxStack = HeldDef ? HeldDef->MaxStackSize : 64;
	if (!InOutHeld.IsEmpty() && (Inside.IsEmpty() || (Inside.ItemType == InOutHeld.ItemType && Inside.Quantity < MaxStack)))
	{
		WobbleDecoratedPot(Pos, *Entity, GWobblePositive);
		const EItemType Item = InOutHeld.ItemType;
		InOutHeld.Quantity--;
		if (InOutHeld.Quantity <= 0)
		{
			InOutHeld = FInventorySlot();
		}
		Inside = MakeSlot(Item, Inside.IsEmpty() ? 1 : Inside.Quantity + 1);
		Entity->Revision++;
		// Visina tona raste s punocom: 0.7 + 0.5 * komada / najvise
		const float Fill = (float)Inside.Quantity / (float)FMath::Max(MaxStack, 1);
		float Volume = 1.f, Pitch = 1.f;
		EventSoundsPlayed++;
		LastEventSound = TEXT("block.decorated_pot.insert");
		LastPotInsertPitch = 0.7f + 0.5f * Fill;
		if (USoundBase* Sound = Registry->GetEventSound(TEXT("block.decorated_pot.insert"), Volume, Pitch))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch * LastPotInsertPitch);
		}
		// ServerLevel.sendParticles(DUST_PLUME, x + 0.5, y + 1.2, z + 0.5, 7, 0, 0, 0, 0): sedam oblaka na istom mjestu
		const FVector Top(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.2);
		for (int32 Index = 0; Index < 7; Index++)
		{
			SpawnDustPlumeParticle(Top);
		}
		return true;
	}
	// TRY_WITH_EMPTY_HAND -> useWithoutItem: posuda ne prima, zvuk neuspjeha i ljuljanje u stranu
	PlayEventSoundAt(Pos, TEXT("block.decorated_pot.insert_fail"));
	WobbleDecoratedPot(Pos, *Entity, GWobbleNegative);
	return true;
}

EBlockSoundGroup AVoxelWorld::GetStateSoundGroup(const FIntVector& Pos, EBlockType Type) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Def->CrackedSoundGroup != EBlockSoundGroup::None
		&& Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("cracked")) == TEXT("true"))
	{
		return Def->CrackedSoundGroup;
	}
	return EBlockSoundGroup::None;
}

void AVoxelWorld::ShatterDecoratedPot(const FIntVector& Pos, EItemType Tool)
{
	// DecoratedPotBlock.playerWillDestroy: alat iz oznake breaks_decorated_pots razbije posudu (cracked=true) prije
	// loma, pa tablica plijena daje krhotine, a zvuk loma je SoundType.DECORATED_POT_CRACKED
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::DecoratedPot ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Tool != EItemType::None && Def->ShatterTools.Contains(Tool))
	{
		const uint16 State = GetBlockStateAt(Pos);
		SetBlockData(Pos, Type, /*bMarkModified=*/true, Def->WithStatePropertyValue(State, TEXT("cracked"), TEXT("true")));
	}
}

bool AVoxelWorld::GetNowPlayingOverlay(FString& OutText, float& OutTicksLeft) const
{
	if (NowPlayingTicks <= 0 || NowPlayingText.IsEmpty())
	{
		return false;
	}
	OutText = NowPlayingText;
	OutTicksLeft = (float)NowPlayingTicks - LastTickPartial;
	return true;
}

// === GRAMOFON ===

void AVoxelWorld::StartJukeboxSong(const FIntVector& Pos, FBlockEntity& Entity)
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* ItemDef = Registry && !Entity.Slots[0].IsEmpty() ? Registry->GetItemDefinition(Entity.Slots[0].ItemType) : nullptr;
	if (!ItemDef || !ItemDef->JukeboxSong.IsValid())
	{
		return;
	}
	// notifyItemChangedInJukebox(true): has_record
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (const FBlockDefinition* Def = Registry->GetBlockDefinition(Type))
	{
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("has_record"), TEXT("true")));
	}
	// JukeboxSongPlayer.play: od nule; LevelEventHandler.playJukeboxSong (dogadaj 1010) zaustavi prethodnu i pusti novu
	Entity.bSongPlaying = true;
	Entity.SongTicks = 0;
	JukeboxSongsStarted++;
	if (TObjectPtr<UAudioComponent>* Old = JukeboxAudio.Find(Pos))
	{
		if (*Old)
		{
			(*Old)->Stop();
		}
		JukeboxAudio.Remove(Pos);
	}
	if (!JukeboxAttenuation)
	{
		JukeboxAttenuation = NewObject<USoundAttenuation>(this, TEXT("JukeboxAttenuation"));
		FSoundAttenuationSettings& Settings = JukeboxAttenuation->Attenuation;
		Settings.bAttenuate = true;
		Settings.bSpatialize = true;
		Settings.AttenuationShape = EAttenuationShape::Sphere;
		Settings.AttenuationShapeExtents = FVector(0.f);
		Settings.DistanceAlgorithm = EAttenuationDistanceModel::Linear;
		Settings.FalloffDistance = GJukeboxRangeBlocks * BlockSize;
	}
	float Volume = 1.f, Pitch = 1.f;
	if (USoundBase* Sound = Registry->GetEventSound(ItemDef->JukeboxSong.SoundEvent, Volume, Pitch))
	{
		// Glasnoca 4 sluzi dometu; sama glasnoca je ogranicena na 1
		if (UAudioComponent* Audio = UGameplayStatics::SpawnSoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z),
			FRotator::ZeroRotator, FMath::Min(Volume, 1.f), Pitch, 0.f, JukeboxAttenuation))
		{
			Audio->bAutoDestroy = true;
			JukeboxAudio.Add(Pos, Audio);
		}
	}
	// Gui.setNowPlaying: "Now Playing: <opis>" iznad hotbara, boja se vrti
	NowPlayingText = ItemDef->JukeboxSong.NowPlaying.Replace(TEXT("%s"), *ItemDef->JukeboxSong.Description);
	NowPlayingTicks = GNowPlayingTicks;
	UE_LOG(LogMinecraftClone, Log, TEXT("[SHELF] gramofon (%d, %d, %d): %s, %d tickova"), Pos.X, Pos.Y, Pos.Z,
		*NowPlayingText, ItemDef->JukeboxSong.LengthInTicks());
}

void AVoxelWorld::StopJukeboxSong(const FIntVector& Pos, FBlockEntity& Entity)
{
	if (!Entity.bSongPlaying)
	{
		return;
	}
	Entity.bSongPlaying = false;
	Entity.SongTicks = 0;
	// LevelEventHandler.stopJukeboxSong (dogadaj 1011)
	TObjectPtr<UAudioComponent> Audio;
	if (JukeboxAudio.RemoveAndCopyValue(Pos, Audio) && Audio)
	{
		Audio->Stop();
	}
}

void AVoxelWorld::PopOutJukeboxItem(const FIntVector& Pos, FBlockEntity& Entity)
{
	if (Entity.Slots.Num() == 0 || Entity.Slots[0].IsEmpty())
	{
		return;
	}
	const EItemType Item = Entity.Slots[0].ItemType;
	Entity.Slots[0] = FInventorySlot();
	Entity.Revision++;
	StopJukeboxSong(Pos, Entity);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Jukebox ? Registry->GetBlockDefinition(Type) : nullptr)
	{
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("has_record"), TEXT("false")));
	}
	// Vec3.atLowerCornerWithOffset(pos, 0.5, 1.01, 0.5).offsetRandomXZ(random, 0.7): do 0.35 u stranu
	const FVector Offset((ParticleRandom.FRand() - 0.5f) * 0.7f, (ParticleRandom.FRand() - 0.5f) * 0.7f, 0.51f);
	AItemDrop::SpawnItemDrop(this, Item, GridToWorld(Pos.X, Pos.Y, Pos.Z) + Offset * BlockSize);
}

void AVoxelWorld::StepJukebox(const FIntVector& Pos, FBlockEntity& Entity)
{
	if (!Entity.bSongPlaying || Entity.Slots.Num() == 0)
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* ItemDef = Registry && !Entity.Slots[0].IsEmpty() ? Registry->GetItemDefinition(Entity.Slots[0].ItemType) : nullptr;
	if (!ItemDef || Entity.SongTicks >= ItemDef->JukeboxSong.LengthInTicks() + GSongTailTicks)
	{
		// JukeboxSong.hasFinished: pjesma stane, ploca ostaje unutra
		StopJukeboxSong(Pos, Entity);
		return;
	}
	// shouldEmitJukeboxPlayingEvent: svakih 20 tickova nota iznad gramofona (spawnMusicParticles), boja nextInt(4) / 24
	if (Entity.SongTicks % 20 == 0)
	{
		SpawnNoteParticle(FVector(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.2), (float)ParticleRandom.RandHelper(4) / 24.f);
	}
	Entity.SongTicks++;
}

void AVoxelWorld::SyncJukeboxAudio()
{
	for (auto It = JukeboxAudio.CreateIterator(); It; ++It)
	{
		const FBlockEntity* Entity = BlockEntities.Find(It.Key());
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(It.Key()));
		const bool bKeep = Entity && Entity->bSongPlaying && Entity->Type == GetBlockTypeAt(It.Key())
			&& Chunk && Chunk->State == EChunkState::Applied && It.Value() && It.Value()->IsPlaying();
		if (!bKeep)
		{
			// BlockEntity.setRemoved (chunk otisao, blok razbijen) ili pjesma odsvirana
			if (It.Value())
			{
				It.Value()->Stop();
			}
			It.RemoveCurrent();
		}
	}
}

void AVoxelWorld::SpawnNoteParticle(const FVector& Position, float NotePitch)
{
	SpawnBlockParticle(NoteParticleKind, Position);
	if (BlockParticles[NoteParticleKind].Num() > 0)
	{
		// NoteParticle: boja po visini tona, max(0, sin((pitch + k / 3) * 2pi) * 0.65 + 0.35)
		FBlockParticle& Particle = BlockParticles[NoteParticleKind].Last();
		const auto Channel = [NotePitch](float Third)
		{
			return FMath::Max(0.f, FMath::Sin((NotePitch + Third) * UE_TWO_PI) * 0.65f + 0.35f);
		};
		Particle.Color = DisplayToLinear(Channel(0.f), Channel(1.f / 3.f), Channel(2.f / 3.f));
	}
}

void AVoxelWorld::SpawnDustPlumeParticle(const FVector& Position)
{
	// DustPlumeParticle -> BaseAshSmokeParticle(0.7, 0.6, 0.7, 0, 0.15, 0, skala 1, boja 0.5, trajanje 7, gravitacija 0.5,
	// bez fizike): slicice dima, boja 0xBAB1C2 umanjena za nextFloat * 0.2, po ticku gravitacija * 0.88 i trenje * 0.92
	FBlockParticle Particle;
	const FVector Random = RandomParticleVelocity(FVector::ZeroVector);
	Particle.Velocity = FVector(Random.X * 0.7, Random.Y * 0.7, Random.Z * 0.6 + 0.15);
	Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * 0.5f + 0.5f) * 2.f * 0.75f;
	const float Darken = ParticleRandom.FRand() * 0.2f;
	Particle.Color = DisplayToLinear(186.f / 255.f - Darken, 177.f / 255.f - Darken, 194.f / 255.f - Darken);
	Particle.Lifetime = FMath::Max((int32)(7.0 / (ParticleRandom.FRand() * 0.8 + 0.2)), 1);
	Particle.Gravity = 0.5f;
	Particle.Friction = 0.96f;
	Particle.GravityDecay = 0.88f;
	Particle.FrictionDecay = 0.92f;
	Particle.bCollides = false;
	Particle.Position = Position;
	Particle.PreviousPosition = Position;
	BlockParticles[SmokeParticleKind].Add(Particle);
}

// === UKRASNA POSUDA ===

void AVoxelWorld::WobbleDecoratedPot(const FIntVector& Pos, FBlockEntity& Entity, int32 Style)
{
	// Level.blockEvent -> triggerEvent: pocetak u tick svijeta i vrsta ljuljanja
	Entity.WobbleStartTick = BlockTickCount;
	Entity.WobbleStyle = Style;
	WobblingPots.Add(Pos);
}

void AVoxelWorld::UpdatePotWobbles(float Partial)
{
	if (WobblingPots.Num() == 0)
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (auto It = WobblingPots.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = *It;
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::DecoratedPot ? Registry->GetBlockDefinition(Type) : nullptr;
		FBlockEntity* Entity = Def ? BlockEntities.Find(Pos) : nullptr;
		if (!Entity || Entity->Type != Type || Entity->WobbleStyle < 0)
		{
			It.RemoveCurrent();
			continue;
		}
		const FTransform Base = GetBlockInstanceTransform(Pos, Type, GetBlockStateAt(Pos));
		// DecoratedPotRenderer.extractRenderState: (gameTime - pocetak + partial) / trajanje
		const float Progress = ((float)(BlockTickCount - Entity->WobbleStartTick) + Partial) / (float)GWobbleDurations[Entity->WobbleStyle];
		if (Progress < 0.f || Progress > 1.f)
		{
			Entity->WobbleStyle = -1;
			SetBlockVisualTransform(Pos, Base);
			It.RemoveCurrent();
			continue;
		}
		// DecoratedPotRenderer.submit: zakret oko donje sredine posude (0.5, 0, 0.5) u prostoru modela
		FQuat Wobble = FQuat::Identity;
		if (Entity->WobbleStyle == GWobblePositive)
		{
			const float F = Progress * UE_TWO_PI;
			const float XRot = -1.5f * (FMath::Cos(F) + 0.5f) * FMath::Sin(F / 2.f);
			const float ZRot = FMath::Sin(F);
			Wobble = McQuat(0, XRot * 0.015625f) * McQuat(2, ZRot * 0.015625f);
		}
		else
		{
			const float YRot = FMath::Sin(-Progress * 3.f * UE_PI) * 0.125f;
			Wobble = McQuat(1, YRot * (1.f - Progress));
		}
		const FVector Pivot(0., 0., -BlockSize * 0.5f);
		FTransform Result = Base;
		Result.SetRotation(Base.GetRotation() * Wobble);
		Result.SetLocation(Base.GetLocation() + Base.GetRotation().RotateVector(Pivot - Wobble.RotateVector(Pivot)));
		SetBlockVisualTransform(Pos, Result);
	}
}

void AVoxelWorld::SetBlockVisualTransform(const FIntVector& Pos, const FTransform& Transform)
{
	if (ABlock* Actor = Blocks.FindRef(Pos))
	{
		Actor->SetActorTransform(Transform);
		return;
	}
	FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
	if (!Chunk)
	{
		return;
	}
	const auto UpdateIn = [&Pos, &Transform](TMap<FBlockVisualKey, FChunkInstanceSet>& Sets)
	{
		for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Sets)
		{
			const int32* Index = Pair.Value.GridToInstance.Find(Pos);
			if (Index && Pair.Value.Component)
			{
				Pair.Value.Component->UpdateInstanceTransform(*Index, Transform, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true);
				return true;
			}
		}
		return false;
	};
	if (!UpdateIn(Chunk->InstanceSets) && IsValidZ(Pos.Z) && Chunk->DeepSets.IsValidIndex(SectionIndex(Pos.Z)))
	{
		UpdateIn(Chunk->DeepSets[SectionIndex(Pos.Z)]);
	}
}

// === POLICA ===

void AVoxelWorld::SyncShelfItems()
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	const auto ShouldShow = [this](const FIntVector& Pos, const FBlockEntity* Entity)
	{
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
		const EBlockType Type = GetBlockTypeAt(Pos);
		if (!Chunk || !Chunk->bVisualsBuilt || !Entity || Entity->Type != Type || BehaviorByType[(uint16)Type] != EBlockBehavior::Shelf)
		{
			return false;
		}
		return Entity->Slots.ContainsByPredicate([](const FInventorySlot& Slot) { return !Slot.IsEmpty(); });
	};
	const auto Rebuild = [this, Registry](AShelfItemsActor* Actor, const FIntVector& Pos, const FBlockEntity& Entity)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const uint16 State = GetBlockStateAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		// ShelfRenderer.submit: zakret oko y za -facing.toYRot; submitItem: pomak ((polje - 1) * 0.3125, 0, -0.25)
		// od sredine bloka, mjerilo 0.25, predmet centriran po visini; ON_SHELF zakret modela predmeta (block.json
		// 180 oko y, ravna slika bez zakreta)
		const float FrameAngle = FMath::DegreesToRadians(-ToYRot(Def ? Def->GetFacing(State) : FIntVector(0, -1, 0)));
		for (int32 Slot = 0; Slot < AShelfItemsActor::NumSlots; Slot++)
		{
			const FInventorySlot Item = Entity.Slots.IsValidIndex(Slot) ? Entity.Slots[Slot] : FInventorySlot();
			const FItemDefinition* ItemDef = !Item.IsEmpty() ? Registry->GetItemDefinition(Item.ItemType) : nullptr;
			const bool bFlat = ItemDef && ItemDef->Display.Type == TEXT("sprite");
			const FVector Offset = RotateMc(1, FrameAngle, FVector((Slot - 1) * 0.3125, -0.25, 0.)) * BlockSize;
			const FQuat Rotation = McQuat(1, FrameAngle + (bFlat ? 0.f : UE_PI));
			Actor->SetSlotItem(Slot, Item.IsEmpty() ? EItemType::None : Item.ItemType, Offset, Rotation.Rotator());
		}
		Actor->BuiltRevision = Entity.Revision;
		Actor->BuiltState = State;
	};

	for (auto It = ShelfItemActors.CreateIterator(); It; ++It)
	{
		const FBlockEntity* Entity = BlockEntities.Find(It.Key());
		AShelfItemsActor* Actor = It.Value();
		if (!IsValid(Actor) || !ShouldShow(It.Key(), Entity))
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
			It.RemoveCurrent();
			continue;
		}
		if (Actor->BuiltRevision != Entity->Revision || Actor->BuiltState != GetBlockStateAt(It.Key()))
		{
			Rebuild(Actor, It.Key(), *Entity);
		}
	}
	for (const TPair<FIntVector, FBlockEntity>& Pair : BlockEntities)
	{
		if (ShelfItemActors.Contains(Pair.Key) || !ShouldShow(Pair.Key, &Pair.Value))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AShelfItemsActor* Actor = GetWorld()->SpawnActor<AShelfItemsActor>(AShelfItemsActor::StaticClass(),
			FTransform(GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z)), Params);
		if (Actor)
		{
			Rebuild(Actor, Pair.Key, Pair.Value);
			ShelfItemActors.Add(Pair.Key, Actor);
		}
	}
}

/**
 * voxel.shelftest - provjeri policu, gramofon i ukrasnu posudu ([SHELF] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelShelfTestCmd(
	TEXT("voxel.shelftest"),
	TEXT("Provjeri dio 7e: policu (polja, zamjena, prikaz), gramofon (ploce, pjesma, note) i ukrasnu posudu (punjenje, ljuljanje, krhotine)."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunShelfTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunShelfTest()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const FBlockDefinition* Shelf = Registry ? Registry->GetBlockDefinition(EBlockType::OakShelf) : nullptr;
	const FBlockDefinition* Jukebox = Registry ? Registry->GetBlockDefinition(EBlockType::Jukebox) : nullptr;
	const FBlockDefinition* Pot = Registry ? Registry->GetBlockDefinition(EBlockType::DecoratedPot) : nullptr;
	if (!Player || !Registry || !Recipes || !Shelf || !Jukebox || !Pot)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SHELF] test: nema igraca, registryja, recepata ili definicija"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SHELF] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto ItemName = [](EItemType Item) { return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item); };
	const auto SlotText = [&ItemName](const FInventorySlot& Slot)
	{
		return Slot.IsEmpty() ? FString(TEXT("prazno")) : FString::Printf(TEXT("%s x%d"), *ItemName(Slot.ItemType), Slot.Quantity);
	};
	const auto DropsText = [&ItemName](const TArray<AItemDrop*>& Drops)
	{
		TMap<EItemType, int32> Counts;
		for (const AItemDrop* Drop : Drops)
		{
			Counts.FindOrAdd(Drop->ItemType)++;
		}
		Counts.KeySort([](EItemType A, EItemType B) { return (uint16)A < (uint16)B; });
		TArray<FString> Out;
		for (const TPair<EItemType, int32>& Pair : Counts)
		{
			Out.Add(FString::Printf(TEXT("%s x%d"), *ItemName(Pair.Key), Pair.Value));
		}
		return Out.Num() ? FString::Join(Out, TEXT(", ")) : FString(TEXT("nista"));
	};
	TSet<AItemDrop*> Seen;
	const auto MarkDrops = [this, &Seen]()
	{
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
	};
	const auto NewDrops = [this, &Seen]()
	{
		TArray<AItemDrop*> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.Add(*It);
			}
		}
		return Result;
	};
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString();
	};
	MarkDrops();

	// 1. Podaci iz jara: polica (cetiri smjera, struja, lanac; tri polja, sjekira 3 s), gramofon (has_record, jedno polje),
	//    posuda (smjer i razbijenost; jedno polje, odmah puca, alati koji je razbiju), ploce i recepti
	{
		Check(Shelf->Behavior == EBlockBehavior::Shelf && Shelf->GetNumStates() == 32 && Shelf->ContainerSize == 3
			&& FMath::IsNearlyEqual(Shelf->TimeToDestroy, 3.f) && Shelf->ToolClass == EToolClass::Axe && Shelf->SoundGroup == EBlockSoundGroup::Shelf,
			FString::Printf(TEXT("polica: stanja %d (32), polja %d (3), kopanje %.2f s (3.00), sjekira, zvuk Shelf"),
				Shelf->GetNumStates(), Shelf->ContainerSize, Shelf->TimeToDestroy));
		Check(Jukebox->Behavior == EBlockBehavior::Jukebox && Jukebox->GetNumStates() == 2 && Jukebox->ContainerSize == 1 && Jukebox->bFullCube
			&& FMath::IsNearlyEqual(Jukebox->TimeToDestroy, 3.f),
			FString::Printf(TEXT("gramofon: stanja %d (2), polja %d (1), puna kocka, kopanje %.2f s (3.00)"),
				Jukebox->GetNumStates(), Jukebox->ContainerSize, Jukebox->TimeToDestroy));
		const FBox PotOutline = GetBlockOutlineBox(EBlockType::DecoratedPot, 0);
		const float PotPixels = PotOutline.GetSize().X / BlockSize * 16.f;
		Check(Pot->Behavior == EBlockBehavior::DecoratedPot && Pot->GetNumStates() == 8 && Pot->ContainerSize == 1 && Pot->TimeToDestroy == 0.f
			&& Pot->ShatterTools.Contains(EItemType::WoodenPickaxe) && Pot->ShatterTools.Contains(EItemType::Mace) && Pot->ShatterTools.Contains(EItemType::DiamondSword)
			&& !Pot->ShatterTools.Contains(EItemType::Shears) && Pot->SoundGroup == EBlockSoundGroup::DecoratedPot
			&& Pot->CrackedSoundGroup == EBlockSoundGroup::DecoratedPotCracked && FMath::IsNearlyEqual(PotPixels, 14.f, 0.01f),
			FString::Printf(TEXT("posuda: stanja %d (8), polja %d (1), kopanje %.2f s (0), razbija je %d alata (krampa, mac, buzdovan; skare ne), obris %.1f piksela (14)"),
				Pot->GetNumStates(), Pot->ContainerSize, Pot->TimeToDestroy, Pot->ShatterTools.Num(), PotPixels));

		int32 Discs = 0;
		for (int32 Index = 0; Index < StaticEnum<EItemType>()->NumEnums() - 1; Index++)
		{
			const FItemDefinition* Def = Registry->GetItemDefinition((EItemType)StaticEnum<EItemType>()->GetValueByIndex(Index));
			Discs += Def && Def->JukeboxSong.IsValid() ? 1 : 0;
		}
		const FItemDefinition* Thirteen = Registry->GetItemDefinition(EItemType::MusicDisc13);
		Check(Discs == 21 && Thirteen && Thirteen->MaxStackSize == 1 && Thirteen->JukeboxSong.LengthInTicks() == 3560
			&& Thirteen->JukeboxSong.Description == TEXT("C418 - 13") && Thirteen->JukeboxSong.SoundEvent == FName(TEXT("music_disc.13")),
			FString::Printf(TEXT("ploce: %d (21); 13: hrpa %d (1), %d tickova (3560), opis \"%s\", zvuk %s"), Discs,
				Thirteen ? Thirteen->MaxStackSize : 0, Thirteen ? Thirteen->JukeboxSong.LengthInTicks() : 0,
				Thirteen ? *Thirteen->JukeboxSong.Description : TEXT(""), Thirteen ? *Thirteen->JukeboxSong.SoundEvent.ToString() : TEXT("")));

		const EItemType S = EItemType::StrippedOakLog, P = EItemType::OakPlanks, D = EItemType::Diamond, B = EItemType::Brick, N = EItemType::None;
		const FCraftingRecipe* ShelfRecipe = Recipes->FindMatchingRecipe({ S, S, S, N, N, N, S, S, S }, 3);
		const FCraftingRecipe* JukeboxRecipe = Recipes->FindMatchingRecipe({ P, P, P, P, D, P, P, P, P }, 3);
		const FCraftingRecipe* PotRecipe = Recipes->FindMatchingRecipe({ N, B, N, B, N, B, N, B, N }, 3);
		Check(ShelfRecipe && ShelfRecipe->Result.ItemType == EItemType::OakShelf && ShelfRecipe->Result.Count == 6
			&& JukeboxRecipe && JukeboxRecipe->Result.ItemType == EItemType::Jukebox && PotRecipe && PotRecipe->Result.ItemType == EItemType::DecoratedPot,
			FString::Printf(TEXT("recepti: oguljeno deblo -> %s x%d (OakShelf x6), daske i dijamant -> %s, cetiri cigle -> %s"),
				ShelfRecipe ? *ItemName(ShelfRecipe->Result.ItemType) : TEXT("nista"), ShelfRecipe ? ShelfRecipe->Result.Count : 0,
				JukeboxRecipe ? *ItemName(JukeboxRecipe->Result.ItemType) : TEXT("nista"), PotRecipe ? *ItemName(PotRecipe->Result.ItemType) : TEXT("nista")));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FVector North(0., -1., 0.);

	// 2. Polica: igrac koji gleda na sjever postavi policu licem na jug; polje po tocki pogotka na prednjoj stranici
	{
		const FIntVector Pos = Base;
		PlaceItemAt(Pos, EItemType::OakShelf, FIntVector(0, 0, 1), North);
		const FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Front(0., 1., 0.);
		const auto Hit = [&Center, this](double LocalX, double LocalZ)
		{
			return Center + FVector((LocalX - 0.5) * BlockSize, 0.5 * BlockSize, (LocalZ - 0.5) * BlockSize);
		};
		const int32 Left = GetShelfHitSlot(Pos, Hit(0.1, 0.5), Front);
		const int32 Middle = GetShelfHitSlot(Pos, Hit(0.5, 0.9), Front);
		const int32 Right = GetShelfHitSlot(Pos, Hit(0.9, 0.1), Front);
		const int32 Top = GetShelfHitSlot(Pos, Center + FVector(0., 0., 0.5 * BlockSize), FVector(0., 0., 1.));
		Check(GetBlockTypeAt(Pos) == EBlockType::OakShelf && Property(Pos, TEXT("facing")) == TEXT("south") && Property(Pos, TEXT("powered")) == TEXT("false")
			&& Left == 0 && Middle == 1 && Right == 2 && Top == INDEX_NONE,
			FString::Printf(TEXT("postavljena gleda %s (south), struja %s; polja po pogotku x=0.1/0.5/0.9: %d/%d/%d (0/1/2), gornja stranica %d (-1)"),
				*Property(Pos, TEXT("facing")), *Property(Pos, TEXT("powered")), Left, Middle, Right, Top));

		// Polica na sjever: polje 0 je na istoku (SelectableSlotContainer: NORTH 1 - x)
		const FIntVector Other = Pos + FIntVector(3, 0, 0);
		PlaceItemAt(Other, EItemType::OakShelf, FIntVector(0, 0, 1), FVector(0., 1., 0.));
		const FVector OtherCenter = GridToWorld(Other.X, Other.Y, Other.Z);
		const int32 WestEnd = GetShelfHitSlot(Other, OtherCenter + FVector(-0.4 * BlockSize, -0.5 * BlockSize, 0.), FVector(0., -1., 0.));
		const int32 WrongFace = GetShelfHitSlot(Other, OtherCenter + FVector(0., 0.5 * BlockSize, 0.), FVector(0., 1., 0.));
		Check(Property(Other, TEXT("facing")) == TEXT("north") && WestEnd == 2 && WrongFace == INDEX_NONE,
			FString::Printf(TEXT("polica na sjever: zapadni kraj prednje stranice je polje %d (2), straznja stranica %d (-1)"), WestEnd, WrongFace));
		SetBlockType(Other.X, Other.Y, Other.Z, EBlockType::Air);

		// ShelfBlock.swapSingleItem: cijela hrpa ide na policu, a u ruku ono sto je bilo u polju
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 10);
		const bool bPlaced = UseBlockWithStack(Pos, Hit(0.1, 0.5), Front, Held);
		const FName PlaceSound = LastEventSound;
		FBlockEntity* Entity = GetBlockEntity(Pos, false);
		Check(bPlaced && Held.IsEmpty() && Entity && SlotText(Entity->Slots[0]) == TEXT("Dirt x10") && PlaceSound == FName(TEXT("block.shelf.place_item")),
			FString::Printf(TEXT("zemlja x10 u polje 0: klik %s, u ruci %s, polje 0 %s, zvuk %s (place_item)"), bPlaced ? TEXT("da") : TEXT("ne"),
				*SlotText(Held), Entity ? *SlotText(Entity->Slots[0]) : TEXT("-"), *PlaceSound.ToString()));
		if (!Entity)
		{
			UE_LOG(LogVoxelBlocks, Log, TEXT("[SHELF] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
			return 0.f;
		}

		Held = MakeSlot(EItemType::Torch, 3);
		UseBlockWithStack(Pos, Hit(0.5, 0.5), Front, Held);
		Held = MakeSlot(EItemType::Stone, 5);
		const bool bSwapped = UseBlockWithStack(Pos, Hit(0.5, 0.5), Front, Held);
		const FName SwapSound = LastEventSound;
		Check(bSwapped && SlotText(Held) == TEXT("Torch x3") && SlotText(Entity->Slots[1]) == TEXT("Stone x5") && SwapSound == FName(TEXT("block.shelf.single_swap")),
			FString::Printf(TEXT("kamen x5 na baklje x3 u polju 1: u ruci %s (Torch x3), polje %s (Stone x5), zvuk %s (single_swap)"),
				*SlotText(Held), *SlotText(Entity->Slots[1]), *SwapSound.ToString()));

		Held = FInventorySlot();
		const bool bTaken = UseBlockWithStack(Pos, Hit(0.1, 0.5), Front, Held);
		const FName TakeSound = LastEventSound;
		FInventorySlot Empty;
		const int32 SoundsBefore = EventSoundsPlayed;
		const bool bNothing = UseBlockWithStack(Pos, Hit(0.9, 0.5), Front, Empty);
		Check(bTaken && SlotText(Held) == TEXT("Dirt x10") && Entity->Slots[0].IsEmpty() && TakeSound == FName(TEXT("block.shelf.take_item"))
			&& !bNothing && EventSoundsPlayed == SoundsBefore,
			FString::Printf(TEXT("prazna ruka na polje 0: u ruci %s (Dirt x10), zvuk %s (take_item); prazna ruka na prazno polje: klik %s (ne)"),
				*SlotText(Held), *TakeSound.ToString(), bNothing ? TEXT("da") : TEXT("ne")));

		// ShelfRenderer: predmet u polju 1 je na sredini, 0.25 bloka prema straznjoj ploci; polje 0 na zapadu
		Held = MakeSlot(EItemType::Torch, 3);
		UseBlockWithStack(Pos, Hit(0.1, 0.5), Front, Held);
		SyncShelfItems();
		AShelfItemsActor* Actor = ShelfItemActors.FindRef(Pos);
		FVector StoneCenter = FVector::ZeroVector, TorchCenter = FVector::ZeroVector;
		const bool bStone = Actor && Actor->GetSlotWorldCenter(1, StoneCenter);
		const bool bTorch = Actor && Actor->GetSlotWorldCenter(0, TorchCenter);
		const FVector StoneOffset = (StoneCenter - Center) / BlockSize;
		const FVector TorchOffset = (TorchCenter - Center) / BlockSize;
		Check(bStone && bTorch && Actor->GetSlotItem(2) == EItemType::None && StoneOffset.Equals(FVector(0., -0.25, 0.), 0.02)
			&& FMath::IsNearlyEqual(TorchOffset.X, -0.3125, 0.02) && FMath::IsNearlyEqual(TorchOffset.Y, -0.25, 0.02),
			FString::Printf(TEXT("prikaz: kamen u polju 1 na (%.3f, %.3f, %.3f) od sredine (0, -0.25, 0), baklja u polju 0 na (%.3f, %.3f) (-0.3125, -0.25), polje 2 prazno"),
				StoneOffset.X, StoneOffset.Y, StoneOffset.Z, TorchOffset.X, TorchOffset.Y));

		// Lom: polica ispusti sebe i sve iz polja (Containers.dropContents), prikaz nestane
		MarkDrops();
		DestroyBlockAt(Pos, true, EItemType::None, true);
		SyncShelfItems();
		const FString Dropped = DropsText(NewDrops());
		Check(Dropped == TEXT("Stone x5, Torch x3, OakShelf x1") && !ShelfItemActors.Contains(Pos),
			FString::Printf(TEXT("lom police: ispalo %s (Stone x5, Torch x3, OakShelf x1), prikaz %s"), *Dropped,
				ShelfItemActors.Contains(Pos) ? TEXT("ostao") : TEXT("nestao")));
	}

	// 3. Gramofon: ploca ulazi i svira (has_record, "Now Playing"), nota svakih 20 tickova, kraj nakon trajanja + 20 tickova
	{
		const FIntVector Pos = Base + FIntVector(0, 4, 0);
		PlaceItemAt(Pos, EItemType::Jukebox, FIntVector(0, 0, 1), North);
		const FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Up(0., 0., 1.);
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 4);
		const bool bDirt = UseBlockWithStack(Pos, Center, Up, Held);
		Held = MakeSlot(EItemType::MusicDisc13, 1);
		const int32 Started = JukeboxSongsStarted;
		const bool bInserted = UseBlockWithStack(Pos, Center, Up, Held);
		FBlockEntity* Entity = GetBlockEntity(Pos, false);
		Check(!bDirt && bInserted && Held.IsEmpty() && Property(Pos, TEXT("has_record")) == TEXT("true") && Entity && Entity->bSongPlaying
			&& JukeboxSongsStarted == Started + 1 && NowPlayingText == TEXT("Now Playing: C418 - 13") && NowPlayingTicks == 60,
			FString::Printf(TEXT("zemlja: klik %s (ne); ploca 13: u ruci %s, has_record %s, svira %s, natpis \"%s\" %d tickova (60)"),
				bDirt ? TEXT("da") : TEXT("ne"), *SlotText(Held), *Property(Pos, TEXT("has_record")),
				Entity && Entity->bSongPlaying ? TEXT("da") : TEXT("ne"), *NowPlayingText, NowPlayingTicks));
		if (!Entity)
		{
			UE_LOG(LogVoxelBlocks, Log, TEXT("[SHELF] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
			return 0.f;
		}

		// JukeboxSongPlayer.tick: nota u tickovima 0, 20, ... 3560 (179), 1.2 bloka iznad dna; 3580 tickova jos svira, 3581. stane
		BlockParticles[NoteParticleKind].Reset();
		for (int32 Tick = 0; Tick < 3580; Tick++)
		{
			StepLoadedFurnaces();
		}
		const bool bStillPlaying = Entity->bSongPlaying;
		const int32 Notes = BlockParticles[NoteParticleKind].Num();
		const FBlockParticle FirstNote = Notes > 0 ? BlockParticles[NoteParticleKind][0] : FBlockParticle();
		StepLoadedFurnaces();
		Check(bStillPlaying && !Entity->bSongPlaying && Notes == 179 && Property(Pos, TEXT("has_record")) == TEXT("true")
			&& FMath::IsNearlyEqual(FirstNote.Position.Z, Pos.Z + 0.7, 0.01) && FirstNote.Lifetime == 6 && FMath::IsNearlyEqual(FirstNote.Friction, 0.66f),
			FString::Printf(TEXT("nakon 3580 tickova svira %s, nakon 3581 %s; nota %d (179), prva %.2f iznad sredine (0.70), traje %d (6); ploca ostaje (has_record %s)"),
				bStillPlaying ? TEXT("da") : TEXT("ne"), Entity->bSongPlaying ? TEXT("da") : TEXT("ne"), Notes, FirstNote.Position.Z - Pos.Z,
				FirstNote.Lifetime, *Property(Pos, TEXT("has_record"))));
		BlockParticles[NoteParticleKind].Reset();

		// useWithoutItem: klik s plocom unutra je izbaci iznad bloka, i kad igrac drzi drugu plocu
		Held = MakeSlot(EItemType::MusicDiscCat, 1);
		MarkDrops();
		const bool bPopped = UseBlockWithStack(Pos, Center, Up, Held);
		TArray<AItemDrop*> Popped = NewDrops();
		const float PopHeight = Popped.Num() == 1 ? (Popped[0]->GetActorLocation().Z - Center.Z) / BlockSize : -1.f;
		Check(bPopped && SlotText(Held) == TEXT("MusicDiscCat x1") && Popped.Num() == 1 && Popped[0]->ItemType == EItemType::MusicDisc13
			&& PopHeight > 0.45f && Property(Pos, TEXT("has_record")) == TEXT("false") && Entity->Slots[0].IsEmpty(),
			FString::Printf(TEXT("klik s plocom unutra: izbaceno %s, %.2f bloka iznad sredine (0.51), u ruci ostaje %s, has_record %s (false)"),
				*DropsText(Popped), PopHeight, *SlotText(Held), *Property(Pos, TEXT("has_record"))));

		// Lom gramofona koji svira: ploca iskoci (popOutTheItem), gramofon ispadne po tablici
		UseBlockWithStack(Pos, Center, Up, Held);
		MarkDrops();
		DestroyBlockAt(Pos, true, EItemType::None, true);
		const FString Dropped = DropsText(NewDrops());
		Check(Dropped == TEXT("Jukebox x1, MusicDiscCat x1") && !JukeboxAudio.Contains(Pos),
			FString::Printf(TEXT("lom gramofona koji svira: ispalo %s (Jukebox x1, MusicDiscCat x1), zvuk %s"), *Dropped,
				JukeboxAudio.Contains(Pos) ? TEXT("svira") : TEXT("ugasen")));
	}

	// 4. Ukrasna posuda: hrpa ulazi komad po komad (zvuk visi s punocom, oblak prasine, ljuljanje), druga hrpa ne ulazi
	{
		const FIntVector Pos = Base + FIntVector(0, 8, 0);
		PlaceItemAt(Pos, EItemType::DecoratedPot, FIntVector(0, 0, 1), North);
		const FVector Center = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Side(0., 1., 0.);
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 64);
		const int32 DustBefore = BlockParticles[SmokeParticleKind].Num();
		const bool bFirst = UseBlockWithStack(Pos, Center, Side, Held);
		FBlockEntity* Entity = GetBlockEntity(Pos, false);
		const int32 Dust = BlockParticles[SmokeParticleKind].Num() - DustBefore;
		const FBlockParticle Plume = Dust > 0 ? BlockParticles[SmokeParticleKind].Last() : FBlockParticle();
		Check(Property(Pos, TEXT("facing")) == TEXT("north") && bFirst && SlotText(Held) == TEXT("Dirt x63") && Entity && SlotText(Entity->Slots[0]) == TEXT("Dirt x1")
			&& LastEventSound == FName(TEXT("block.decorated_pot.insert")) && FMath::IsNearlyEqual(LastPotInsertPitch, 0.7f + 0.5f / 64.f, 0.0001f)
			&& Dust == 7 && FMath::IsNearlyEqual(Plume.Position.Z, Pos.Z + 0.7, 0.01) && !Plume.bCollides && Plume.Lifetime >= 7 && Plume.Lifetime <= 35
			&& Entity->WobbleStyle == 0,
			FString::Printf(TEXT("gleda %s (north); zemlja: u ruci %s, u posudi %s, zvuk %s visine %.4f (0.7078), oblaka %d (7) na %.2f (0.70) bez sudara, traje %d (7-35), ljuljanje %d (0)"),
				*Property(Pos, TEXT("facing")), *SlotText(Held), Entity ? *SlotText(Entity->Slots[0]) : TEXT("-"), *LastEventSound.ToString(),
				LastPotInsertPitch, Dust, Plume.Position.Z - Pos.Z, Plume.Lifetime, Entity ? Entity->WobbleStyle : -1));
		if (!Entity)
		{
			UE_LOG(LogVoxelBlocks, Log, TEXT("[SHELF] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
			return 0.f;
		}

		// DecoratedPotRenderer: POSITIVE se nagne (oko x i z), nakon 7 tickova posuda je opet uspravna
		const auto VisualTransform = [this, &Pos]()
		{
			if (const ABlock* Actor = Blocks.FindRef(Pos))
			{
				return Actor->GetActorTransform();
			}
			FTransform Result;
			if (FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos)))
			{
				for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Chunk->InstanceSets)
				{
					if (const int32* Index = Pair.Value.GridToInstance.Find(Pos))
					{
						Pair.Value.Component->GetInstanceTransform(*Index, Result, /*bWorldSpace=*/true);
					}
				}
			}
			return Result;
		};
		const FTransform Upright = GetBlockInstanceTransform(Pos, EBlockType::DecoratedPot, GetBlockStateAt(Pos));
		UpdatePotWobbles(0.75f);
		const float Tilted = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		for (int32 Tick = 0; Tick < 8; Tick++)
		{
			StepBlockTick();
		}
		UpdatePotWobbles(0.f);
		const float After = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		Check(Tilted > 0.3f && Tilted < 3.f && After < 0.001f && !WobblingPots.Contains(Pos),
			FString::Printf(TEXT("ljuljanje POSITIVE u 0.75 ticka: nagib %.2f stupnja (0.3-3), nakon 8 tickova %.3f (0)"), Tilted, After));

		// Druga vrsta i prazna ruka: useWithoutItem, zvuk neuspjeha i ljuljanje NEGATIVE (oko okomite osi)
		FInventorySlot Stone = MakeSlot(EItemType::Stone, 5);
		const bool bStone = UseBlockWithStack(Pos, Center, Side, Stone);
		const FName FailSound = LastEventSound;
		const int32 Style = Entity->WobbleStyle;
		UpdatePotWobbles(0.5f);
		const float Twisted = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		FInventorySlot Hand;
		const bool bHand = UseBlockWithStack(Pos, Center, Side, Hand);
		Check(bStone && SlotText(Stone) == TEXT("Stone x5") && SlotText(Entity->Slots[0]) == TEXT("Dirt x1") && FailSound == FName(TEXT("block.decorated_pot.insert_fail"))
			&& Style == 1 && Twisted > 1.f && Twisted < 8.f && bHand && LastEventSound == FName(TEXT("block.decorated_pot.insert_fail")),
			FString::Printf(TEXT("kamen: u ruci %s (Stone x5), zvuk %s, ljuljanje %d (1), zakret %.2f stupnja (1-8); prazna ruka: klik %s, zvuk %s"),
				*SlotText(Stone), *FailSound.ToString(), Style, Twisted, bHand ? TEXT("da") : TEXT("ne"), *LastEventSound.ToString()));

		// Do pune hrpe: 64. komad ulazi (visina tona 1.2), 65. ne
		for (int32 Index = 0; Index < 63; Index++)
		{
			UseBlockWithStack(Pos, Center, Side, Held);
		}
		const float FullPitch = LastPotInsertPitch;
		const FString Full = SlotText(Entity->Slots[0]);
		FInventorySlot More = MakeSlot(EItemType::Dirt, 3);
		UseBlockWithStack(Pos, Center, Side, More);
		Check(Full == TEXT("Dirt x64") && Held.IsEmpty() && SlotText(More) == TEXT("Dirt x3") && FMath::IsNearlyEqual(FullPitch, 1.2f, 0.0001f)
			&& LastEventSound == FName(TEXT("block.decorated_pot.insert_fail")),
			FString::Printf(TEXT("puna posuda: %s (Dirt x64), zadnja visina %.3f (1.2), jos zemlje ostaje u ruci: %s"), *Full, FullPitch, *SlotText(More)));

		// Lom rukom: posuda ispadne cijela i s njom sadrzaj
		MarkDrops();
		DestroyBlockAt(Pos, true, EItemType::None, true);
		const FString ByHand = DropsText(NewDrops());
		Check(ByHand == TEXT("Dirt x64, DecoratedPot x1"),
			FString::Printf(TEXT("lom rukom: ispalo %s (Dirt x64, DecoratedPot x1)"), *ByHand));

		// Lom krampom (playerWillDestroy): cracked, zvuk DecoratedPotCracked, krhotine = cetiri cigle; skare je ne razbiju
		PlaceItemAt(Pos, EItemType::DecoratedPot, FIntVector(0, 0, 1), North);
		Held = MakeSlot(EItemType::Torch, 2);
		UseBlockWithStack(Pos, Center, Side, Held);
		ShatterDecoratedPot(Pos, EItemType::Shears);
		const FString AfterShears = Property(Pos, TEXT("cracked"));
		ShatterDecoratedPot(Pos, EItemType::WoodenPickaxe);
		const FString AfterPickaxe = Property(Pos, TEXT("cracked"));
		const EBlockSoundGroup Group = GetStateSoundGroup(Pos, EBlockType::DecoratedPot);
		MarkDrops();
		DestroyBlockAt(Pos, true, EItemType::WoodenPickaxe, true);
		const FString Shattered = DropsText(NewDrops());
		Check(AfterShears == TEXT("false") && AfterPickaxe == TEXT("true") && Group == EBlockSoundGroup::DecoratedPotCracked
			&& Shattered == TEXT("Torch x1, Brick x4"),
			FString::Printf(TEXT("skare: cracked %s (false), krampa: %s (true), zvuk %s; ispalo %s (Torch x1, Brick x4)"), *AfterShears, *AfterPickaxe,
				*StaticEnum<EBlockSoundGroup>()->GetNameStringByValue((int64)Group), *Shattered));
	}

	MarkDrops();
	UE_LOG(LogVoxelBlocks, Log, TEXT("[SHELF] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.f;
}
