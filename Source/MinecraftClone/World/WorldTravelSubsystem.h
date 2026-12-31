// Putovanje medu svjetovima (Docs/PLAN_Stargate.md): svaki svijet je zasebna mapa, pa promjena mape unisti stari
// AVoxelWorld i lika. Subsystem zivi u GameInstanceu, prenese inventar igraca u novi svijet i cuva izmjene starog
// svijeta (izmijenjene chunkove i sadrzaj blokova), da ih svijet dobije natrag kad se igrac jednom vrati.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "BlockEntity.h"
#include "ItemStack.h"
#include "VoxelChunk.h"
#include "WorldTravelSubsystem.generated.h"

class AVoxelWorld;

/** Izmjene svijeta koji je igrac napustio: podaci izmijenjenih chunkova i sadrzaj blokova */
struct FTravelWorldState
{
	TMap<FIntPoint, FRetainedChunkData> Chunks;
	TMap<FIntVector, TUniquePtr<FBlockEntity>> BlockEntities;
};

UCLASS()
class MINECRAFTCLONE_API UWorldTravelSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	static UWorldTravelSubsystem* Get(const UObject* WorldContext);

	/**
	 * Otvori svijet Destination: ime JSON-a svijeta iz Content/Data/Worlds (mapa je njegov "map") ili put mape
	 * (/Game/...). Prije promjene mape spremi inventar igraca i izmjene trenutnog svijeta i zatamni ekran.
	 * false = nepoznato odrediste ili putovanje vec traje. bByStargate = igrac je prosao kroz vrata, pa se u novom
	 * svijetu pojavljuje ispred dolaznih vrata.
	 */
	bool Travel(const UObject* WorldContext, const FString& Destination, bool bByStargate = false);

	/** Mapa svijeta Destination (ime JSON-a ili put mape); prazno ako je nema */
	static FString ResolveMap(const FString& Destination);

	/** Izmjene svijeta s kljucem Key (AVoxelWorld::GetTravelKey) ako ih ima; podaci prelaze pozivatelju */
	bool TakeWorldState(const FString& Key, FTravelWorldState& Out);

	/** Inventar prenesen iz prethodnog svijeta; false = igrac nije putovao (pocetni inventar) */
	bool TakeCarriedInventory(TArray<FInventorySlot>& OutSlots, int32& OutSelectedIndex);

	/** Je li igrac dosao kroz vrata Stargatea (jednom, na pocetku novog svijeta) */
	bool TakeArrivalByStargate();

	/** Svijet je gotov s bootstrapom (kraj AVoxelWorld::BeginPlay); testovi putovanja nastavljaju ovdje */
	TMulticastDelegate<void(AVoxelWorld*)> OnWorldEntered;

	/** Je li putovanje u tijeku (ekran se zatamnjuje, mapa jos nije otvorena) */
	bool IsTraveling() const { return !PendingMap.IsEmpty(); }

	/** Koliko je svjetova sa sacuvanim izmjenama (test) */
	int32 NumSavedWorlds() const { return SavedWorlds.Num(); }

	/** Trajanje zatamnjenja prije promjene mape, u sekundama */
	static constexpr float FadeSeconds = 0.5f;

private:
	void OpenPendingMap();

	TMap<FString, FTravelWorldState> SavedWorlds;

	TArray<FInventorySlot> CarriedSlots;
	int32 CarriedSelectedIndex = 0;
	bool bHasCarriedInventory = false;
	bool bArrivingByStargate = false;

	FString PendingMap;
	TWeakObjectPtr<UWorld> PendingFromWorld;
};
