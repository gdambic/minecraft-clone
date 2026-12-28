// Ljestve i penjanje (Docs/PLAN_AllBlocks.md, korak 4e): voxel.climbtest. Pravila penjanja su u
// UVoxelCharacterMovement i AFirstPersonCharacter::UpdateClimbing (LivingEntity.onClimbable,
// handleOnClimbable, travel). Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "BlockLightReceiverComponent.h"
#include "VoxelCharacterMovement.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.climbtest - provjeri ljestve i penjanje ([CLIMB] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelClimbTestCmd(
	TEXT("voxel.climbtest"),
	TEXT("Provjeri ljestve: postavljanje uz zid, penjanje, spustanje, Shift i otpadanje bez zida."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunClimbTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

FIntVector AVoxelWorld::WorldToGridPublic(const FVector& WorldPosition) const
{
	return WorldToGrid(WorldPosition);
}

bool AVoxelWorld::IsClimbableAtWorld(const FVector& WorldPosition, FIntVector* OutFacing) const
{
	return IsClimbableAt(WorldToGrid(WorldPosition), OutFacing);
}

float AVoxelWorld::RunClimbTest()
{
	// Pricekaj da chunkovi oko igraca dobiju koliziju i da igrac stane na tlo
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &AVoxelWorld::StartClimbTest), 4.0f, false);
	return 11.0f;
}

void AVoxelWorld::StartClimbTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry || !Cast<UVoxelCharacterMovement>(Player->GetCharacterMovement()))
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[CLIMB] test: nema igraca"));
		return;
	}

	struct FResult
	{
		int32 Failures = 0;
		float UpSpeed = 0.f;
		bool bClimbingUp = false;
		float DownSpeed = 0.f;
		float SneakSpeed = 1.f;
		bool bLanded = false;
	};
	TSharedRef<FResult> R = MakeShared<FResult>();
	const auto Check = [R](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[CLIMB] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		R->Failures += bOk ? 0 : 1;
	};

	// Stup ljestava visok 6 blokova istocno od igraca, uz kameni zid jos jedan blok istocnije
	const FIntVector Feet = WorldToGrid(Player->GetActorLocation() - FVector(0.f, 0.f, Player->GetDefaultHalfHeight() - 5.f));
	const FIntVector LadderBase = Feet + FIntVector(1, 0, 0);
	const FIntVector East(1, 0, 0), Up(0, 0, 1);
	const FVector LookEast(1.0, 0.0, 0.0);
	for (int32 Z = 0; Z < 7; Z++)
	{
		SetBlockType(LadderBase.X, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
		SetBlockType(Feet.X, Feet.Y, Feet.Z + Z, EBlockType::Air);
		PlaceBlockAt(LadderBase + East + Up * Z, EBlockType::Stone);
	}

	// 1. Postavljanje: uz zid ljestve gledaju od njega; u zraku bez zida se ne mogu postaviti
	const bool bAir = PlaceItemAt(LadderBase + Up * 8 + East * 3, EItemType::Ladder, Up, LookEast);
	for (int32 Z = 0; Z < 6; Z++)
	{
		PlaceItemAt(LadderBase + Up * Z, EItemType::Ladder, East * -1, LookEast);
	}
	const FBlockDefinition* LadderDef = Registry->GetBlockDefinition(EBlockType::Ladder);
	const FString Facing = LadderDef ? LadderDef->GetStatePropertyValue(GetBlockStateAt(LadderBase), TEXT("facing")) : FString();
	int32 Placed = 0;
	for (int32 Z = 0; Z < 6; Z++)
	{
		Placed += GetBlockTypeAt(LadderBase + Up * Z) == EBlockType::Ladder ? 1 : 0;
	}
	FIntVector ClimbFacing;
	const bool bClimbable = IsClimbableAt(LadderBase, &ClimbFacing);
	Check(!bAir && Placed == 6 && Facing == TEXT("west") && bClimbable && ClimbFacing == FIntVector(-1, 0, 0),
		FString::Printf(TEXT("postavljanje: u zraku %s, uz zid %d od 6, facing %s (west), penjalica %s"),
			bAir ? TEXT("POSTAVLJENE") : TEXT("nisu"), Placed, *Facing, bClimbable ? TEXT("da") : TEXT("NE")));

	// Igrac u donjoj celiji ljestava, gleda u zid
	Player->SetActorLocation(GridToWorld(LadderBase.X, LadderBase.Y, LadderBase.Z) + FVector(0.f, 0.f, Player->GetDefaultHalfHeight() - BlockSize * 0.5f + 2.f));
	if (AController* Controller = Player->GetController())
	{
		Controller->SetControlRotation(FRotator::ZeroRotator);
	}

	TWeakObjectPtr<AFirstPersonCharacter> WeakPlayer = Player;
	const auto Schedule = [this](float Delay, TFunction<void()> Fn)
	{
		FTimerHandle Handle;
		GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(MoveTemp(Fn)), Delay, false);
	};
	const auto Movement = [WeakPlayer]() { return WeakPlayer.IsValid() ? Cast<UVoxelCharacterMovement>(WeakPlayer->GetCharacterMovement()) : nullptr; };

	// 2. Guranje u zid: dizanje 235 UU/s; pustanje: pad do 300 UU/s; Shift: stoji
	Schedule(0.3f, [WeakPlayer]() { if (WeakPlayer.IsValid()) { WeakPlayer->SetMoveInputForTest(FVector2D(0.f, 1.f)); } });
	Schedule(1.5f, [WeakPlayer, R, Movement]()
	{
		if (WeakPlayer.IsValid() && Movement())
		{
			R->UpSpeed = WeakPlayer->GetVelocity().Z;
			R->bClimbingUp = Movement()->IsClimbing();
		}
	});
	Schedule(2.0f, [WeakPlayer]() { if (WeakPlayer.IsValid()) { WeakPlayer->SetMoveInputForTest(FVector2D::ZeroVector); } });
	Schedule(2.8f, [WeakPlayer, R]() { if (WeakPlayer.IsValid()) { R->DownSpeed = WeakPlayer->GetVelocity().Z; } });
	Schedule(2.85f, [WeakPlayer]() { if (WeakPlayer.IsValid()) { WeakPlayer->SetDescendInputForTest(true); } });
	Schedule(3.3f, [WeakPlayer, R]() { if (WeakPlayer.IsValid()) { R->SneakSpeed = WeakPlayer->GetVelocity().Z; } });
	Schedule(3.35f, [WeakPlayer]() { if (WeakPlayer.IsValid()) { WeakPlayer->SetDescendInputForTest(false); } });
	Schedule(6.0f, [this, WeakPlayer, R, Movement, Check, LadderBase, East, Up]()
	{
		if (WeakPlayer.IsValid() && Movement())
		{
			R->bLanded = Movement()->IsMovingOnGround() && !Movement()->IsClimbing();
		}
		Check(R->bClimbingUp && FMath::IsNearlyEqual(R->UpSpeed, 235.2f, 2.f),
			FString::Printf(TEXT("guranje u zid: penje se %s, brzina %.1f UU/s (235.2)"), R->bClimbingUp ? TEXT("da") : TEXT("NE"), R->UpSpeed));
		Check(FMath::IsNearlyEqual(R->DownSpeed, -300.f, 2.f), FString::Printf(TEXT("bez unosa: spusta se %.1f UU/s (-300)"), R->DownSpeed));
		Check(FMath::Abs(R->SneakSpeed) < 1.f, FString::Printf(TEXT("Shift: %.1f UU/s (0)"), R->SneakSpeed));
		Check(R->bLanded, FString::Printf(TEXT("na dnu hoda po tlu: %s"), R->bLanded ? TEXT("da") : TEXT("NE")));

		// 3. Bez zida ljestve otpadnu i ispadnu
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		DestroyBlockAt(LadderBase + East + Up * 5, false);
		int32 Dropped = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Dropped += It->ItemType == EItemType::Ladder ? 1 : 0;
				It->Destroy();
			}
		}
		Check(GetBlockTypeAt(LadderBase + Up * 5) == EBlockType::Air && Dropped == 1,
			FString::Printf(TEXT("bez zida: ljestve %s, ispalo %d (1)"),
				GetBlockTypeAt(LadderBase + Up * 5) == EBlockType::Air ? TEXT("otpale") : TEXT("OSTALE"), Dropped));

		for (int32 Z = 0; Z < 7; Z++)
		{
			SetBlockType(LadderBase.X, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
			SetBlockType(LadderBase.X + 1, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
		}
		UE_LOG(LogVoxelBlocks, Log, TEXT("[CLIMB] test GOTOVO: neuspjelih provjera %d -> %s"), R->Failures, R->Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	});
}

/**
 * voxel.lightwatch - baklja uz igraca koji miruje; 3 s biljezi svjetlinu koju komponenta svjetla
 * upisuje igracu i razinu svjetla celije kamere ([LIGHTWATCH] u logu). Headless run se sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelLightWatchCmd(
	TEXT("voxel.lightwatch"),
	TEXT("Baklja uz igraca koji miruje: biljezi promjene svjetla koje dobiva predmet u ruci."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				TWeakObjectPtr<AVoxelWorld> Weak = *It;
				FTimerHandle StartHandle;
				World->GetTimerManager().SetTimer(StartHandle, FTimerDelegate::CreateLambda([Weak, World]()
				{
					AVoxelWorld* Voxel = Weak.Get();
					AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
					UBlockLightReceiverComponent* Receiver = Player ? Player->FindComponentByClass<UBlockLightReceiverComponent>() : nullptr;
					if (!Voxel || !Receiver)
					{
						UE_LOG(LogVoxelBlocks, Warning, TEXT("[LIGHTWATCH] nema igraca ili komponente svjetla"));
						return;
					}
					// Baklja na tlu dva bloka ispred igraca
					const FVector Eye = Player->GetPawnViewLocation();
					const FIntVector Feet = Voxel->WorldToGridPublic(Player->GetActorLocation() - FVector(0, 0, Player->GetDefaultHalfHeight() - 5.f));
					const FIntVector TorchPos = Feet + FIntVector(2, 0, 0);
					Voxel->PlaceBlockAt(TorchPos, EBlockType::Torch);
					UE_LOG(LogVoxelBlocks, Log, TEXT("[LIGHTWATCH] baklja na %s: %s; kamera na %s"), *TorchPos.ToString(),
						Voxel->GetBlockTypeAt(TorchPos) == EBlockType::Torch ? TEXT("postavljena") : TEXT("NIJE"), *Eye.ToCompactString());

					TSharedRef<FString> Last = MakeShared<FString>();
					TSharedRef<int32> Changes = MakeShared<int32>(0);
					for (int32 i = 1; i <= 60; i++)
					{
						FTimerHandle Handle;
						World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([Weak, Player, Receiver, Last, Changes, i]()
						{
							AVoxelWorld* Voxel = Weak.Get();
							if (!Voxel || !IsValid(Receiver))
							{
								return;
							}
							const FVector Probe = Player->GetPawnViewLocation();
							const FString Now = FString::Printf(TEXT("svjetlina %.3f, kamera %s"), Receiver->GetBrightness(), *Probe.ToCompactString());
							if (*Last != Now)
							{
								(*Changes)++;
								UE_LOG(LogVoxelBlocks, Log, TEXT("[LIGHTWATCH] t=%.2f %s"), i * 0.05f, *Now);
								*Last = Now;
							}
							if (i == 60)
							{
								UE_LOG(LogVoxelBlocks, Log, TEXT("[LIGHTWATCH] GOTOVO: promjena u 3 s %d"), *Changes);
							}
						}), i * 0.05f, false);
					}
				}), 4.0f, false);
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), 9.0f, false);
				}
				break;
			}
		}));
