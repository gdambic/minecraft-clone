// Polica, gramofon i ukrasna posuda (Docs/PLAN_AllBlocks.md, korak 7, dio 7e): ono sto je u svijetu i na klijentu -
// ShelfRenderer, zvuk pjesme gramofona (LevelEventHandler) i natpis "Now Playing", DecoratedPotRenderer, oblak prasine
// i razbijanje posude. Desni klik je u ContainerBlock.cpp, sadrzaj u BlockEntity.cpp. Procitano iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "VoxelChunkRenderer.h"
#include "BlockParticleComponent.h"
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
	FRandomStream& ParticleRandom = Particles->GetRandom();
	// DustPlumeParticle -> BaseAshSmokeParticle(0.7, 0.6, 0.7, 0, 0.15, 0, skala 1, boja 0.5, trajanje 7, gravitacija 0.5,
	// bez fizike): slicice dima, boja 0xBAB1C2 umanjena za nextFloat * 0.2, po ticku gravitacija * 0.88 i trenje * 0.92
	FBlockParticle Particle;
	const FVector Random = Particles->RandomVelocity(FVector::ZeroVector);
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
	Particles->Add(SmokeParticleKind, Particle);
}

// === UKRASNA POSUDA ===

void AVoxelWorld::SetBlockVisualTransform(const FIntVector& Pos, const FTransform& Transform)
{
	if (ABlock* Actor = Blocks.FindRef(Pos))
	{
		Actor->SetActorTransform(Transform);
		return;
	}
	Renderer->SetInstanceTransform(Pos, Transform);
}

// === POLICA ===

