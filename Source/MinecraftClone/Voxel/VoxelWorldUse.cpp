// Desni klik na blok po Minecraftu (Docs/PLAN_AllBlocks.md, korak 2): poluga i
// gumb (useWithoutItem), te voxel.usetest. Dio AVoxelWorld-a izdvojen u zasebnu
// datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"
#include "ToolData.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;


/**
 * voxel.usetest - provjeri desni klik ([USE] u logu): polugu, gumb i slaganje
 * ploca prema mjestu klika. Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelUseTestCmd(
	TEXT("voxel.usetest"),
	TEXT("Provjeri desni klik na blok: polugu, gumb i postavljanje ploce prema mjestu klika."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunUseTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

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

// === voxel.usetest ===

float AVoxelWorld::RunUseTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[USE] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[USE] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	const auto BoxText = [](const FBox& Box)
	{
		return FString::Printf(TEXT("(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)"), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z);
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 20));
	const FIntVector Up(0, 0, 1);
	const FVector LookDown(0.3f, 0.f, -0.95f);
	TArray<FIntVector> Built;
	const auto Build = [this, &Built](const FIntVector& Pos, EBlockType Type)
	{
		if (PlaceBlockAt(Pos, Type))
		{
			Built.Add(Pos);
		}
	};
	Check(UseBlockAt(Base) == false, TEXT("klik u zrak ne radi nista"));

	// 1. Poluga: klik je prebaci, drugi klik vrati; izgled prati stanje, obris ostaje isti
	{
		const FIntVector Floor = Base;
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = PlaceItemAt(Pos, EItemType::Lever, Up, LookDown);
		Built.Add(Pos);
		const FString Initial = Property(Pos, TEXT("powered"));
		const uint16 ModelOff = GetVisualKey(EBlockType::Lever, GetBlockStateAt(Pos)).Model;
		const FBox BoxOff = GetBlockOutlineBox(EBlockType::Lever, GetBlockStateAt(Pos));

		const bool bUsed = UseBlockAt(Pos);
		const FString AfterFirst = Property(Pos, TEXT("powered"));
		const uint16 ModelOn = GetVisualKey(EBlockType::Lever, GetBlockStateAt(Pos)).Model;
		const FBox BoxOn = GetBlockOutlineBox(EBlockType::Lever, GetBlockStateAt(Pos));
		const bool bInstanceOn = HasBlockInstance(Pos);
		const FString FaceAfter = Property(Pos, TEXT("face"));

		UseBlockAt(Pos);
		const FString AfterSecond = Property(Pos, TEXT("powered"));
		Check(bPlaced && bUsed && Initial == TEXT("false") && AfterFirst == TEXT("true") && AfterSecond == TEXT("false")
			&& ModelOff != ModelOn && bInstanceOn && FaceAfter == TEXT("floor")
			&& BoxOff.Min.Equals(BoxOn.Min, 0.1) && BoxOff.Max.Equals(BoxOn.Max, 0.1),
			FString::Printf(TEXT("poluga: powered %s -> %s -> %s (false, true, false), model %d pa %d (razliciti), obris ukljucene %s kao iskljucene %s"),
				*Initial, *AfterFirst, *AfterSecond, (int32)ModelOff, (int32)ModelOn, *BoxText(BoxOn), *BoxText(BoxOff)));
	}

	// 2. Gumb: pritisne se, klik dok je pritisnut ne radi nista, vrati se sam nakon 20 tickova
	{
		const FIntVector Floor = Base + FIntVector(3, 0, 0);
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = PlaceItemAt(Pos, EItemType::StoneButton, Up, LookDown);
		Built.Add(Pos);
		const FBlockDefinition* ButtonDef = Registry->GetBlockDefinition(EBlockType::StoneButton);
		const int32 PressTicks = ButtonDef ? ButtonDef->PressTicks : 0;

		const bool bUsed = UseBlockAt(Pos);
		const FString Pressed = Property(Pos, TEXT("powered"));
		const FBox PressedBox = GetBlockOutlineBox(EBlockType::StoneButton, GetBlockStateAt(Pos));
		for (int32 i = 0; i < 5; i++)
		{
			StepBlockTick();
		}
		const bool bUsedAgain = UseBlockAt(Pos);
		for (int32 i = 5; i < PressTicks - 1; i++)
		{
			StepBlockTick();
		}
		const FString BeforeRelease = Property(Pos, TEXT("powered"));
		StepBlockTick();
		const FString Released = Property(Pos, TEXT("powered"));
		const FBox ReleasedBox = GetBlockOutlineBox(EBlockType::StoneButton, GetBlockStateAt(Pos));
		// Visina obrisa u Minecraftovim pikselima: 2 otpusten, 1 pritisnut
		const double PressedHeight = PressedBox.GetSize().Z / BlockSize * 16.0;
		const double ReleasedHeight = ReleasedBox.GetSize().Z / BlockSize * 16.0;
		Check(bPlaced && bUsed && bUsedAgain && PressTicks == 20 && Pressed == TEXT("true") && BeforeRelease == TEXT("true") && Released == TEXT("false")
			&& FMath::IsNearlyEqual(PressedHeight, 1.0, 0.05) && FMath::IsNearlyEqual(ReleasedHeight, 2.0, 0.05),
			FString::Printf(TEXT("gumb: nakon klika powered=%s, nakon %d tickova %s, nakon %d tickova %s (true, true, false); visina obrisa %.2f pa %.2f piksela (1 i 2)"),
				*Pressed, PressTicks - 1, *BeforeRelease, PressTicks, *Released, PressedHeight, ReleasedHeight));
	}

	// 3. Ploca prema mjestu klika (SlabBlock.getStateForPlacement i canBeReplaced)
	{
		const EItemType Slab = EItemType::SmoothStoneSlab;
		const FVector Look(1.f, 0.f, 0.f);
		const float Quarter = BlockSize * 0.25f;

		// Zid od dva kamena bloka; klik na njegovu zapadnu stranicu
		const FIntVector Wall = Base + FIntVector(8, 0, 0);
		Build(Wall, EBlockType::Stone);
		Build(Wall + Up, EBlockType::Stone);
		const FIntVector West(-1, 0, 0);

		// Gornja polovica stranice -> gornja ploca; donja polovica -> donja ploca
		const FIntVector HighPos = Wall + Up + West;
		const FVector HighHit = GridToWorld(Wall.X, Wall.Y, Wall.Z + 1) + FVector(-BlockSize * 0.5f, 0.f, Quarter);
		PlaceItemAt(HighPos, Slab, West, Look, &HighHit);
		Built.Add(HighPos);
		const FIntVector LowPos = Wall + West;
		const FVector LowHit = GridToWorld(Wall.X, Wall.Y, Wall.Z) + FVector(-BlockSize * 0.5f, 0.f, -Quarter);
		PlaceItemAt(LowPos, Slab, West, Look, &LowHit);
		Built.Add(LowPos);
		Check(Property(HighPos, TEXT("type")) == TEXT("top") && Property(LowPos, TEXT("type")) == TEXT("bottom"),
			FString::Printf(TEXT("ploca na stranicu bloka: klik u gornju polovicu -> %s (top), u donju -> %s (bottom)"),
				*Property(HighPos, TEXT("type")), *Property(LowPos, TEXT("type"))));

		// Klik na gornju stranicu donje ploce istom plocom -> dvostruka, na istom mjestu
		const FVector TopOfLow = GridToWorld(LowPos.X, LowPos.Y, LowPos.Z);
		const bool bMerged = PlaceItemAt(LowPos + Up, Slab, Up, FVector(0.f, 0.f, -1.f), &TopOfLow);
		Check(bMerged && Property(LowPos, TEXT("type")) == TEXT("double") && GetBlockTypeAt(LowPos + Up) == EBlockType::SmoothStoneSlab
			&& Property(LowPos + Up, TEXT("type")) == TEXT("top"),
			FString::Printf(TEXT("ista ploca na donju plocu: %s (double); celija iznad i dalje %s"),
				*Property(LowPos, TEXT("type")), *Property(LowPos + Up, TEXT("type"))));

		// Klik na donju stranicu gornje ploce -> dvostruka
		const FIntVector Hanging = Base + FIntVector(8, 3, 2);
		Build(Hanging + Up, EBlockType::Stone);
		const FVector Underside = GridToWorld(Hanging.X, Hanging.Y, Hanging.Z + 1) + FVector(0.f, 0.f, -BlockSize * 0.5f);
		PlaceItemAt(Hanging, Slab, FIntVector(0, 0, -1), FVector(0.f, 0.f, 1.f), &Underside);
		Built.Add(Hanging);
		const FString HangingType = Property(Hanging, TEXT("type"));
		const FVector UndersideOfSlab = GridToWorld(Hanging.X, Hanging.Y, Hanging.Z);
		const bool bMergedTop = PlaceItemAt(Hanging + FIntVector(0, 0, -1), Slab, FIntVector(0, 0, -1), FVector(0.f, 0.f, 1.f), &UndersideOfSlab);
		Check(HangingType == TEXT("top") && bMergedTop && Property(Hanging, TEXT("type")) == TEXT("double")
			&& GetBlockTypeAt(Hanging + FIntVector(0, 0, -1)) == EBlockType::Air,
			FString::Printf(TEXT("ploca na donju stranicu bloka: %s (top); ista ploca odozdo: %s (double), celija ispod %s"),
				*HangingType, *Property(Hanging, TEXT("type")),
				GetBlockTypeAt(Hanging + FIntVector(0, 0, -1)) == EBlockType::Air ? TEXT("prazna") : TEXT("ZAUZETA")));

		// Klik na dvostruku plocu postavlja novu u susjednu celiju
		const FVector TopOfDouble = GridToWorld(Hanging.X, Hanging.Y, Hanging.Z) + FVector(-BlockSize * 0.5f, 0.f, -Quarter);
		const bool bBeside = PlaceItemAt(Hanging + West, Slab, West, Look, &TopOfDouble);
		Built.Add(Hanging + West);
		Check(bBeside && Property(Hanging, TEXT("type")) == TEXT("double") && Property(Hanging + West, TEXT("type")) == TEXT("bottom"),
			FString::Printf(TEXT("klik na dvostruku plocu: ona ostaje %s, nova u susjednoj celiji je %s (bottom)"),
				*Property(Hanging, TEXT("type")), *Property(Hanging + West, TEXT("type"))));
	}

	for (int32 Index = Built.Num() - 1; Index >= 0; Index--)
	{
		DestroyBlockAt(Built[Index], /*bDropItems=*/false);
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[USE] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
