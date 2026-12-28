// Desni klik na blok po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): poluga i
// gumb (useWithoutItem); test je u Tests/UseTest.cpp. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "ToolData.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

void AVoxelWorld::PlayClickSound(const FIntVector& Pos, EBlockType Type, bool bOn)
{
	// LeverBlock.playSound: glasnoca 0.3, visina 0.6 kad se ukljuci i 0.5 kad se iskljuci;
	// ButtonBlock.playSound: 1 i 1 (glasnocu i visinu gumba daje sounds.json)
	if (BehaviorByType[(uint16)Type] == EBlockBehavior::Lever)
	{
		PlayUseSound(Pos, Type, bOn, 0.3f, bOn ? 0.6f : 0.5f);
	}
	else
	{
		PlayUseSound(Pos, Type, bOn, 1.f, 1.f);
	}
}

void AVoxelWorld::PlayUseSound(const FIntVector& Pos, EBlockType Type, bool bOn, float Volume, float Pitch)
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	float SampleVolume = 1.f;
	float SamplePitch = 1.f;
	USoundBase* Sound = Registry ? Registry->GetUseSound(Type, bOn, SampleVolume, SamplePitch) : nullptr;
	if (Sound)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume * SampleVolume, Pitch * SamplePitch);
	}
}

void AVoxelWorld::PlayUseSoundAt(const FVector& Location, EBlockType Type, bool bOn, float Volume, float Pitch)
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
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
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	float SoundVolume = 1.f;
	float SoundPitch = 1.f;
	EventSoundsPlayed++;
	LastEventSound = Event;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, SoundVolume, SoundPitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), SoundVolume * Volume, SoundPitch * Pitch);
	}
}

void AVoxelWorld::PlayEventSoundAtLocation(const FVector& Location, FName Event, float Volume, float Pitch)
{
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	float SoundVolume = 1.f;
	float SoundPitch = 1.f;
	EventSoundsPlayed++;
	LastEventSound = Event;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, SoundVolume, SoundPitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, Location, SoundVolume * Volume, SoundPitch * Pitch);
	}
}

bool AVoxelWorld::UseBlockAt(FIntVector Pos, FVector LookDirection)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	const uint16 State = GetBlockStateAt(Pos);
	const bool bPowered = Def->GetStatePropertyValue(State, TEXT("powered")) == TEXT("true");
	switch (Def->Behavior)
	{
	case EBlockBehavior::CaveVines:
	case EBlockBehavior::CaveVinesPlant:
		// CaveVinesBlock i CaveVinesPlantBlock.useWithoutItem -> CaveVines.use: bobice se uberu, bez njih klik ide dalje
		return HarvestCaveVines(Pos);

	case EBlockBehavior::Lever:
		// LeverBlock.useWithoutItem: svaki klik prebaci polugu
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("powered"), bPowered ? TEXT("false") : TEXT("true")));
		PlayClickSound(Pos, Type, !bPowered);
		return true;

	case EBlockBehavior::Button:
		// ButtonBlock.useWithoutItem: pritisnut gumb klik potrosi, ali ne radi nista;
		// inace se pritisne i sam vrati nakon PressTicks tickova
		if (!bPowered)
		{
			SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("powered"), TEXT("true")));
			ScheduleBlockTick(Pos, Def->PressTicks);
			PlayClickSound(Pos, Type, true);
		}
		return true;

	case EBlockBehavior::Door:
	case EBlockBehavior::Trapdoor:
	{
		// DoorBlock/TrapDoorBlock.useWithoutItem: zeljezna se ne otvaraju rukom (klik ide dalje);
		// druga polovica vrata kopira stanje u UpdateConnections (updateShape)
		if (!Def->bOpenByHand)
		{
			return false;
		}
		const bool bOpen = Def->GetStatePropertyValue(State, TEXT("open")) != TEXT("true");
		SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("open"), bOpen ? TEXT("true") : TEXT("false")));
		NotifyNeighborsChanged(Pos);
		// playSound: glasnoca 1, visina nextFloat * 0.1 + 0.9
		PlayUseSound(Pos, Type, bOpen, 1.f, FMath::FRand() * 0.1f + 0.9f);
		return true;
	}

	case EBlockBehavior::FenceGate:
	{
		// FenceGateBlock.useWithoutItem: otvorena se zatvore; zatvorena se otvore od igraca,
		// a ako gledaju prema njemu, okrenu se na njegovu stranu
		uint16 NewState = State;
		const bool bWasOpen = Def->GetStatePropertyValue(State, TEXT("open")) == TEXT("true");
		if (!bWasOpen)
		{
			const FIntVector Look = FMath::Abs(LookDirection.X) >= FMath::Abs(LookDirection.Y)
				? FIntVector(LookDirection.X >= 0. ? 1 : -1, 0, 0) : FIntVector(0, LookDirection.Y >= 0. ? 1 : -1, 0);
			if (Def->GetFacing(State) == Look * -1)
			{
				NewState = Def->WithStatePropertyValue(NewState, TEXT("facing"), BlockFacing::NameFromDirection(Look));
			}
		}
		NewState = Def->WithStatePropertyValue(NewState, TEXT("open"), bWasOpen ? TEXT("false") : TEXT("true"));
		SetBlockStateAt(Pos, NewState);
		NotifyNeighborsChanged(Pos);
		PlayUseSound(Pos, Type, !bWasOpen, 1.f, FMath::FRand() * 0.1f + 0.9f);
		return true;
	}

	default:
		return false;
	}
}

bool AVoxelWorld::UseItemOnBlock(FIntVector Pos, EItemType Item, FIntVector ClickedFace, FVector LookDirection)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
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
		const uint16 State = CarvedDef ? CarvedDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Facing)) : 0;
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
	const FString Axis = Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("axis"));
	const uint16 State = StrippedDef && !Axis.IsEmpty() ? StrippedDef->WithStatePropertyValue(0, TEXT("axis"), Axis) : 0;
	SetBlockType(Pos.X, Pos.Y, Pos.Z, Def->StrippedBlock, State);
	PlayEventSoundAt(Pos, TEXT("item.axe.strip"));
	return true;
}

void AVoxelWorld::ReleaseButton(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	// ButtonBlock.tick: pritisnut gumb se vraca
	if (Def.GetStatePropertyValue(State, TEXT("powered")) == TEXT("true"))
	{
		SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("powered"), TEXT("false")));
		PlayClickSound(Pos, Def.BlockType, false);
	}
}
