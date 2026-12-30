// Ljestve i penjanje (Docs/PLAN_AllBlocks.md, korak 4e). Pravila penjanja su u
// UVoxelCharacterMovement (nacin kretanja Climbing, UpdateClimbing; LivingEntity.onClimbable,
// handleOnClimbable, travel); test je u Tests/ClimbTest.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "VoxelWorldSubsystem.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "BlockLightReceiverComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

FIntVector AVoxelWorld::WorldToGridPublic(const FVector& WorldPosition) const
{
	return WorldToGrid(WorldPosition);
}

bool AVoxelWorld::IsClimbableAtWorld(const FVector& WorldPosition, FIntVector* OutFacing) const
{
	return IsClimbableAt(WorldToGrid(WorldPosition), OutFacing);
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
			if (AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World))
			{
				TWeakObjectPtr<AVoxelWorld> Weak = VoxelWorld;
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
			}
		}));
