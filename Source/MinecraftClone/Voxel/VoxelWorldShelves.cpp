// Polica, gramofon i ukrasna posuda (Docs/PLAN_AllBlocks.md, korak 7, dio 7e): ShelfBlock, ShelfBlockEntity
// i ShelfRenderer; JukeboxBlock, JukeboxBlockEntity i JukeboxSongPlayer; DecoratedPotBlock,
// DecoratedPotBlockEntity i DecoratedPotRenderer. Pravila su procitana iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "ShelfItemsActor.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"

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
