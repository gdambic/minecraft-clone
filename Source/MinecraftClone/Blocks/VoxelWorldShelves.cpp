// Polica, gramofon i ukrasna posuda (Docs/PLAN_AllBlocks.md, korak 7, dio 7e): ono sto je u svijetu i na klijentu -
// ShelfRenderer, zvuk pjesme gramofona (LevelEventHandler) i natpis "Now Playing", DecoratedPotRenderer, oblak prasine
// i razbijanje posude. Desni klik je u ContainerBlock.cpp, sadrzaj u BlockEntity.cpp. Procitano iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "GameClockSubsystem.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"
#include "ShelfItemsActor.h"
#include "Components/AudioComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

namespace
{
	/** Gui.setOverlayMessage: natpis traje 60 tickova */
	constexpr int32 GNowPlayingTicks = 60;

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

	/** ARGB.red/green/blue kao boja cestice: Minecraft mnozi u prikaznom prostoru, nas materijal u linearnom */
	FLinearColor DisplayToLinear(float R, float G, float B)
	{
		return FLinearColor(FMath::Pow(FMath::Max(R, 0.f), 2.2f), FMath::Pow(FMath::Max(G, 0.f), 2.2f), FMath::Pow(FMath::Max(B, 0.f), 2.2f));
	}
}

EBlockSoundGroup AVoxelWorld::GetStateSoundGroup(const FIntVector& Pos, EBlockType Type) const
{
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Def->CrackedSoundGroup != EBlockSoundGroup::None
		&& Def->GetOptionalValue(GetBlockStateAt(Pos), BSP::Cracked).Get(false))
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
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::DecoratedPot ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Tool != EItemType::None && Def->ShatterTools.Contains(Tool))
	{
		const uint16 State = GetBlockStateAt(Pos);
		SetBlockData(Pos, Type, /*bMarkModified=*/true, Def->SetValue(State, BSP::Cracked, true));
	}
}

bool AVoxelWorld::GetNowPlayingOverlay(FString& OutText, float& OutTicksLeft) const
{
	if (NowPlayingTicks <= 0 || NowPlayingText.IsEmpty())
	{
		return false;
	}
	OutText = NowPlayingText;
	OutTicksLeft = (float)NowPlayingTicks - (Clock ? Clock->GetPartialTick() : 0.f);
	return true;
}

// === GRAMOFON ===

void AVoxelWorld::PlayJukeboxSong(const FIntVector& Pos, EItemType Record)
{
	const FItemDefinition* ItemDef = Registry && Record != EItemType::None ? Registry->GetItemDefinition(Record) : nullptr;
	if (!ItemDef || !ItemDef->JukeboxSong.IsValid())
	{
		return;
	}
	// LevelEventHandler.playJukeboxSong: zaustavi prethodnu pjesmu na Pos i pusti novu
	JukeboxSongsStarted++;
	StopJukeboxSong(Pos);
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

void AVoxelWorld::StopJukeboxSong(const FIntVector& Pos)
{
	// LevelEventHandler.stopJukeboxSong
	TObjectPtr<UAudioComponent> Audio;
	if (JukeboxAudio.RemoveAndCopyValue(Pos, Audio) && Audio)
	{
		Audio->Stop();
	}
}

void AVoxelWorld::AddDustPlumeParticle(const FVector& Position)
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

void AVoxelWorld::UpdatePotWobble(const FIntVector& Pos)
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FDecoratedPotBlockEntity* Pot = Found ? CastBlockEntity<FDecoratedPotBlockEntity>(Found->Get()) : nullptr;
	if (Pot && Pot->WobbleStyle >= 0)
	{
		WobblingPots.Add(Pos);
	}
}

void AVoxelWorld::UpdatePotWobbles(float Partial)
{
	if (WobblingPots.Num() == 0)
	{
		return;
	}
	for (auto It = WobblingPots.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = *It;
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::DecoratedPot ? Registry->GetBlockDefinition(Type) : nullptr;
		const TUniquePtr<FBlockEntity>* Found = Def ? BlockEntities.Find(Pos) : nullptr;
		FDecoratedPotBlockEntity* Entity = Found ? CastBlockEntity<FDecoratedPotBlockEntity>(Found->Get()) : nullptr;
		using FPot = FDecoratedPotBlockEntity;
		if (!Entity || Entity->Type != Type || Entity->WobbleStyle < 0)
		{
			It.RemoveCurrent();
			continue;
		}
		const FTransform Base = GetBlockInstanceTransform(Pos, Type, GetBlockStateAt(Pos));
		// DecoratedPotRenderer.extractRenderState: (gameTime - pocetak + partial) / trajanje
		const float Progress = ((float)(GetGameTime() - Entity->WobbleStartTick) + Partial) / (float)FPot::WobbleDurations[Entity->WobbleStyle];
		if (Progress < 0.f || Progress > 1.f)
		{
			Entity->WobbleStyle = -1;
			SetBlockVisualTransform(Pos, Base);
			It.RemoveCurrent();
			continue;
		}
		// DecoratedPotRenderer.submit: zakret oko donje sredine posude (0.5, 0, 0.5) u prostoru modela
		FQuat Wobble = FQuat::Identity;
		if (Entity->WobbleStyle == FPot::WobblePositive)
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

void AVoxelWorld::UpdateShelfItems(const FIntVector& Pos)
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FContainerBlockEntity* Entity = Found ? CastBlockEntity<FContainerBlockEntity>(Found->Get()) : nullptr;
	const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
	const EBlockType Type = GetBlockTypeAt(Pos);
	const bool bShow = Registry && Chunk && Chunk->bVisualsBuilt && Entity && Entity->Type == Type
		&& BehaviorByType[(uint16)Type] == EBlockBehavior::Shelf
		&& Entity->Slots.ContainsByPredicate([](const FInventorySlot& Slot) { return !Slot.IsEmpty(); });
	TObjectPtr<AShelfItemsActor>* Existing = ShelfItemActors.Find(Pos);
	AShelfItemsActor* Actor = Existing && IsValid(*Existing) ? Existing->Get() : nullptr;
	if (!bShow)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		ShelfItemActors.Remove(Pos);
		return;
	}
	if (!Actor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Actor = GetWorld()->SpawnActor<AShelfItemsActor>(AShelfItemsActor::StaticClass(), FTransform(GridToWorld(Pos.X, Pos.Y, Pos.Z)), Params);
		if (!Actor)
		{
			return;
		}
		ShelfItemActors.Add(Pos, Actor);
	}

	const uint16 State = GetBlockStateAt(Pos);
	const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
	// ShelfRenderer.submit: zakret oko y za -facing.toYRot; submitItem: pomak ((polje - 1) * 0.3125, 0, -0.25)
	// od sredine bloka, mjerilo 0.25, predmet centriran po visini; ON_SHELF zakret modela predmeta (block.json
	// 180 oko y, ravna slika bez zakreta)
	const float FrameAngle = FMath::DegreesToRadians(-ToYRot(Def ? Def->GetFacing(State) : FIntVector(0, -1, 0)));
	for (int32 Slot = 0; Slot < AShelfItemsActor::NumSlots; Slot++)
	{
		const FInventorySlot Item = Entity->Slots.IsValidIndex(Slot) ? Entity->Slots[Slot] : FInventorySlot();
		const FItemDefinition* ItemDef = !Item.IsEmpty() ? Registry->GetItemDefinition(Item.ItemType) : nullptr;
		const bool bFlat = ItemDef && ItemDef->Display.Type == TEXT("sprite");
		const FVector Offset = RotateMc(1, FrameAngle, FVector((Slot - 1) * 0.3125, -0.25, 0.)) * BlockSize;
		const FQuat Rotation = McQuat(1, FrameAngle + (bFlat ? 0.f : UE_PI));
		Actor->SetSlotItem(Slot, Item.IsEmpty() ? EItemType::None : Item.ItemType, Offset, Rotation.Rotator());
	}
}
