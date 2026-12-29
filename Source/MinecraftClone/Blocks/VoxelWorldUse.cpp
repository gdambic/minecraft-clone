// Desni klik na blok po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): poluga i
// gumb (useWithoutItem); test je u Tests/UseTest.cpp. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockBehavior.h"
#include "BlockRegistry.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

void AVoxelWorld::PlayUseSound(const FIntVector& Pos, EBlockType Type, bool bOn, float Volume, float Pitch, const FVector& Offset)
{
	const FVector Location = GridToWorld(Pos.X, Pos.Y, Pos.Z) + Offset * BlockSize;
	float SampleVolume = 1.f;
	float SamplePitch = 1.f;
	UseSoundsPlayed++;
	LastUseSoundLocation = Location;
	if (USoundBase* Sound = Registry ? Registry->GetUseSound(Type, bOn, SampleVolume, SamplePitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, Volume * SampleVolume, Pitch * SamplePitch);
	}
}

void AVoxelWorld::PlayEventSoundAt(const FIntVector& Pos, FName Event, float Volume, float Pitch)
{
	float SoundVolume = 1.f;
	float SoundPitch = 1.f;
	EventSoundsPlayed++;
	LastEventSound = Event;
	LastEventSoundPitch = Pitch;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, SoundVolume, SoundPitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), SoundVolume * Volume, SoundPitch * Pitch);
	}
}

void AVoxelWorld::PlayEventSoundAtLocation(const FVector& Location, FName Event, float Volume, float Pitch)
{
	float SoundVolume = 1.f;
	float SoundPitch = 1.f;
	EventSoundsPlayed++;
	LastEventSound = Event;
	LastEventSoundPitch = Pitch;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, SoundVolume, SoundPitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, SoundVolume * Volume, SoundPitch * Pitch);
	}
}

bool AVoxelWorld::UseBlockAt(FIntVector Pos, FVector LookDirection)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	// BlockBehaviour.useWithoutItem (poluga, gumb, vrata, bobice vrijeze)
	FBlockUseContext Context;
	Context.LookDirection = LookDirection;
	return Def->GetBehavior().UseWithoutItem(*this, Pos, GetBlockStateAt(Pos), Context);
}

bool AVoxelWorld::UseBlockAt(FIntVector Pos, FVector LookDirection, const FVector& HitLocation, const FVector& HitNormal)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	FBlockUseContext Context;
	Context.LookDirection = LookDirection;
	Context.HitLocation = (HitLocation - GetActorLocation()) / BlockSize;
	Context.HitNormal = HitNormal;
	return Def->GetBehavior().UseWithoutItem(*this, Pos, GetBlockStateAt(Pos), Context);
}

bool AVoxelWorld::UseBlock(FIntVector Pos, FInventorySlot& InOutHeld, const FBlockUseContext& Context)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	// ServerPlayerGameMode.useItemOn: useWithoutItem samo kad useItemOn vrati TRY_WITH_EMPTY_HAND
	const EBlockUseResult Result = Def->GetBehavior().UseItemOn(*this, Pos, GetBlockStateAt(Pos), InOutHeld, Context);
	if (Result == EBlockUseResult::Success)
	{
		return true;
	}
	if (Result != EBlockUseResult::TryWithEmptyHand)
	{
		return false;
	}
	const EBlockType NowType = GetBlockTypeAt(Pos);
	const FBlockDefinition* NowDef = NowType != EBlockType::Air ? Registry->GetBlockDefinition(NowType) : nullptr;
	return NowDef && NowDef->GetBehavior().UseWithoutItem(*this, Pos, GetBlockStateAt(Pos), Context);
}

bool AVoxelWorld::UseItemOn(FIntVector Pos, const FVector& HitLocation, const FVector& HitNormal, FInventorySlot& InOutHeld)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	FBlockUseContext Context;
	Context.HitLocation = (HitLocation - GetActorLocation()) / BlockSize;
	Context.HitNormal = HitNormal;
	return Def->GetBehavior().UseItemOn(*this, Pos, GetBlockStateAt(Pos), InOutHeld, Context) == EBlockUseResult::Success;
}

bool AVoxelWorld::PlaceItem(const FIntVector& Clicked, const FIntVector& ClickedFace, EItemType Item, const FVector& LookDirection,
	const TOptional<FVector>& ClickLocation, bool bSecondaryUse)
{
	const FVector HitLocation = ClickLocation.IsSet() ? GetActorLocation() + ClickLocation.GetValue() * BlockSize : FVector::ZeroVector;
	return PlaceItemAt(Clicked + ClickedFace, Item, ClickedFace, LookDirection, ClickLocation.IsSet() ? &HitLocation : nullptr, bSecondaryUse);
}

void AVoxelWorld::PopResource(const FIntVector& Pos, EItemType Item, int32 Count)
{
	const float Jitter = BlockSize * 0.25f;
	for (int32 Index = 0; Index < Count; Index++)
	{
		AItemDrop::SpawnItemDrop(this, Item, GridToWorld(Pos.X, Pos.Y, Pos.Z)
			+ FVector(FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter), FMath::FRandRange(-Jitter, Jitter)));
	}
}

void AVoxelWorld::PlayLocalSoundAt(const FIntVector& Pos, FName Event)
{
	float Volume = 1.f;
	float Pitch = 1.f;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, Volume, Pitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch, 0.f,
			Registry->GetBlockSoundAttenuation());
	}
}
