#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "FirstPersonCharacter.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelWorld.h"
#include "VoxelWorldSubsystem.h"

FVoxelTest::FVoxelTest(const TCHAR* InTag, const FLogCategoryBase& InCategory)
	: Tag(InTag)
	, Category(InCategory)
{
}

void FVoxelTest::RunCommand(const TSharedRef<FVoxelTest>& Test, const TArray<FString>& Args, UWorld* World, float QuitDelay)
{
	AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World);
	if (!VoxelWorld)
	{
		return;
	}
	Test->VoxelWorld = VoxelWorld;
	Test->Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	Test->Registry = VoxelWorld->GetRegistry();
	const float Duration = Test->Run(Args);
	if (!GIsEditor)
	{
		FTimerHandle QuitHandle;
		World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
			[]() { FPlatformMisc::RequestExit(false); }), Duration + QuitDelay, false);
	}
}

void FVoxelTest::Check(bool bOk, const FString& What)
{
	UE_LOG_REF(Category, Log, TEXT("%s %s -> %s"), Tag, *What, bOk ? TEXT("OK") : TEXT("FAIL"));
	Failures += bOk ? 0 : 1;
}

void FVoxelTest::Log(const FString& Text) const
{
	UE_LOG_REF(Category, Log, TEXT("%s %s"), Tag, *Text);
}

void FVoxelTest::Warn(const FString& Text) const
{
	UE_LOG_REF(Category, Warning, TEXT("%s %s"), Tag, *Text);
}

void FVoxelTest::Finish() const
{
	UE_LOG_REF(Category, Log, TEXT("%s test GOTOVO: neuspjelih provjera %d -> %s"), Tag, Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
}

void FVoxelTest::Schedule(float Delay, TFunction<void()> Fn)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!World)
	{
		return;
	}
	FTimerHandle Handle;
	World->GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda(
		[Self = AsShared(), Fn = MoveTemp(Fn)]()
		{
			if (Self->VoxelWorld.IsValid())
			{
				Fn();
			}
		}), Delay, false);
}

#endif
