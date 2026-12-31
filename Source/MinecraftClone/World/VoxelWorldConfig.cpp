// JSON svijeta i granice konacnog svijeta (Docs/PLAN_Stargate.md): Content/Data/Worlds/<ime>.json zadaje granice,
// seed, parametre generacije (svojstva AVoxelWorld po imenu), datoteke podzemlja i biljaka i nasumicno pojavljivanje;
// na rubu granica stoje nevidljivi zidovi. Uz to izmjene svijeta koje putni subsystem cuva dok je igrac u drugom
// svijetu. Dio AVoxelWorld-a izdvojen u zasebnu datoteku da VoxelWorld.cpp ne raste.

#include "VoxelWorld.h"
#include "Components/BoxComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/CollisionProfile.h"
#include "JsonObjectConverter.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "VoxelChunkMap.h"
#include "WorldTravelSubsystem.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Koliko blokova iznad stropa svijeta zid jos seze (igrac u letu ne smije preletjeti rub) */
	constexpr int32 BoundaryWallBlocksAboveWorld = 4096;

	/** Os bez granice: zid uz drugu os seze ovoliko blokova u oba smjera */
	constexpr int32 UnlimitedAxisHalfBlocks = 1 << 20;

	/** Nasumicno pojavljivanje: najmanje ovoliko blokova od ruba svijeta */
	constexpr int32 RandomSpawnMargin = 8;

	/** Nasumicno pojavljivanje na osi bez granice: stupac unutar +- ovoliko blokova od ishodista */
	constexpr int32 RandomSpawnUnlimitedHalf = 1024;

	/** Nasumicno pojavljivanje: najvise ovoliko pokusaja dok se ne nade kopno */
	constexpr int32 RandomSpawnAttempts = 512;

	/** "x": [min, max] u blokovima, ukljucivo; os koje nema je beskonacna. false = neispravan zapis */
	bool ReadBoundsAxis(const FJsonObject& Bounds, const TCHAR* Axis, bool& bOutLimit, int32& OutMin, int32& OutMax)
	{
		bOutLimit = false;
		if (!Bounds.HasField(Axis))
		{
			return true;
		}
		const TArray<TSharedPtr<FJsonValue>>* Range = nullptr;
		double Min = 0.0;
		double Max = 0.0;
		if (!Bounds.TryGetArrayField(Axis, Range) || Range->Num() != 2
			|| !(*Range)[0]->TryGetNumber(Min) || !(*Range)[1]->TryGetNumber(Max) || Min > Max)
		{
			return false;
		}
		bOutLimit = true;
		OutMin = FMath::RoundToInt32(Min);
		OutMax = FMath::RoundToInt32(Max);
		return true;
	}
}

void AVoxelWorld::ApplyWorldConfig()
{
	FString Name = WorldConfigName;
	FParse::Value(FCommandLine::Get(), TEXT("VoxelWorld="), Name);
	if (Name.IsEmpty())
	{
		return;
	}
	LoadedWorldName = Name;

	const FString FullPath = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Worlds") / (Name + TEXT(".json"));
	FString JsonString;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(JsonString, *FullPath))
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("[BOUNDS] nema datoteke svijeta %s - svijet ostaje beskonacan"), *FullPath);
		return;
	}
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Root) || !Root.IsValid())
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("[BOUNDS] %s nije valjan JSON - svijet ostaje beskonacan"), *FullPath);
		return;
	}

	int32 Seed = 0;
	if (Root->TryGetNumberField(TEXT("seed"), Seed))
	{
		WorldSeed = Seed;
	}

	const TSharedPtr<FJsonObject>* Bounds = nullptr;
	if (Root->TryGetObjectField(TEXT("bounds"), Bounds))
	{
		FWorldBounds Read;
		if (ReadBoundsAxis(**Bounds, TEXT("x"), Read.bLimitX, Read.MinX, Read.MaxX)
			&& ReadBoundsAxis(**Bounds, TEXT("y"), Read.bLimitY, Read.MinY, Read.MaxY))
		{
			WorldBounds = Read;
		}
		else
		{
			UE_LOG(LogVoxelWorld, Error, TEXT("[BOUNDS] %s: \"bounds\" treba \"x\" i/ili \"y\" kao [min, max] - svijet ostaje beskonacan"),
				*FullPath);
		}
	}

	FString Spawn;
	bRandomSpawn = Root->TryGetStringField(TEXT("spawn"), Spawn) && Spawn == TEXT("random");

	Root->TryGetStringField(TEXT("underground"), UndergroundConfigPath);
	Root->TryGetStringField(TEXT("vegetation"), VegetationConfigPath);

	// Parametri generacije su svojstva AVoxelWorld iz Details panela, po imenu; sto JSON ne navede ostaje kako jest
	const TSharedPtr<FJsonObject>* Generation = nullptr;
	if (Root->TryGetObjectField(TEXT("generation"), Generation))
	{
		for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Generation)->Values)
		{
			FProperty* Property = FindFProperty<FProperty>(GetClass(), *Pair.Key);
			if (!Property || !Property->HasAnyPropertyFlags(CPF_Edit))
			{
				UE_LOG(LogVoxelWorld, Error, TEXT("[BOUNDS] %s: \"generation\" ima nepoznato svojstvo '%s'"), *FullPath, *Pair.Key);
				continue;
			}
			if (!FJsonObjectConverter::JsonValueToUProperty(Pair.Value, Property, Property->ContainerPtrToValuePtr<void>(this)))
			{
				UE_LOG(LogVoxelWorld, Error, TEXT("[BOUNDS] %s: neispravna vrijednost svojstva '%s'"), *FullPath, *Pair.Key);
			}
		}
	}

	const auto AxisText = [](bool bLimit, int32 Min, int32 Max)
	{
		return bLimit ? FString::Printf(TEXT("%d..%d"), Min, Max) : FString(TEXT("beskonacno"));
	};
	UE_LOG(LogVoxelWorld, Warning, TEXT("[BOUNDS] svijet %s: X %s, Y %s, seed %d, podzemlje %s, biljke %s, pojavljivanje %s"), *Name,
		*AxisText(WorldBounds.bLimitX, WorldBounds.MinX, WorldBounds.MaxX),
		*AxisText(WorldBounds.bLimitY, WorldBounds.MinY, WorldBounds.MaxY),
		WorldSeed, *UndergroundConfigPath, *VegetationConfigPath, bRandomSpawn ? TEXT("nasumicno") : TEXT("PlayerStart"));
}

void AVoxelWorld::SpawnBoundaryWalls()
{
	if (!WorldBounds.IsLimited())
	{
		return;
	}

	// Celija k pokriva k - 0.5 .. k + 0.5 blokova (GridToWorld je srediste celije); zid je blok debljine izvan ruba
	const FVector Origin = GetActorLocation();
	const double Half = BlockSize * 0.5;
	const double Thickness = BlockSize;
	const auto Span = [Half](bool bLimit, int32 Min, int32 Max, double& OutLow, double& OutHigh)
	{
		OutLow = (bLimit ? Min : -UnlimitedAxisHalfBlocks) * BlockSize - Half;
		OutHigh = (bLimit ? Max : UnlimitedAxisHalfBlocks) * BlockSize + Half;
	};
	double X0, X1, Y0, Y1;
	Span(WorldBounds.bLimitX, WorldBounds.MinX, WorldBounds.MaxX, X0, X1);
	Span(WorldBounds.bLimitY, WorldBounds.MinY, WorldBounds.MaxY, Y0, Y1);
	const double Z0 = WorldMinZ * BlockSize - Half - Thickness;
	const double Z1 = (WorldMaxZ + BoundaryWallBlocksAboveWorld) * BlockSize + Half;

	// Kutija od Min do Max (relativno na ishodiste svijeta)
	TArray<FBox> Boxes;
	if (WorldBounds.bLimitX)
	{
		Boxes.Add(FBox(FVector(X0 - Thickness, Y0 - Thickness, Z0), FVector(X0, Y1 + Thickness, Z1)));
		Boxes.Add(FBox(FVector(X1, Y0 - Thickness, Z0), FVector(X1 + Thickness, Y1 + Thickness, Z1)));
	}
	if (WorldBounds.bLimitY)
	{
		Boxes.Add(FBox(FVector(X0 - Thickness, Y0 - Thickness, Z0), FVector(X1 + Thickness, Y0, Z1)));
		Boxes.Add(FBox(FVector(X0 - Thickness, Y1, Z0), FVector(X1 + Thickness, Y1 + Thickness, Z1)));
	}

	for (const FBox& Box : Boxes)
	{
		UBoxComponent* Wall = NewObject<UBoxComponent>(this, *FString::Printf(TEXT("BoundaryWall%d"), BoundaryWalls.Num()));
		Wall->SetupAttachment(GetRootComponent());
		Wall->SetBoxExtent(Box.GetExtent(), false);
		Wall->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
		Wall->SetHiddenInGame(true);
		Wall->RegisterComponent();
		Wall->SetWorldLocation(Origin + Box.GetCenter());
		BoundaryWalls.Add(Wall);
	}
	UE_LOG(LogVoxelWorld, Log, TEXT("[BOUNDS] %d nevidljiva zida na rubu svijeta"), BoundaryWalls.Num());
}

bool AVoxelWorld::FindRandomSpawnColumn(FIntPoint& OutColumn) const
{
	const auto Range = [](bool bLimit, int32 Min, int32 Max, int32& OutLow, int32& OutHigh)
	{
		OutLow = bLimit ? Min + RandomSpawnMargin : -RandomSpawnUnlimitedHalf;
		OutHigh = bLimit ? Max - RandomSpawnMargin : RandomSpawnUnlimitedHalf;
		if (OutLow > OutHigh)
		{
			// Svijet uzi od dva ruba: sredina osi
			OutLow = OutHigh = (Min + Max) / 2;
		}
	};
	int32 X0, X1, Y0, Y1;
	Range(WorldBounds.bLimitX, WorldBounds.MinX, WorldBounds.MaxX, X0, X1);
	Range(WorldBounds.bLimitY, WorldBounds.MinY, WorldBounds.MaxY, Y0, Y1);

	// Ne iz seeda: pri svakom ulasku drugo mjesto
	FRandomStream Random(static_cast<int32>(FPlatformTime::Cycles()));
	for (int32 Attempt = 1; Attempt <= RandomSpawnAttempts; Attempt++)
	{
		const FIntPoint Column(Random.RandRange(X0, X1), Random.RandRange(Y0, Y1));
		if (IsOpenGroundColumn(Column.X, Column.Y))
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[TRAVEL] nasumicno pojavljivanje u (%d,%d), tlo Z=%d, pokusaj %d (X %d..%d, Y %d..%d)"),
				Column.X, Column.Y, GetTerrainHeightAt(Column.X, Column.Y), Attempt, X0, X1, Y0, Y1);
			OutColumn = Column;
			return true;
		}
	}
	UE_LOG(LogVoxelWorld, Error, TEXT("[TRAVEL] nasumicno pojavljivanje: nijedan od %d stupaca nije kopno (X %d..%d, Y %d..%d)"),
		RandomSpawnAttempts, X0, X1, Y0, Y1);
	return false;
}

FString AVoxelWorld::GetTravelKey() const
{
	// Paket mape, ne actora (actori mape su u zasebnim paketima, __ExternalActors__)
	const FString Map = UWorld::RemovePIEPrefix(GetWorld()->GetOutermost()->GetName());
	return LoadedWorldName.IsEmpty() ? Map : Map + TEXT(":") + LoadedWorldName;
}

void AVoxelWorld::ExportTravelState(FTravelWorldState& State)
{
	// Svijet se vise ne puni: mapa se mijenja
	GetWorldTimerManager().ClearTimer(StreamingTimerHandle);
	SetActorTickEnabled(false);

	TArray<FIntPoint> Loaded;
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *ChunkMap)
	{
		Loaded.Add(Pair.Key);
	}
	for (const FIntPoint& Coord : Loaded)
	{
		UnloadChunk(Coord);
	}
	State.Chunks = ChunkMap->TakeRetained();
	State.BlockEntities = MoveTemp(BlockEntities);
	BlockEntities.Reset();
}

void AVoxelWorld::ImportTravelState()
{
	UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(this);
	FTravelWorldState State;
	if (!Travel || !Travel->TakeWorldState(GetTravelKey(), State))
	{
		return;
	}
	UE_LOG(LogVoxelWorld, Warning, TEXT("[TRAVEL] povratak u svijet %s: %d izmijenjenih chunkova i %d sadrzaja blokova"),
		*GetTravelKey(), State.Chunks.Num(), State.BlockEntities.Num());
	ChunkMap->AddRetained(MoveTemp(State.Chunks));
	BlockEntities.Append(MoveTemp(State.BlockEntities));
}
