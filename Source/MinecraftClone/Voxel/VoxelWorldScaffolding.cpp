// Skela (Docs/PLAN_AllBlocks.md, dio 4e2): udaljenost do oslonca, tick, pad i pod koji skela daje liku,
// prepisano iz bytecodea ScaffoldingBlock, ScaffoldingBlockItem i LivingEntity.handleOnClimbable; i
// voxel.scaffoldtest. Pod pod nogama primjenjuje UVoxelCharacterMovement. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FallingBlock.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelCharacterMovement.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ScaffoldingBlock: udaljenost 7 znaci bez oslonca */
	constexpr int32 GMaxScaffoldingDistance = 7;
}

int32 AVoxelWorld::GetScaffoldingDistance(const FIntVector& Pos) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const auto DistanceOf = [this, Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(At)) : nullptr;
		return Def ? FCString::Atoi(*Def->GetStatePropertyValue(GetBlockStateAt(At), TEXT("distance"))) : GMaxScaffoldingDistance;
	};

	// Skela ispod daje svoju udaljenost; puna gornja stranica bloka ispod daje 0
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	int32 Distance = GMaxScaffoldingDistance;
	if (BehaviorByType[(uint16)GetBlockTypeAt(Below)] == EBlockBehavior::Scaffolding)
	{
		Distance = DistanceOf(Below);
	}
	else if (IsFaceSturdy(Below, FIntVector(0, 0, 1)))
	{
		return 0;
	}

	// Vodoravni susjedi redom (Direction.Plane.HORIZONTAL): susjedna skela + 1; 1 je najmanje sto moze biti
	static const FIntVector Horizontal[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
	for (const FIntVector& Direction : Horizontal)
	{
		const FIntVector Neighbor = Pos + Direction;
		if (BehaviorByType[(uint16)GetBlockTypeAt(Neighbor)] != EBlockBehavior::Scaffolding)
		{
			continue;
		}
		Distance = FMath::Min(Distance, DistanceOf(Neighbor) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

bool AVoxelWorld::IsScaffoldingBottom(const FIntVector& Pos, int32 Distance) const
{
	// ScaffoldingBlock.isBottom: distance > 0 i blok ispod nije skela
	return Distance > 0 && BehaviorByType[(uint16)GetBlockTypeAt(Pos + FIntVector(0, 0, -1))] != EBlockBehavior::Scaffolding;
}

void AVoxelWorld::TickScaffolding(const FIntVector& Pos, uint16 State)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	// ScaffoldingBlock.tick: nova udaljenost i bottom. Na 7 skela koja je vec bila na 7 postane blok
	// koji pada (FallingBlockEntity.fall), a ostala se razbije s plijenom (destroyBlock(pos, true))
	const int32 Distance = GetScaffoldingDistance(Pos);
	uint16 NewState = Def->WithStatePropertyValue(State, TEXT("distance"), FString::FromInt(Distance));
	NewState = Def->WithStatePropertyValue(NewState, TEXT("bottom"), IsScaffoldingBottom(Pos, Distance) ? TEXT("true") : TEXT("false"));
	if (Distance == GMaxScaffoldingDistance)
	{
		if (FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("distance"))) == GMaxScaffoldingDistance)
		{
			SetBlockStateAt(Pos, NewState);
			StartFalling(Pos);
		}
		else
		{
			DestroyBlockAt(Pos, /*bDropItems=*/true);
		}
		return;
	}
	if (NewState != State)
	{
		// setBlock s obavijesti susjedima: njihov updateShape im zakaze tick
		SetBlockStateAt(Pos, NewState);
		NotifyNeighborsChanged(Pos);
	}
}

float AVoxelWorld::FindScaffoldingFloorZ(const FVector& Feet, float Radius, bool bDescending, float MinZ) const
{
	// EntityCollisionContext.isAbove(oblik, pos): stopala vise od vrha oblika - 1e-5 bloka.
	// ScaffoldingBlock.getCollisionShape: iznad pune celije i bez spustanja - vrh skele (STABLE_SHAPE,
	// lik ga dotice samo odozgo); inace, za skelu s distance != 0 i bottom i stopala iznad dna
	// celije - donja ploca od 2 piksela (UNSTABLE_SHAPE_BOTTOM); inace nista.
	const float Tolerance = 0.1f;
	const float Half = BlockSize * 0.5f;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FIntVector Min = WorldToGrid(FVector(Feet.X - Radius + 0.01f, Feet.Y - Radius + 0.01f, MinZ));
	const FIntVector Max = WorldToGrid(FVector(Feet.X + Radius - 0.01f, Feet.Y + Radius - 0.01f, Feet.Z));
	float Best = -MAX_flt;
	for (int32 Z = Min.Z; Z <= Max.Z; Z++)
	{
		for (int32 Y = Min.Y; Y <= Max.Y; Y++)
		{
			for (int32 X = Min.X; X <= Max.X; X++)
			{
				const FIntVector Cell(X, Y, Z);
				const EBlockType Type = GetBlockTypeAt(Cell);
				if (BehaviorByType[(uint16)Type] != EBlockBehavior::Scaffolding)
				{
					continue;
				}
				const float Bottom = (float)const_cast<AVoxelWorld*>(this)->GridToWorld(X, Y, Z).Z - Half;
				const float Top = Bottom + BlockSize;
				if (!bDescending && Feet.Z > Top - Tolerance && Top >= MinZ)
				{
					Best = FMath::Max(Best, Top);
					continue;
				}
				const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
				const uint16 State = GetBlockStateAt(Cell);
				const float Plate = Bottom + BlockSize * 2.f / 16.f;
				if (Def && Def->GetStatePropertyValue(State, TEXT("distance")) != TEXT("0") && Def->GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true")
					&& Feet.Z > Bottom - Tolerance && Feet.Z > Plate - Tolerance && Plate >= MinZ)
				{
					Best = FMath::Max(Best, Plate);
				}
			}
		}
	}
	return Best;
}

/**
 * voxel.scaffoldtest - provjeri skelu ([SCAFFOLD] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelScaffoldTestCmd(
	TEXT("voxel.scaffoldtest"),
	TEXT("Provjeri skelu: udaljenost, postavljanje skelom na skelu, lom bez oslonca, pad i pod pod nogama."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunScaffoldTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunScaffoldTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SCAFFOLD] test: nema igraca ili registryja"));
		return 0.f;
	}

	TSharedRef<int32> Failures = MakeShared<int32>(0);
	const auto Check = [Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SCAFFOLD] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		*Failures += bOk ? 0 : 1;
	};
	const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::Scaffolding);
	const auto Describe = [this, Def](const FIntVector& Pos)
	{
		if (GetBlockTypeAt(Pos) != EBlockType::Scaffolding || !Def)
		{
			return FString(TEXT("nema"));
		}
		return FString::Printf(TEXT("%s%s"), *Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance")),
			Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("bottom")) == TEXT("true") ? TEXT("b") : TEXT(""));
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0);
	const FVector LookEast(0.95, 0.05, -0.3);
	PlaceBlockAt(Base, EBlockType::Stone);

	// 1. Postavljanje: na kamenu 0; skelom na skelu (klik sa strane) toranj raste prema gore; klik na vrh
	//    produzuje vodoravno u smjeru pogleda (udaljenost raste za 1, bottom bez skele ispod). Sedmi
	//    korak jos postavi skelu s udaljenoscu 7 (u Minecraftu ona u sljedecem ticku padne), osmi nista
	PlaceItemAt(Base + Up, EItemType::Scaffolding, Up, LookEast);
	PlaceItemAt(Base + Up + East, EItemType::Scaffolding, East, LookEast);
	PlaceItemAt(Base + Up + East, EItemType::Scaffolding, East, LookEast);
	const FIntVector Top = Base + Up * 3;
	TArray<FString> Row;
	for (int32 Index = 0; Index < 8; Index++)
	{
		PlaceItemAt(Top + Up, EItemType::Scaffolding, Up, LookEast);
	}
	for (int32 Index = 0; Index <= 7; Index++)
	{
		Row.Add(Describe(Top + East * Index));
	}
	Row.Add(Describe(Top + East * 8));
	const FString Tower = Describe(Base + Up) + TEXT(" ") + Describe(Base + Up * 2) + TEXT(" ") + Describe(Base + Up * 3);
	Check(Tower == TEXT("0 0 0") && FString::Join(Row, TEXT(" ")) == TEXT("0 1b 2b 3b 4b 5b 6b 7b nema"),
		FString::Printf(TEXT("postavljanje: toranj %s (0 0 0), vodoravno od vrha %s (0 1b 2b 3b 4b 5b 6b 7b nema)"),
			*Tower, *FString::Join(Row, TEXT(" "))));
	// Skela na 7 bi u sljedecem ticku pala; makne se da pad ne smeta ostatku testa
	DestroyBlockAt(Top + East * 7, false);

	// 2. Pod pod nogama: na vrhu tornja stoji, uz Shift propada; unutar tornja stoji na vrhu skele
	//    ispod; u skeli bez oslonca (bottom) i uz Shift donja ploca
	{
		const FVector TopCenter = GridToWorld(Top.X, Top.Y, Top.Z);
		const float TopZ = (float)TopCenter.Z + BlockSize * 0.5f;
		const float BottomZ = (float)TopCenter.Z - BlockSize * 0.5f;
		const FVector OnTop(TopCenter.X, TopCenter.Y, TopZ + 2.f);
		const float Stand = FindScaffoldingFloorZ(OnTop, 30.f, false, TopZ - 10.f);
		const float Sneak = FindScaffoldingFloorZ(OnTop, 30.f, true, TopZ - 10.f);
		const float Inside = FindScaffoldingFloorZ(FVector(TopCenter.X, TopCenter.Y, BottomZ + 40.f), 30.f, false, BottomZ - 10.f);
		const FVector Arm = GridToWorld(Top.X + 3, Top.Y, Top.Z);
		const float Plate = FindScaffoldingFloorZ(FVector(Arm.X, Arm.Y, BottomZ + 20.f), 30.f, true, BottomZ - 10.f);
		Check(FMath::IsNearlyEqual(Stand, TopZ) && Sneak < -1e30f && FMath::IsNearlyEqual(Inside, BottomZ) && FMath::IsNearlyEqual(Plate, BottomZ + BlockSize / 8.f),
			FString::Printf(TEXT("pod: na vrhu %.1f (%.1f), uz Shift %s, unutar tornja %.1f (%.1f), u skeli bez oslonca ploca %.1f (%.1f)"),
				Stand, TopZ, Sneak < -1e30f ? TEXT("nema") : TEXT("IMA"), Inside, BottomZ, Plate, BottomZ + BlockSize / 8.f));
	}

	// 3. Klik skelom na skelu uz Shift ide u smjeru kliknute stranice (sa strane tornja vodoravno)
	{
		const FIntVector Side = Base + Up * 2;
		PlaceItemAt(Side + FIntVector(0, 1, 0), EItemType::Scaffolding, FIntVector(0, 1, 0), FVector(0.05, 0.95, -0.3), nullptr, true);
		Check(Describe(Side + FIntVector(0, 1, 0)) == TEXT("1b"),
			FString::Printf(TEXT("uz Shift sa strane: %s (1b)"), *Describe(Side + FIntVector(0, 1, 0))));
	}

	// 4. Lom oslonca: kad nestane kamena, toranj (0) postane bez oslonca. Skela koja nije bila na 7 se
	//    razbije i ispusti skelu, tick po tick odozdo prema gore i dalje vodoravno
	DestroyBlockAt(Base, false);
	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, Check, Failures, Base, Top, Up, East]()
	{
		AVoxelWorld* World = WeakThis.Get();
		if (!World)
		{
			return;
		}
		int32 Left = 0;
		for (int32 Index = 0; Index <= 7; Index++)
		{
			Left += World->GetBlockTypeAt(Top + East * Index) == EBlockType::Scaffolding ? 1 : 0;
		}
		for (int32 Index = 1; Index <= 3; Index++)
		{
			Left += World->GetBlockTypeAt(Base + Up * Index) == EBlockType::Scaffolding ? 1 : 0;
		}
		int32 Drops = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (It->ItemType == EItemType::Scaffolding)
			{
				Drops++;
				It->Destroy();
			}
		}
		int32 Falling = 0;
		for (TActorIterator<AFallingBlock> It(World->GetWorld()); It; ++It)
		{
			Falling++;
		}
		Check(Left == 0 && Drops == 10 && Falling == 0,
			FString::Printf(TEXT("bez oslonca nakon 2 s: skela ostalo %d (0), ispalo %d (10), blokova koji padaju %d (0)"), Left, Drops, Falling));

		// 5. Skela koja je vec na 7 (npr. postavljena u nacrtu bez oslonca) pada kao blok
		const FIntVector Lone = Base + FIntVector(0, 4, 4);
		World->SetBlockType(Lone.X, Lone.Y, Lone.Z, EBlockType::Scaffolding);
		World->ScheduleBlockTick(Lone, 1);
		FTimerHandle Later;
		World->GetWorldTimerManager().SetTimer(Later, FTimerDelegate::CreateLambda([WeakThis, Check, Failures, Lone]()
		{
			AVoxelWorld* World = WeakThis.Get();
			if (!World)
			{
				return;
			}
			int32 FallingNow = 0;
			for (TActorIterator<AFallingBlock> It(World->GetWorld()); It; ++It)
			{
				FallingNow += It->GetBlockType() == EBlockType::Scaffolding ? 1 : 0;
			}
			Check(World->GetBlockTypeAt(Lone) != EBlockType::Scaffolding && FallingNow == 1,
				FString::Printf(TEXT("skela na 7: mjesto %s, padajucih skela %d (1)"),
					World->GetBlockTypeAt(Lone) == EBlockType::Scaffolding ? TEXT("ZAUZETO") : TEXT("prazno"), FallingNow));
			World->RunScaffoldMovementTest(Check, Failures);
		}), 0.5f, false);
	}), 2.0f, false);
	return 6.0f;
}

void AVoxelWorld::RunScaffoldMovementTest(TFunction<void(bool, const FString&)> Check, TSharedRef<int32> Failures)
{
	// 6. Kretanje: igrac spusten iznad tornja od cetiri skele stoji na vrhu; uz Shift propadne u skelu
	//    i spusta se kroz nju (Shift u skeli ne drzi, za razliku od ljestava) brzinom penjalice 300 UU/s
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Scaffolding) : nullptr;
	if (!Player || !Def)
	{
		Check(false, TEXT("kretanje: nema igraca ili skele"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SCAFFOLD] test GOTOVO: neuspjelih provjera %d -> FAIL"), *Failures);
		return;
	}
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y + 6, FMath::Min(PlayerGrid.Z + 20, WorldMaxZ - 12));
	PlaceBlockAt(Base, EBlockType::Stone);
	uint16 Stable = Def->WithStatePropertyValue(0, TEXT("distance"), TEXT("0"));
	Stable = Def->WithStatePropertyValue(Stable, TEXT("bottom"), TEXT("false"));
	for (int32 Z = 1; Z <= 4; Z++)
	{
		PlaceBlockAt(Base + FIntVector(0, 0, Z), EBlockType::Scaffolding, Stable);
	}
	const FVector TopCenter = GridToWorld(Base.X, Base.Y, Base.Z + 4);
	const float TopZ = (float)TopCenter.Z + BlockSize * 0.5f;
	const float HalfHeight = Player->GetDefaultHalfHeight();
	Player->SetActorLocation(FVector(TopCenter.X, TopCenter.Y, TopZ + HalfHeight + 30.f), false, nullptr, ETeleportType::TeleportPhysics);
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);

	TWeakObjectPtr<AFirstPersonCharacter> WeakPlayer = Player;
	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	TSharedRef<float> StandFeet = MakeShared<float>(0.f);
	TSharedRef<bool> bStandGround = MakeShared<bool>(false);
	FTimerHandle StandHandle;
	GetWorldTimerManager().SetTimer(StandHandle, FTimerDelegate::CreateLambda([WeakPlayer, StandFeet, bStandGround, HalfHeight]()
	{
		if (WeakPlayer.IsValid())
		{
			*StandFeet = (float)WeakPlayer->GetActorLocation().Z - HalfHeight;
			*bStandGround = WeakPlayer->GetCharacterMovement()->IsMovingOnGround();
			WeakPlayer->SetDescendInputForTest(true);
		}
	}), 1.0f, false);
	FTimerHandle SinkHandle;
	GetWorldTimerManager().SetTimer(SinkHandle, FTimerDelegate::CreateLambda([WeakPlayer, WeakThis, Check, Failures, StandFeet, bStandGround, TopZ, HalfHeight]()
	{
		if (!WeakPlayer.IsValid())
		{
			return;
		}
		const float Feet = (float)WeakPlayer->GetActorLocation().Z - HalfHeight;
		const float SpeedZ = (float)WeakPlayer->GetVelocity().Z;
		const UVoxelCharacterMovement* Move = Cast<UVoxelCharacterMovement>(WeakPlayer->GetCharacterMovement());
		const bool bClimbing = Move && Move->IsClimbing();
		WeakPlayer->SetDescendInputForTest(false);
		Check(*bStandGround && FMath::Abs(*StandFeet - TopZ) < 5.f,
			FString::Printf(TEXT("kretanje: na vrhu tornja stopala %.1f (vrh %.1f), na tlu %s"), *StandFeet, TopZ, *bStandGround ? TEXT("da") : TEXT("NE")));
		Check(Feet < TopZ - 20.f && bClimbing && FMath::IsNearlyEqual(SpeedZ, -300.f, 5.f),
			FString::Printf(TEXT("kretanje: uz Shift stopala %.1f (ispod %.1f), penjalica %s, brzina %.1f UU/s (-300)"),
				Feet, TopZ - 20.f, bClimbing ? TEXT("da") : TEXT("NE"), SpeedZ));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SCAFFOLD] test GOTOVO: neuspjelih provjera %d -> %s"), *Failures, *Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	}), 1.8f, false);
}
