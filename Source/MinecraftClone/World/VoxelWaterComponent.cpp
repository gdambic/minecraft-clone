// More po Docs/PLAN_Water.md: ploha mora, navigacija mora, pogled ispod vode i kutija vode za plivanje.

#include "VoxelWaterComponent.h"
#include "ChunkGenerator.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "MinecraftClone.h"
#include "ProceduralMeshComponent.h"
#include "VoxelChunkMap.h"
#include "VoxelConstants.h"
#include "VoxelNavigation.h"
#include "VoxelWaterVolume.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PostProcessComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

using namespace VoxelGrid;

UVoxelWaterComponent::UVoxelWaterComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	WaterMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Water/MI_Water.MI_Water")));
	UnderwaterMaterial = TSoftObjectPtr<UMaterialInterface>(FSoftObjectPath(TEXT("/Game/Water/MI_Underwater.MI_Underwater")));
}

void UVoxelWaterComponent::Init(const FVoxelChunkMap& InChunks, int32 InSeaLevel)
{
	Chunks = &InChunks;
	SeaLevel = InSeaLevel;
}

void UVoxelWaterComponent::LoadMaterial()
{
	if (WaterMaterialLoaded)
	{
		return;
	}
	WaterMaterialLoaded = WaterMaterial.LoadSynchronous();
	if (!WaterMaterialLoaded)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("VoxelWorld: materijal vode %s ne postoji - pokreni Tools > MinecraftClone > Build Water Material"),
			*WaterMaterial.ToString());
	}
}

FVector UVoxelWaterComponent::GetWorldOrigin() const
{
	return GetOwner()->GetActorLocation();
}

bool UVoxelWaterComponent::IsSeaColumn(int32 X, int32 Y) const
{
	return Chunks && FChunkGenerator::IsSeaWater(Chunks->GetGenParams(), X, Y, SeaLevel);
}

void UVoxelWaterComponent::RemoveChunk(const FIntPoint& Coord)
{
	FChunkWater* Water = ChunkWater.Find(Coord);
	if (!Water)
	{
		return;
	}
	if (Water->Mesh)
	{
		Water->Mesh->DestroyComponent();
	}
	for (UBoxComponent* Box : Water->NavBoxes)
	{
		if (Box)
		{
			Box->DestroyComponent();
		}
	}
	ChunkWater.Remove(Coord);
}

void UVoxelWaterComponent::UpdateFrame(float DeltaSeconds)
{
	UpdateWaterVolume();
	UpdateUnderwater();
	LogCreaturesInSea(DeltaSeconds);
}

void UVoxelWaterComponent::SetupUnderwater()
{
	UMaterialInterface* Material = UnderwaterMaterial.LoadSynchronous();
	if (!Material)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("VoxelWorld: materijal ispod vode %s ne postoji - pokreni Tools > MinecraftClone > Build Water Material"),
			*UnderwaterMaterial.ToString());
		return;
	}
	UnderwaterMID = UMaterialInstanceDynamic::Create(Material, this);
	UnderwaterPostProcess = NewObject<UPostProcessComponent>(GetOwner(), TEXT("UnderwaterPostProcess"));
	// Bez shape roditelja je volumen unbound - vrijedi gdje god je kamera
	UnderwaterPostProcess->bUnbound = true;
	UnderwaterPostProcess->bEnabled = false;
	UnderwaterPostProcess->Settings.AddBlendable(UnderwaterMID, 1.f);
	UnderwaterPostProcess->SetupAttachment(GetOwner()->GetRootComponent());
	UnderwaterPostProcess->RegisterComponent();
}

void UVoxelWaterComponent::BuildChunk(const FVoxelChunk& Chunk)
{
	const double Start = FPlatformTime::Seconds();
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);

	// More po stupcu za chunk + rub od jednog stupca oko njega: rubne tocke
	// mreze trebaju znati je li susjedni stupac (i u susjednom chunku) kopno.
	// IsSeaWater je formula, pa susjed ne mora biti ucitan.
	constexpr int32 Span = ChunkSize + 2;
	TArray<bool> Sea;
	Sea.SetNumUninitialized(Span * Span);
	int32 SeaColumns = 0;
	for (int32 CY = -1; CY <= ChunkSize; CY++)
	{
		for (int32 CX = -1; CX <= ChunkSize; CX++)
		{
			const bool bSea = IsSeaColumn(Origin.X + CX, Origin.Y + CY);
			Sea[(CY + 1) * Span + (CX + 1)] = bSea;
			const bool bInside = CX >= 0 && CX < ChunkSize && CY >= 0 && CY < ChunkSize;
			SeaColumns += bInside && bSea ? 1 : 0;
		}
	}
	if (SeaColumns == 0)
	{
		return;
	}
	auto IsSea = [&Sea](int32 CX, int32 CY) { return Sea[(CY + 1) * Span + (CX + 1)]; };
	FChunkWater& Water = ChunkWater.FindOrAdd(Chunk.Coord);
	BuildChunkNav(Chunk, Water, IsSea);

	// Zajednicka mreza tocaka za cijeli chunk (susjedni kvadrati dijele tocke),
	// tocka nastaje tek kad je koristi neki kvadrat nad morem
	const int32 Sub = FMath::Clamp(WaterSubdivisions, 1, 8);
	const int32 Res = ChunkSize * Sub + 1;
	const float Step = VoxelConstants::BlockSize / Sub;
	// GridToWorld je sredina bloka: stupac X pokriva X*VoxelConstants::BlockSize +- VoxelConstants::BlockSize/2
	const FVector Corner((Origin.X - 0.5f) * VoxelConstants::BlockSize, (Origin.Y - 0.5f) * VoxelConstants::BlockSize,
		(SeaLevel - 0.5f + WaterSurfaceHeight) * VoxelConstants::BlockSize);

	TArray<int32> VertexIndex;
	VertexIndex.Init(INDEX_NONE, Res * Res);
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	TArray<int32> Triangles;
	Triangles.Reserve(SeaColumns * Sub * Sub * 6);

	auto GetVertex = [&](int32 I, int32 J) -> int32
	{
		int32& Index = VertexIndex[J * Res + I];
		if (Index != INDEX_NONE)
		{
			return Index;
		}
		Index = Vertices.Add(Corner + FVector(I * Step, J * Step, 0.f));
		Normals.Add(FVector::UpVector);
		Tangents.Add(FProcMeshTangent(1.f, 0.f, 0.f));
		// UV u blokovima svijeta - normal mapa (faza 2) se ponavlja bez savova preko chunkova
		UV0.Add(FVector2D(Origin.X - 0.5f + (float)I / Sub, Origin.Y - 0.5f + (float)J / Sub));

		// Tocka na granici stupaca dodiruje dva ili cetiri stupca; obala je
		// ako je bilo koji od njih kopno
		const int32 MinCX = I % Sub == 0 ? I / Sub - 1 : I / Sub;
		const int32 MinCY = J % Sub == 0 ? J / Sub - 1 : J / Sub;
		bool bShore = false;
		for (int32 CY = MinCY; CY <= J / Sub && !bShore; CY++)
		{
			for (int32 CX = MinCX; CX <= I / Sub && !bShore; CX++)
			{
				bShore = !IsSea(CX, CY);
			}
		}
		Colors.Add(FLinearColor(bShore ? 1.f : 0.f, 0.f, 0.f, 1.f));
		return Index;
	};

	for (int32 CY = 0; CY < ChunkSize; CY++)
	{
		for (int32 CX = 0; CX < ChunkSize; CX++)
		{
			if (!IsSea(CX, CY))
			{
				continue;
			}
			for (int32 B = 0; B < Sub; B++)
			{
				for (int32 A = 0; A < Sub; A++)
				{
					const int32 I = CX * Sub + A;
					const int32 J = CY * Sub + B;
					const int32 V00 = GetVertex(I, J);
					const int32 V10 = GetVertex(I + 1, J);
					const int32 V01 = GetVertex(I, J + 1);
					const int32 V11 = GetVertex(I + 1, J + 1);
					// Redoslijed kao UKismetProceduralMeshLibrary::CreateGridMeshWelded (ploha prema gore)
					Triangles.Append({ V00, V01, V10, V10, V01, V11 });
				}
			}
		}
	}

	const FString BaseName = FString::Printf(TEXT("Water_%d_%d"), Chunk.Coord.X, Chunk.Coord.Y);
	UProceduralMeshComponent* Mesh = NewObject<UProceduralMeshComponent>(
		GetOwner(), MakeUniqueObjectName(GetOwner(), UProceduralMeshComponent::StaticClass(), FName(*BaseName)));
	Mesh->SetMobility(GetOwner()->GetRootComponent()->Mobility);
	// Voda ne smije blokirati raycast kopanja ni navigaciju, a sjenu ne baca
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetCastShadow(false);
	Mesh->SetupAttachment(GetOwner()->GetRootComponent());
	Mesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, Colors, Tangents, /*bCreateCollision=*/false);
	if (WaterMaterialLoaded)
	{
		Mesh->SetMaterial(0, WaterMaterialLoaded);
	}
	Mesh->RegisterComponent();
	Water.Mesh = Mesh;

	BuildMsTotal += (FPlatformTime::Seconds() - Start) * 1000.0;
	BuildCount++;
}

void UVoxelWaterComponent::BuildChunkNav(const FVoxelChunk& Chunk, FChunkWater& Water, TFunctionRef<bool(int32, int32)> IsSea)
{
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);
	const float SurfaceZ = GetSurfaceZ();
	TArray<bool> Covered;
	Covered.Init(false, ChunkSize * ChunkSize);
	auto Free = [&](int32 CX, int32 CY) { return IsSea(CX, CY) && !Covered[CY * ChunkSize + CX]; };

	// Pohlepno: od prvog nepokrivenog stupca najsiri red, pa dolje dok cijeli red pase
	for (int32 Y0 = 0; Y0 < ChunkSize; Y0++)
	{
		for (int32 X0 = 0; X0 < ChunkSize; X0++)
		{
			if (!Free(X0, Y0))
			{
				continue;
			}
			int32 X1 = X0;
			while (X1 + 1 < ChunkSize && Free(X1 + 1, Y0))
			{
				X1++;
			}
			int32 Y1 = Y0;
			for (bool bRowFits = true; bRowFits && Y1 + 1 < ChunkSize; )
			{
				for (int32 X = X0; X <= X1 && bRowFits; X++)
				{
					bRowFits = Free(X, Y1 + 1);
				}
				Y1 += bRowFits ? 1 : 0;
			}

			int32 MinFloor = SeaLevel;
			for (int32 Y = Y0; Y <= Y1; Y++)
			{
				for (int32 X = X0; X <= X1; X++)
				{
					Covered[Y * ChunkSize + X] = true;
					MinFloor = FMath::Min(MinFloor, FChunkGenerator::GetTerrainHeight(Chunks->GetGenParams(), Origin.X + X, Origin.Y + Y));
				}
			}

			// Od pola bloka ispod vrha najnizeg dna (navmesh lezi na vrhu bloka) do plohe
			const FVector Base = GetWorldOrigin();
			const float BottomZ = Base.Z + MinFloor * VoxelConstants::BlockSize;
			const FVector Center(Base.X + (Origin.X + (X0 + X1) * 0.5f) * VoxelConstants::BlockSize,
				Base.Y + (Origin.Y + (Y0 + Y1) * 0.5f) * VoxelConstants::BlockSize, (BottomZ + SurfaceZ) * 0.5f);
			const FVector Extent((X1 - X0 + 1) * VoxelConstants::BlockSize * 0.5f, (Y1 - Y0 + 1) * VoxelConstants::BlockSize * 0.5f, (SurfaceZ - BottomZ) * 0.5f);

			UBoxComponent* Box = NewObject<UBoxComponent>(GetOwner(), MakeUniqueObjectName(GetOwner(), UBoxComponent::StaticClass(),
				FName(*FString::Printf(TEXT("WaterNav_%d_%d"), Chunk.Coord.X, Chunk.Coord.Y))));
			Box->SetMobility(EComponentMobility::Movable);
			Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Box->SetGenerateOverlapEvents(false);
			// Dinamicka prepreka: ne izvozi geometriju, samo upise podrucje u navmesh
			Box->bDynamicObstacle = true;
			Box->SetAreaClassOverride(UNavArea_Water::StaticClass());
			Box->SetCanEverAffectNavigation(true);
			Box->SetBoxExtent(Extent, false);
			Box->SetupAttachment(GetOwner()->GetRootComponent());
			Box->SetWorldLocation(Center);
			Box->RegisterComponent();
			Water.NavBoxes.Add(Box);
		}
	}
}

void UVoxelWaterComponent::UpdateWaterVolume()
{
	APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!Player)
	{
		return;
	}
	if (!WaterVolume)
	{
		FActorSpawnParameters Params;
		Params.Owner = GetOwner();
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		WaterVolume = GetWorld()->SpawnActor<AVoxelWaterVolume>(Params);
		if (!WaterVolume)
		{
			return;
		}
	}

	// Ista odluka kao za plohu: je li stupac ispod sredine igraca more
	const FVector PlayerPos = Player->GetActorLocation();
	const FVector Rel = (PlayerPos - GetWorldOrigin()) / VoxelConstants::BlockSize;
	const int32 X = FMath::RoundToInt(Rel.X);
	const int32 Y = FMath::RoundToInt(Rel.Y);
	const bool bSea = IsSeaColumn(X, Y);

	// Vrh na povrsini vode, dno na dnu svijeta; 3 bloka sirine
	const float SurfaceZ = GetSurfaceZ();
	const float BottomZ = GetWorldOrigin().Z + (VoxelGrid::WorldMinZ - 0.5f) * VoxelConstants::BlockSize;
	const bool bChanged = bSea != WaterVolume->IsWaterActive();
	WaterVolume->SetWaterBox(FVector(PlayerPos.X, PlayerPos.Y, SurfaceZ), 1.5f * VoxelConstants::BlockSize, SurfaceZ - BottomZ, bSea);

	// Lik volumen provjerava samo kad se sam pomakne; kad se pomakne ili upali
	// kutija, a igrac stoji (npr. teleport na dno), ne bi je nasao. Zato
	// provjera svaki frame dok je kutija ukljucena i na iskljucenju.
	if (bSea || bChanged)
	{
		Player->GetRootComponent()->UpdatePhysicsVolume(true);
	}
	if (bChanged)
	{
		UE_LOG(LogVoxelWorld, Log, TEXT("[WATER] kutija vode %s: stupac (%d,%d), igrac Z=%.1f, povrsina Z=%.1f"),
			bSea ? TEXT("UKLJUCENA") : TEXT("iskljucena"), X, Y, PlayerPos.Z, SurfaceZ);
	}

	const ACharacter* PlayerCharacter = Cast<ACharacter>(Player);
	const bool bSwimming = PlayerCharacter && PlayerCharacter->GetCharacterMovement()->IsSwimming();
	if (bSwimming != bPlayerSwimming)
	{
		bPlayerSwimming = bSwimming;
		// vZ ~520 pri izlasku = skok na obalu (OutofWaterZ)
		UE_LOG(LogVoxelWorld, Log, TEXT("[WATER] igrac %s: sredina %.1f od povrsine, vZ=%.0f"),
			bSwimming ? TEXT("PLIVA") : TEXT("vise ne pliva"), PlayerPos.Z - SurfaceZ,
			PlayerCharacter ? PlayerCharacter->GetCharacterMovement()->Velocity.Z : 0.f);
	}
}

void UVoxelWaterComponent::UpdateUnderwater()
{
	const APlayerCameraManager* CameraManager = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!UnderwaterPostProcess || !CameraManager)
	{
		return;
	}

	// Valovi iz MI_Water: isti parametri pomicu plohu i crtu vode na ekranu
	static const FName WaveNames[] = { TEXT("Wave0"), TEXT("Wave1"), TEXT("Wave2"), TEXT("Wave3") };
	FLinearColor Waves[UE_ARRAY_COUNT(WaveNames)];
	float MaxCrest = 0.f;
	for (int32 i = 0; i < UE_ARRAY_COUNT(WaveNames); i++)
	{
		Waves[i] = FLinearColor::Black;
		if (WaterMaterialLoaded)
		{
			WaterMaterialLoaded->GetVectorParameterValue(FHashedMaterialParameterInfo(WaveNames[i]), Waves[i]);
		}
		MaxCrest += FMath::Abs(Waves[i].A);
	}

	// Ukljuci se dok kamera moze biti ispod vrha vala nad stupcem mora; near
	// plane je ispred kamere, pa se i on racuna kao dio kamere
	const FVector CameraPos = CameraManager->GetCameraLocation();
	const FVector Rel = (CameraPos - GetWorldOrigin()) / VoxelConstants::BlockSize;
	const int32 X = FMath::RoundToInt(Rel.X);
	const int32 Y = FMath::RoundToInt(Rel.Y);
	const float SurfaceZ = GetSurfaceZ();
	const float NearDist = GNearClippingPlane;
	const bool bActive = IsSeaColumn(X, Y)
		&& CameraPos.Z < SurfaceZ + MaxCrest + NearDist;

	if (bActive != bUnderwaterActive)
	{
		bUnderwaterActive = bActive;
		UnderwaterPostProcess->bEnabled = bActive;
		UE_LOG(LogVoxelWorld, Log, TEXT("[WATER] pogled ispod vode %s: stupac (%d,%d), kamera Z=%.1f, ploha Z=%.1f, vrh vala +%.1f"),
			bActive ? TEXT("UKLJUCEN") : TEXT("iskljucen"), X, Y, CameraPos.Z, SurfaceZ, MaxCrest);
	}
	if (!bActive)
	{
		return;
	}

	for (int32 i = 0; i < UE_ARRAY_COUNT(WaveNames); i++)
	{
		UnderwaterMID->SetVectorParameterValue(WaveNames[i], Waves[i]);
	}
	float WaveSpeed = 1.f;
	if (WaterMaterialLoaded)
	{
		WaterMaterialLoaded->GetScalarParameterValue(FHashedMaterialParameterInfo(TEXT("WaveSpeed")), WaveSpeed);
	}
	UnderwaterMID->SetScalarParameterValue(TEXT("WaveSpeed"), WaveSpeed);
	UnderwaterMID->SetScalarParameterValue(TEXT("SurfaceZ"), SurfaceZ);
	UnderwaterMID->SetScalarParameterValue(TEXT("NearDist"), NearDist);
}

void UVoxelWaterComponent::LogCreaturesInSea(float DeltaSeconds)
{
	CreatureSeaLogTimer += DeltaSeconds;
	if (CreatureSeaLogTimer < 10.f)
	{
		return;
	}
	CreatureSeaLogTimer = 0.f;

	int32 Total = 0;
	int32 InSea = 0;
	FString Names;
	for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
	{
		Total++;
		// U moru = nad stupcem mora sa stopalima ispod plohe (ne rub obale)
		float SurfaceZ = 0.f;
		if (GetSeaSurfaceAt(It->GetActorLocation(), SurfaceZ)
			&& It->GetActorLocation().Z - It->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() < SurfaceZ)
		{
			InSea++;
			const FVector Rel = (It->GetActorLocation() - GetWorldOrigin()) / VoxelConstants::BlockSize;
			const FIntVector Grid(FMath::FloorToInt(Rel.X + 0.5), FMath::FloorToInt(Rel.Y + 0.5), FMath::FloorToInt(Rel.Z + 0.5));
			Names += FString::Printf(TEXT(" %s(%d,%d,%d)"), *It->GetName(), Grid.X, Grid.Y, Grid.Z);
		}
	}
	UE_LOG(LogVoxelWorld, Log, TEXT("[WATER] stvorenja u moru: %d od %d%s"), InSea, Total, *Names);
}

bool UVoxelWaterComponent::GetSeaSurfaceAt(const FVector& WorldLocation, float& OutSurfaceZ) const
{
	const FVector Rel = (WorldLocation - GetWorldOrigin()) / VoxelConstants::BlockSize;
	OutSurfaceZ = GetSurfaceZ();
	return IsSeaColumn(FMath::RoundToInt(Rel.X), FMath::RoundToInt(Rel.Y));
}

float UVoxelWaterComponent::GetSurfaceZ() const
{
	return GetWorldOrigin().Z + (SeaLevel - 0.5f + WaterSurfaceHeight) * VoxelConstants::BlockSize;
}

void UVoxelWaterComponent::LogDiagnostics(TFunctionRef<bool(const FIntPoint&)> HasVisuals) const
{
	// Neovisna provjera mesha: stupac ima more ako je u PODACIMA chunka najvisi
	// blok ispod razine mora (stabla u moru ne rastu), a celija na razini mora
	// nije izdubljena spiljom (okno ulaza koje se spusta ispod mora nije more).
	// Izmijenjeni chunkovi se preskacu - njihovi podaci vise nisu generirani teren.
	int32 MeshChunks = 0;
	int32 MeshQuads = 0;
	int32 MeshVertices = 0;
	int32 DataColumns = 0;
	int32 CheckedChunks = 0;
	const int32 Sub = FMath::Clamp(WaterSubdivisions, 1, 8);
	for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& Pair : *Chunks)
	{
		const FVoxelChunk* Chunk = Pair.Value.Get();
		if (!HasVisuals(Chunk->Coord) || Chunk->bModified)
		{
			continue;
		}
		CheckedChunks++;
		const FChunkWater* Water = ChunkWater.Find(Chunk->Coord);
		if (Water && Water->Mesh)
		{
			MeshChunks++;
			if (const FProcMeshSection* Section = Water->Mesh->GetProcMeshSection(0))
			{
				MeshQuads += Section->ProcIndexBuffer.Num() / 6;
				MeshVertices += Section->ProcVertexBuffer.Num();
			}
		}
		for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
		{
			for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
			{
				int32 Top = WorldMinZ - 1;
				for (int32 Z = WorldMaxZ; Z >= WorldMinZ; Z--)
				{
					if (Chunk->Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))] != EBlockType::Air)
					{
						Top = Z;
						break;
					}
				}
				if (Top < SeaLevel)
				{
					const FIntVector Origin = ChunkOrigin(Chunk->Coord);
					DataColumns += FChunkGenerator::IsCaveCell(Chunks->GetGenParams(), Origin.X + LocalX, Origin.Y + LocalY, SeaLevel) ? 0 : 1;
				}
			}
		}
	}

	const int32 MeshColumns = MeshQuads / (Sub * Sub);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[WATER] %d chunkova s vizualima: ploha u %d chunkova, %d stupaca (%d kvadrata, %d tocaka) | iz podataka %d stupaca -> %s"),
		CheckedChunks, MeshChunks, MeshColumns, MeshQuads, MeshVertices,
		DataColumns, MeshColumns == DataColumns ? TEXT("OK") : TEXT("RAZLIKA"));
	UE_LOG(LogVoxelWorld, Warning, TEXT("[WATER] povrsina na Z=%.1f UU, materijal %s | izgradeno %d ploha, prosjek %.3f ms"),
		GetWorldOrigin().Z + (SeaLevel - 0.5f + WaterSurfaceHeight) * VoxelConstants::BlockSize,
		WaterMaterialLoaded ? *WaterMaterialLoaded->GetName() : TEXT("NEMA (default)"),
		BuildCount, BuildCount > 0 ? BuildMsTotal / BuildCount : 0.0);
}
