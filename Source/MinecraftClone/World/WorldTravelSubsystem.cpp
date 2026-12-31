#include "WorldTravelSubsystem.h"
#include "Camera/PlayerCameraManager.h"
#include "Dom/JsonObject.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "VoxelWorld.h"
#include "VoxelWorldSubsystem.h"
#include "MinecraftClone.h"

namespace
{
	FAutoConsoleCommandWithWorldAndArgs GTravelCommand(
		TEXT("voxel.travel"),
		TEXT("voxel.travel <svijet|/Game/put/mape>: otvori drugi svijet (JSON iz Content/Data/Worlds ili mapa) s inventarom igraca."),
		FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (Args.Num() < 1)
			{
				UE_LOG(LogVoxelWorld, Warning, TEXT("[TRAVEL] voxel.travel <svijet|/Game/put/mape>"));
				return;
			}
			if (UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World))
			{
				Travel->Travel(World, Args[0]);
			}
		}));
}

UWorldTravelSubsystem* UWorldTravelSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	UGameInstance* GameInstance = World ? World->GetGameInstance() : nullptr;
	return GameInstance ? GameInstance->GetSubsystem<UWorldTravelSubsystem>() : nullptr;
}

FString UWorldTravelSubsystem::ResolveMap(const FString& Destination)
{
	if (Destination.StartsWith(TEXT("/")))
	{
		return FPackageName::DoesPackageExist(Destination) ? Destination : FString();
	}

	const FString FullPath = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Worlds") / (Destination + TEXT(".json"));
	FString JsonString;
	TSharedPtr<FJsonObject> Root;
	FString Map;
	if (!FFileHelper::LoadFileToString(JsonString, *FullPath)
		|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Root) || !Root.IsValid()
		|| !Root->TryGetStringField(TEXT("map"), Map))
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("[TRAVEL] svijet '%s' nema datoteku %s s poljem \"map\""), *Destination, *FullPath);
		return FString();
	}
	if (!FPackageName::DoesPackageExist(Map))
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("[TRAVEL] svijet '%s': mapa %s ne postoji"), *Destination, *Map);
		return FString();
	}
	return Map;
}

bool UWorldTravelSubsystem::Travel(const UObject* WorldContext, const FString& Destination, bool bByStargate)
{
	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World || IsTraveling())
	{
		return false;
	}
	const FString Map = ResolveMap(Destination);
	if (Map.IsEmpty())
	{
		return false;
	}

	// Inventar igraca: lik nestaje s mapom
	bHasCarriedInventory = false;
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(World, 0));
	if (UInventoryComponent* Inventory = Player ? Player->GetInventoryComponent() : nullptr)
	{
		CarriedSlots = Inventory->GetAllSlots();
		CarriedSelectedIndex = Player->SelectedItemIndex;
		bHasCarriedInventory = true;
	}

	// Izmjene svijeta: stari AVoxelWorld nestaje s mapom
	if (AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(World))
	{
		const FString Key = VoxelWorld->GetTravelKey();
		FTravelWorldState& State = SavedWorlds.FindOrAdd(Key);
		State = FTravelWorldState();
		VoxelWorld->ExportTravelState(State);
		UE_LOG(LogVoxelWorld, Warning, TEXT("[TRAVEL] napustam svijet %s: sacuvano %d izmijenjenih chunkova i %d sadrzaja blokova"),
			*Key, State.Chunks.Num(), State.BlockEntities.Num());
	}

	PendingMap = Map;
	PendingFromWorld = World;
	bArrivingByStargate = bByStargate;
	if (APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(World, 0))
	{
		Camera->StartCameraFade(0.f, 1.f, FadeSeconds, FLinearColor::Black, false, true);
	}
	FTimerHandle Handle;
	World->GetTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &UWorldTravelSubsystem::OpenPendingMap),
		FadeSeconds, false);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[TRAVEL] putujem u %s (mapa %s), inventar %s"), *Destination, *Map,
		bHasCarriedInventory ? TEXT("prenesen") : TEXT("nema igraca"));
	return true;
}

void UWorldTravelSubsystem::OpenPendingMap()
{
	UWorld* World = PendingFromWorld.Get();
	const FString Map = PendingMap;
	PendingMap.Reset();
	PendingFromWorld.Reset();
	if (World)
	{
		UGameplayStatics::OpenLevel(World, FName(*Map));
	}
}

bool UWorldTravelSubsystem::TakeWorldState(const FString& Key, FTravelWorldState& Out)
{
	FTravelWorldState* State = SavedWorlds.Find(Key);
	if (!State)
	{
		return false;
	}
	Out = MoveTemp(*State);
	SavedWorlds.Remove(Key);
	return true;
}

bool UWorldTravelSubsystem::TakeArrivalByStargate()
{
	const bool bArriving = bArrivingByStargate;
	bArrivingByStargate = false;
	return bArriving;
}

bool UWorldTravelSubsystem::TakeCarriedInventory(TArray<FInventorySlot>& OutSlots, int32& OutSelectedIndex)
{
	if (!bHasCarriedInventory)
	{
		return false;
	}
	bHasCarriedInventory = false;
	OutSlots = MoveTemp(CarriedSlots);
	OutSelectedIndex = CarriedSelectedIndex;
	CarriedSlots.Reset();
	return true;
}
