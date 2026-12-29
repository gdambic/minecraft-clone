// Desni klik na blok po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): poluga i
// gumb (useWithoutItem); test je u Tests/UseTest.cpp. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockBehavior.h"
#include "BlockRegistry.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "ToolData.h"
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

bool AVoxelWorld::UseItemOnBlock(FIntVector Pos, EItemType Item, FIntVector ClickedFace, FVector LookDirection)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;

	// ShovelItem.useOn: lopata na travi, zemlji i slicnom (oznaka shovel_flattenable) pravi zemljani
	// put, ali ne klikom na donju stranicu i samo ako je iznad zrak; svira item.shovel.flatten
	if (Def && UToolDataLibrary::IsCorrectTool(Item, EToolClass::Shovel) && Registry->HasBlockTag(Type, TEXT("shovel_flattenable")))
	{
		if (ClickedFace.Z < 0 || GetBlockTypeAt(Pos + FIntVector(0, 0, 1)) != EBlockType::Air)
		{
			return false;
		}
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::DirtPath);
		float Volume = 1.f;
		float Pitch = 1.f;
		if (USoundBase* Sound = Registry->GetEventSound(TEXT("item.shovel.flatten"), Volume, Pitch))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
		}
		return true;
	}

	// PumpkinBlock.useItemOn: skare izrezbare bundevu prema kliknutoj stranici, a klik odozgo ili odozdo prema
	// igracu (player.getDirection().getOpposite()); svira block.pumpkin.carve. Sjemenke iz tablice carve/pumpkin
	// ne ispadnu, jer ih igra nema (cekaju oranicu, odluka 2).
	if (Def && Def->ShearsCarveBlock != EBlockType::Air && Item == EItemType::Shears)
	{
		FIntVector Facing = ClickedFace;
		if (Facing.Z != 0 || Facing == FIntVector::ZeroValue)
		{
			const FIntVector Look = FMath::Abs(LookDirection.X) >= FMath::Abs(LookDirection.Y)
				? FIntVector(LookDirection.X >= 0. ? 1 : -1, 0, 0) : FIntVector(0, LookDirection.Y >= 0. ? 1 : -1, 0);
			Facing = Look * -1;
		}
		const FBlockDefinition* CarvedDef = Registry->GetBlockDefinition(Def->ShearsCarveBlock);
		const uint16 State = CarvedDef && CarvedDef->HasProperty(BSP::Facing) ? CarvedDef->SetValue(0, BSP::Facing, Facing) : 0;
		float Volume = 1.f;
		float Pitch = 1.f;
		if (USoundBase* Sound = Registry->GetEventSound(TEXT("block.pumpkin.carve"), Volume, Pitch))
		{
			UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
		}
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Def->ShearsCarveBlock, State);
		return true;
	}

	if (!Def || !UToolDataLibrary::IsCorrectTool(Item, EToolClass::Axe))
	{
		return false;
	}
	// AxeItem.evaluateNewBlockState: guljenje, pa struganje oksidacije i skidanje voska (bakar)
	if (Def->StrippedBlock == EBlockType::Air)
	{
		return UseAxeOnCopper(Pos, Item);
	}

	// Oguljeni blok s istim stanjem (os stupa); svira item.axe.strip
	const FBlockDefinition* StrippedDef = Registry->GetBlockDefinition(Def->StrippedBlock);
	const TOptional<EBlockAxis> Axis = Def->GetOptionalValue(GetBlockStateAt(Pos), BSP::Axis);
	const uint16 State = StrippedDef && Axis.IsSet() && StrippedDef->HasProperty(BSP::Axis) ? StrippedDef->SetValue(0, BSP::Axis, Axis.GetValue()) : 0;
	SetBlockType(Pos.X, Pos.Y, Pos.Z, Def->StrippedBlock, State);
	PlayEventSoundAt(Pos, TEXT("item.axe.strip"));
	return true;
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
