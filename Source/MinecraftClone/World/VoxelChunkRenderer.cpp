#include "VoxelChunkRenderer.h"
#include "BlockLightEngine.h"
#include "VoxelChunkMap.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"
#include "VoxelInstancedMesh.h"
#include "VoxelWorld.h"
#include "AI/NavigationSystemBase.h"
#include "Engine/HitResult.h"
#include "Engine/StaticMesh.h"

using namespace VoxelGrid;

FChunkInstanceSet* FChunkRenderData::FindSetWithInstance(const FIntVector& Pos, int32*& OutIndex)
{
	for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : InstanceSets)
	{
		OutIndex = Pair.Value.Component ? Pair.Value.GridToInstance.Find(Pos) : nullptr;
		if (OutIndex)
		{
			return &Pair.Value;
		}
	}
	if (IsValidZ(Pos.Z) && DeepSets.IsValidIndex(SectionIndex(Pos.Z)))
	{
		for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : DeepSets[SectionIndex(Pos.Z)])
		{
			OutIndex = Pair.Value.Component ? Pair.Value.GridToInstance.Find(Pos) : nullptr;
			if (OutIndex)
			{
				return &Pair.Value;
			}
		}
	}
	OutIndex = nullptr;
	return nullptr;
}

UVoxelChunkRenderer::UVoxelChunkRenderer()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AVoxelWorld& UVoxelChunkRenderer::GetVoxelWorld() const
{
	return *CastChecked<AVoxelWorld>(GetOwner());
}

void UVoxelChunkRenderer::BuildChunk(const FVoxelChunk& Chunk)
{
	AVoxelWorld& World = GetVoxelWorld();
	FChunkRenderData& Data = ChunkData.FindOrAdd(Chunk.Coord);
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);

	// Prag podzemlja po stupcu: najniza povrsina stupca i 4 susjeda (blok
	// litice je bocno izlozen zraku nad nizim susjedom) umanjena za
	// SurfaceVisualDepth. Sve na pragu i iznad gradi se ovdje, sve ispod tek
	// kad se igrac priblizi (UpdateDeepSections).
	constexpr int32 HeightsSize = ChunkSize + 2;
	int32 Heights[HeightsSize * HeightsSize];
	for (int32 HY = 0; HY < HeightsSize; HY++)
	{
		for (int32 HX = 0; HX < HeightsSize; HX++)
		{
			Heights[HY * HeightsSize + HX] = World.GetTerrainHeightAt(Origin.X + HX - 1, Origin.Y + HY - 1);
		}
	}
	Data.DeepThreshold.SetNumUninitialized(ColumnsPerChunk);
	for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
	{
		for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
		{
			const int32 Center = (LocalY + 1) * HeightsSize + LocalX + 1;
			const int32 MinHeight = FMath::Min3(Heights[Center],
				FMath::Min(Heights[Center - 1], Heights[Center + 1]),
				FMath::Min(Heights[Center - HeightsSize], Heights[Center + HeightsSize]));
			Data.DeepThreshold[ColumnIndex(LocalX, LocalY)] =
				(int16)FMath::Clamp(MinHeight - World.SurfaceVisualDepth, WorldMinZ, WorldMaxZ + 1);
		}
	}

	// ISM instance SAMO za izlozene blokove (zakopani ostaju samo podaci).
	// Batch AddInstances po tipu - jedan poziv umjesto tisuca.
	TMap<FBlockVisualKey, TArray<FIntVector>> ExposedByType;

	// Susjedne celije stupca su najcesce iste vrste, pa se popis te vrste pamti
	// umjesto da se za svaki blok trazi u mapi. Vrsta s vise modela ide po stanju.
	EBlockType LastType = EBlockType::Air;
	TArray<FIntVector>* LastList = nullptr;
	const auto AddExposed = [&World, &Chunk, &Origin, &ExposedByType, &LastType, &LastList](EBlockType Type, const FIntVector& Local)
	{
		if (World.StateModelByType[(uint16)Type].Num() > 0)
		{
			ExposedByType.FindOrAdd(World.GetVisualKey(Type, Chunk.GetState(Local))).Add(Origin + Local);
			LastList = nullptr;
			return;
		}
		if (Type != LastType || !LastList)
		{
			LastList = &ExposedByType.FindOrAdd(FBlockVisualKey(Type));
			LastType = Type;
		}
		LastList->Add(Origin + Local);
	};

	for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
	{
		for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
		{
			for (int32 Z = Data.DeepThreshold[ColumnIndex(LocalX, LocalY)]; Z <= WorldMaxZ; Z++)
			{
				const EBlockType Type = Chunk.Blocks[LocalIndex(FIntVector(LocalX, LocalY, Z))];
				if (Type == EBlockType::Air)
				{
					continue;
				}
				if (!World.IsFullCube(Type) || IsBlockExposedInChunk(Chunk, FIntVector(LocalX, LocalY, Z)))
				{
					AddExposed(Type, FIntVector(LocalX, LocalY, Z));
				}
			}
		}
	}

	for (const TPair<FBlockVisualKey, TArray<FIntVector>>& Pair : ExposedByType)
	{
		AddInstancesBatch(Chunk, Data, Pair.Key, Pair.Value);
	}
}

void UVoxelChunkRenderer::RemoveChunk(const FIntPoint& Coord)
{
	FChunkRenderData* Data = ChunkData.Find(Coord);
	if (!Data)
	{
		return;
	}
	// ISM komponente + ComponentToChunk unosi zive tocno koliko i prikaz chunka
	for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Data->InstanceSets)
	{
		if (Pair.Value.Component)
		{
			ComponentToChunk.Remove(Pair.Value.Component);
			Pair.Value.Component->DestroyComponent();
		}
	}
	for (int32 Section = 0; Section < Data->DeepSets.Num(); Section++)
	{
		RemoveDeepSection(*Data, Section);
	}
	ChunkData.Remove(Coord);
}

int32 UVoxelChunkRenderer::CountInstances(const FIntPoint& Coord, bool bSurface, bool bDeep) const
{
	const FChunkRenderData* Data = ChunkData.Find(Coord);
	if (!Data)
	{
		return 0;
	}
	int32 Count = 0;
	if (bSurface)
	{
		for (const TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Data->InstanceSets)
		{
			Count += Pair.Value.InstanceToGrid.Num();
		}
	}
	if (bDeep)
	{
		for (const TMap<FBlockVisualKey, FChunkInstanceSet>& Sets : Data->DeepSets)
		{
			for (const TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Sets)
			{
				Count += Pair.Value.InstanceToGrid.Num();
			}
		}
	}
	return Count;
}

int32 UVoxelChunkRenderer::CountDeepSections() const
{
	int32 Count = 0;
	for (const TPair<FIntPoint, FChunkRenderData>& Pair : ChunkData)
	{
		Count += FMath::CountBits(Pair.Value.DeepBuiltMask);
	}
	return Count;
}

bool UVoxelChunkRenderer::IsDeepCell(const FIntVector& Pos) const
{
	const FChunkRenderData* Data = ChunkData.Find(GridToChunk(Pos));
	if (!Data || Data->DeepThreshold.Num() != ColumnsPerChunk)
	{
		return false;
	}
	const FIntVector Local = GridToLocal(Pos);
	return Pos.Z < Data->DeepThreshold[ColumnIndex(Local.X, Local.Y)];
}

bool UVoxelChunkRenderer::HasInstance(const FIntVector& Pos) const
{
	FChunkRenderData* Data = const_cast<UVoxelChunkRenderer*>(this)->ChunkData.Find(GridToChunk(Pos));
	int32* Index = nullptr;
	return Data && IsValidZ(Pos.Z) && Data->FindSetWithInstance(Pos, Index);
}

void UVoxelChunkRenderer::UpdateDeepSections(const FIntVector& PlayerGrid, double BudgetEnd, int32 MaxDistance)
{
	AVoxelWorld& World = GetVoxelWorld();
	const FIntPoint PlayerChunk = GridToChunk(PlayerGrid);
	const int32 PlayerSection = SectionIndex(FMath::Clamp(PlayerGrid.Z, WorldMinZ, WorldMaxZ));
	const int32 Radius = FMath::Min(World.UndergroundVisualRadius, World.VisualRadius);

	// 1. Uklanjanje: odsjecak dalji od Radius + 1 (histereza kao kod unloada chunkova)
	for (TPair<FIntPoint, FChunkRenderData>& Pair : ChunkData)
	{
		FChunkRenderData& Data = Pair.Value;
		if (Data.DeepBuiltMask == 0)
		{
			continue;
		}
		const int32 ChunkDist = ChunkDistance(Pair.Key, PlayerChunk);
		for (int32 Section = 0; Section < SectionsPerChunk; Section++)
		{
			if ((Data.DeepBuiltMask & (1u << Section))
				&& FMath::Max(ChunkDist, FMath::Abs(Section - PlayerSection)) > Radius + 1)
			{
				RemoveDeepSection(Data, Section);
				DeepSectionRemoveCount++;
			}
		}
	}

	// 2. Izgradnja: prsten po prsten od igraca, dok ima budzeta
	for (int32 Distance = 0; Distance <= FMath::Min(MaxDistance, Radius); Distance++)
	{
		for (int32 DY = -Distance; DY <= Distance; DY++)
		{
			for (int32 DX = -Distance; DX <= Distance; DX++)
			{
				const FIntPoint Coord = PlayerChunk + FIntPoint(DX, DY);
				const FVoxelChunk* Chunk = World.FindChunk(Coord);
				FChunkRenderData* Data = ChunkData.Find(Coord);
				if (!Chunk || !Data || !World.ChunkMap->AreNeighborsDataReady(Coord))
				{
					continue;
				}
				const int32 ChunkDist = FMath::Max(FMath::Abs(DX), FMath::Abs(DY));
				for (int32 DS = -Distance; DS <= Distance; DS++)
				{
					// Samo ljuska kocke - unutrasnjost su obradili manji Distance
					const int32 Section = PlayerSection + DS;
					if (FMath::Max(ChunkDist, FMath::Abs(DS)) != Distance || Section < 0 || Section >= SectionsPerChunk
						|| (Data->DeepBuiltMask & (1u << Section)))
					{
						continue;
					}
					if (FPlatformTime::Seconds() >= BudgetEnd)
					{
						return;
					}
					const double Start = FPlatformTime::Seconds();
					BuildDeepSection(*Chunk, *Data, Section);
					const double Ms = (FPlatformTime::Seconds() - Start) * 1000.0;
					DeepSectionBuildCount++;
					World.PerfRecorder.Current().DeepSectionsBuilt++;
					DeepSectionBuildMsTotal += Ms;
					DeepSectionBuildMsMax = FMath::Max(DeepSectionBuildMsMax, Ms);
				}
			}
		}
	}
}

void UVoxelChunkRenderer::BuildDeepSection(const FVoxelChunk& Chunk, FChunkRenderData& Data, int32 Section)
{
	if (Data.DeepThreshold.Num() != ColumnsPerChunk || Section < 0 || Section >= SectionsPerChunk)
	{
		return;
	}
	Data.DeepBuiltMask |= 1u << Section;

	AVoxelWorld& World = GetVoxelWorld();
	const FIntVector Origin = ChunkOrigin(Chunk.Coord);
	const int32 MinZ = WorldMinZ + (Section << SectionSizeLog2);
	const int32 MaxZ = MinZ + (1 << SectionSizeLog2) - 1;
	TMap<FBlockVisualKey, TArray<FIntVector>> ExposedByType;

	// Susjedne celije stupca su najcesce iste vrste, pa se popis te vrste pamti
	// umjesto da se za svaki blok trazi u mapi. Vrsta s vise modela ide po stanju.
	EBlockType LastType = EBlockType::Air;
	TArray<FIntVector>* LastList = nullptr;
	const auto AddExposed = [&World, &Chunk, &Origin, &ExposedByType, &LastType, &LastList](EBlockType Type, const FIntVector& Local)
	{
		if (World.StateModelByType[(uint16)Type].Num() > 0)
		{
			ExposedByType.FindOrAdd(World.GetVisualKey(Type, Chunk.GetState(Local))).Add(Origin + Local);
			LastList = nullptr;
			return;
		}
		if (Type != LastType || !LastList)
		{
			LastList = &ExposedByType.FindOrAdd(FBlockVisualKey(Type));
			LastType = Type;
		}
		LastList->Add(Origin + Local);
	};

	for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
	{
		for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
		{
			// Podzemlje je samo ispod praga stupca
			const int32 Top = FMath::Min(MaxZ, Data.DeepThreshold[ColumnIndex(LocalX, LocalY)] - 1);
			for (int32 Z = MinZ; Z <= Top; Z++)
			{
				const FIntVector Local(LocalX, LocalY, Z);
				const EBlockType Type = Chunk.Blocks[LocalIndex(Local)];
				// Promovirani actor vec predstavlja svoj blok (instanca i actor nikad zajedno)
				if (Type != EBlockType::Air && (!World.IsFullCube(Type) || IsBlockExposedInChunk(Chunk, Local)) && !World.Blocks.Contains(Origin + Local))
				{
					AddExposed(Type, Local);
				}
			}
		}
	}

	for (const TPair<FBlockVisualKey, TArray<FIntVector>>& Pair : ExposedByType)
	{
		AddInstancesBatch(Chunk, Data, Pair.Key, Pair.Value, Section);
	}
}

void UVoxelChunkRenderer::RemoveDeepSection(FChunkRenderData& Data, int32 Section)
{
	Data.DeepBuiltMask &= ~(1u << Section);
	if (!Data.DeepSets.IsValidIndex(Section))
	{
		return;
	}
	for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Data.DeepSets[Section])
	{
		if (Pair.Value.Component)
		{
			ComponentToChunk.Remove(Pair.Value.Component);
			Pair.Value.Component->DestroyComponent();
		}
	}
	Data.DeepSets[Section].Reset();
}

bool UVoxelChunkRenderer::IsBlockExposedInChunk(const FVoxelChunk& Chunk, const FIntVector& Local) const
{
	static const FIntVector Neighbors[6] = {
		FIntVector(0, 0, 1), FIntVector(0, 0, -1),
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0)
	};

	const AVoxelWorld& World = GetVoxelWorld();
	for (const FIntVector& Offset : Neighbors)
	{
		const FIntVector N = Local + Offset;

		// Ista pravila kao AVoxelWorld::IsBlockExposed: dno svijeta je cvrsto, iznad
		// stropa je zrak (GetBlockTypeAt vraca Air za nevaljani Z)
		if (N.Z < WorldMinZ)
		{
			continue;
		}
		if (N.Z > WorldMaxZ)
		{
			return true;
		}

		const bool bInsideChunk = N.X >= 0 && N.X < ChunkSize && N.Y >= 0 && N.Y < ChunkSize;
		const EBlockType NeighborType = bInsideChunk
			? Chunk.Blocks[LocalIndex(N)]
			: World.GetBlockTypeAt(ChunkOrigin(Chunk.Coord) + N);
		if (!World.IsFullCube(NeighborType))
		{
			return true;
		}
	}

	return false;
}

FChunkInstanceSet* UVoxelChunkRenderer::EnsureInstanceSet(const FIntPoint& Coord, FChunkRenderData& Data, FBlockVisualKey Key, int32 DeepSection)
{
	AVoxelWorld& World = GetVoxelWorld();
	const EBlockType Type = Key.Type;

	// Povrsina ima jedan set po tipu i modelu, podzemlje jedan po tipu, modelu i odsjecku
	if (DeepSection != INDEX_NONE && Data.DeepSets.Num() != SectionsPerChunk)
	{
		Data.DeepSets.SetNum(SectionsPerChunk);
	}
	TMap<FBlockVisualKey, FChunkInstanceSet>& Sets = DeepSection != INDEX_NONE ? Data.DeepSets[DeepSection] : Data.InstanceSets;

	if (FChunkInstanceSet* Existing = Sets.Find(Key))
	{
		// Component == nullptr je cache-irani negativni rezultat (tip bez mesha)
		return Existing->Component ? Existing : nullptr;
	}

	World.BuildBlockAssetCache();

	const FBlockAssets* Assets = World.BlockAssetCache.Find(Type);
	const FBlockDefinition* Def = World.Registry ? World.Registry->GetBlockDefinition(Type) : nullptr;
	UStaticMesh* Mesh = Assets && Def ? World.GetModelMesh(Type, Key.Model) : nullptr;
	if (!Mesh)
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("EnsureChunkInstanceSet: tip %d (model %d) nema mesh/definiciju - bez vizuala"), (int32)Type, (int32)Key.Model);
		Sets.Add(Key);   // marker da ne pokusavamo ponovno
		return nullptr;
	}

	// Lazy kreiranje: ISM komponenta nastaje kad chunk prvi put dobije blok
	// ovog tipa. MakeUniqueObjectName jer ime unistene komponente ostaje
	// zauzeto do GC-a (unload pa brzi reload istog chunka).
	const FString BaseName = FString::Printf(TEXT("ISM_%s%s_%d_%d%s"),
		*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type),
		Key.Model != 0 ? *FString::Printf(TEXT("_M%d"), (int32)Key.Model) : TEXT(""), Coord.X, Coord.Y,
		DeepSection != INDEX_NONE ? *FString::Printf(TEXT("_S%d"), DeepSection) : TEXT(""));
	UVoxelInstancedMesh* ISM = NewObject<UVoxelInstancedMesh>(
		&World, MakeUniqueObjectName(&World, UVoxelInstancedMesh::StaticClass(), FName(*BaseName)));
	ISM->SetStaticMesh(Mesh);
	if (Assets->Material)
	{
		ISM->SetMaterial(0, Assets->Material);
	}
	ISM->SetMobility(World.GetRootComponent()->Mobility);
	ISM->SetCollisionProfileName(TEXT("BlockAll"));
	ISM->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	ISM->SetCanEverAffectNavigation(true);
	if (World.IsModelPassable(*Def, Key.Model))
	{
		// Blok bez kolizije (baklja, otvorena vrata ograde): igrac, mobovi i dropovi
		// prolaze, pogada ga samo zraka nisana (ECC_Visibility), a navmesh ga ne vidi
		ISM->SetCollisionResponseToAllChannels(ECR_Ignore);
		ISM->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		ISM->SetCanEverAffectNavigation(false);
	}
	// RemoveInstance u 5.6 po defaultu radi order-preserving RemoveAt;
	// bookkeeping u RemoveInstance racuna na RemoveAtSwap semantiku
	ISM->SetRemoveSwap();

	// Custom data po instanci: RGB tint bioma (0-2) i svjetlina 6 stranica od
	// svjetla blokova (3-8) i inacica izgleda (9). Mora se postaviti PRIJE prve AddInstance. Engine
	// pri RemoveAtSwap sam premjesta i custom data (InstancedStaticMesh.cpp:3827).
	ISM->SetNumCustomDataFloats(NumBlockCustomFloats);

	ISM->SetupAttachment(World.GetRootComponent());
	ISM->RegisterComponent();

	FChunkInstanceSet& NewSet = Sets.Add(Key);
	NewSet.Component = ISM;
	NewSet.BiomeTint = Def->BiomeTint;
	ComponentToChunk.Add(ISM, TPair<FIntPoint, FBlockVisualKey>(Coord, Key));
	return &NewSet;
}

void UVoxelChunkRenderer::AddInstance(const FIntVector& Pos, EBlockType Type)
{
	AVoxelWorld& World = GetVoxelWorld();
	const FIntPoint Coord = GridToChunk(Pos);
	FChunkRenderData* Data = ChunkData.Find(Coord);
	const FVoxelChunk* Chunk = World.FindChunk(Coord);
	if (!Data || !Chunk)
	{
		return;
	}

	// Blok podzemlja dobiva instancu samo ako je njegov odsjecak izgraden;
	// inace ce ga pokupiti BuildDeepSection kad se igrac priblizi
	int32 DeepSection = INDEX_NONE;
	if (IsValidZ(Pos.Z) && IsDeepCell(Pos))
	{
		DeepSection = SectionIndex(Pos.Z);
		if (!(Data->DeepBuiltMask & (1u << DeepSection)))
		{
			return;
		}
	}

	const uint16 State = Chunk->GetState(GridToLocal(Pos));
	FChunkInstanceSet* Set = EnsureInstanceSet(Coord, *Data, World.GetVisualKey(Type, State), DeepSection);
	if (!Set || Set->GridToInstance.Contains(Pos))
	{
		return;
	}

	if (UVoxelInstancedMesh* VoxelMesh = Cast<UVoxelInstancedMesh>(Set->Component))
	{
		VoxelMesh->RefreshNavigationBounds();
	}
	const int32 Index = Set->Component->AddInstance(World.GetBlockInstanceTransform(Pos, Type, State), /*bWorldSpace=*/true);

	// AddInstance appenda na kraj pa indeks mora pratiti nas paralelni niz
	if (Index != Set->InstanceToGrid.Num())
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("AddBlockInstance: index desync (%d != %d) za tip %d"),
			Index, Set->InstanceToGrid.Num(), (int32)Type);
	}

	// RGB tint bioma (bez njega bi custom data ostao 0 = crna trava) i svjetlina stranica
	const FLinearColor Tint = World.GetBiomeTintAt(Pos, Set->BiomeTint);
	float Custom[NumBlockCustomFloats] = { Tint.R, Tint.G, Tint.B };
	World.ComputeFaceLights(Pos, Type, Custom + 3);
	Custom[VariantCustomFloat] = World.GetVariant(Type, State);
	Set->Component->SetCustomData(Index, MakeArrayView(Custom, NumBlockCustomFloats));

	Set->GridToInstance.Add(Pos, Index);
	Set->InstanceToGrid.Add(Pos);
}

void UVoxelChunkRenderer::AddInstancesBatch(const FVoxelChunk& Chunk, FChunkRenderData& Data, FBlockVisualKey Key,
	const TArray<FIntVector>& Positions, int32 DeepSection)
{
	if (Positions.Num() == 0)
	{
		return;
	}

	AVoxelWorld& World = GetVoxelWorld();
	const EBlockType Type = Key.Type;
	FChunkInstanceSet* Set = EnsureInstanceSet(Chunk.Coord, Data, Key, DeepSection);
	if (!Set)
	{
		return;
	}

	TArray<FTransform> Transforms;
	Transforms.Reserve(Positions.Num());
	const bool bStateTransform = World.bStateTransformByType[(uint16)Type];
	for (const FIntVector& Pos : Positions)
	{
		Transforms.Add(bStateTransform
			? World.GetBlockInstanceTransform(Pos, Type, Chunk.GetState(GridToLocal(Pos)))
			: FTransform(World.GridToWorld(Pos.X, Pos.Y, Pos.Z)));
	}

	// Indeksi batcha su kontinuirani: AddInstances appenda na kraj
	const int32 StartIndex = Set->InstanceToGrid.Num();

	Set->Component->AddInstances(Transforms, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);

	for (const FIntVector& Pos : Positions)
	{
		Set->GridToInstance.Add(Pos, Set->InstanceToGrid.Num());
		Set->InstanceToGrid.Add(Pos);
	}

	// Custom data za cijeli batch (tint bioma + svjetlina stranica) - range
	// overload je jedan memcpy, a delta tracker (CustomDataChanged) sam gura
	// promjenu na GPU krajem framea. Tint se upisuje UVIJEK, i blokovima bez
	// tinta (bijelo): AddInstances custom data puni nulama, a materijal gornju
	// stranicu mnozi tintom, pa bi nula dala crnu plohu.
	const bool bWithLight = World.LightEngine->ChunkMayHaveLight(Chunk);
	const bool bWithVariant = World.StateVariantByType[(uint16)Type].Num() > 0;
	{
		TArray<float> Custom;
		Custom.SetNumZeroed(Positions.Num() * NumBlockCustomFloats);
		float* Out = Custom.GetData();
		for (const FIntVector& Pos : Positions)
		{
			const FLinearColor Tint = World.GetBiomeTintAt(Pos, Set->BiomeTint);
			Out[0] = Tint.R;
			Out[1] = Tint.G;
			Out[2] = Tint.B;
			if (bWithLight)
			{
				World.ComputeFaceLights(Pos, Type, Out + 3);
			}
			if (bWithVariant)
			{
				Out[VariantCustomFloat] = World.GetVariant(Type, Chunk.GetState(GridToLocal(Pos)));
			}
			Out += NumBlockCustomFloats;
		}
		Set->Component->SetCustomData(StartIndex, StartIndex + Positions.Num() - 1, Custom);
	}

	// Engine registrira komponentu u nav octree kod PRVE instance, s bounds
	// izracunatim od te jedne instance - batch nakon toga NE re-registrira
	// element, pa bi navmesh builder svugdje osim oko prve instance "vidio"
	// prazninu. Osvjezi bounds pa ponovno registriraj element s punim opsegom.
	Set->Component->UpdateBounds();
	FNavigationSystem::UpdateComponentData(*Set->Component);
}

void UVoxelChunkRenderer::RemoveInstance(const FIntVector& Pos)
{
	FChunkRenderData* Data = ChunkData.Find(GridToChunk(Pos));
	int32* Found = nullptr;
	FChunkInstanceSet* Set = Data ? Data->FindSetWithInstance(Pos, Found) : nullptr;
	if (!Set)
	{
		return;
	}

	const int32 Removed = *Found;
	const int32 Last = Set->InstanceToGrid.Num() - 1;

	// Komponenta ima SetRemoveSwap(): zadnja instanca preuzima indeks Removed
	Set->Component->RemoveInstance(Removed);

	if (Removed != Last)
	{
		const FIntVector MovedPos = Set->InstanceToGrid[Last];
		Set->InstanceToGrid[Removed] = MovedPos;
		Set->GridToInstance[MovedPos] = Removed;
	}
	Set->InstanceToGrid.RemoveAt(Last);
	Set->GridToInstance.Remove(Pos);
}

void UVoxelChunkRenderer::SetInstanceLight(const FIntVector& Pos, TFunctionRef<void(float*)> ComputeLights)
{
	FChunkRenderData* Data = ChunkData.Find(GridToChunk(Pos));
	int32* Index = nullptr;
	FChunkInstanceSet* Set = Data ? Data->FindSetWithInstance(Pos, Index) : nullptr;
	if (!Set)
	{
		return;
	}
	float Lights[6];
	ComputeLights(Lights);
	for (int32 Face = 0; Face < 6; Face++)
	{
		Set->Component->SetCustomDataValue(*Index, 3 + Face, Lights[Face]);
	}
}

bool UVoxelChunkRenderer::SetInstanceTransform(const FIntVector& Pos, const FTransform& Transform)
{
	FChunkRenderData* Data = ChunkData.Find(GridToChunk(Pos));
	int32* Index = nullptr;
	FChunkInstanceSet* Set = Data ? Data->FindSetWithInstance(Pos, Index) : nullptr;
	if (!Set)
	{
		return false;
	}
	Set->Component->UpdateInstanceTransform(*Index, Transform, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true);
	return true;
}

bool UVoxelChunkRenderer::ResolveHit(const FHitResult& Hit, FIntVector& OutPos, EBlockType& OutType) const
{
	// ISM instanca: Hit.Item je indeks instance u pogodenoj komponenti
	const TPair<FIntPoint, FBlockVisualKey>* Key = ComponentToChunk.Find(Hit.GetComponent());
	const FChunkRenderData* Data = Key ? ChunkData.Find(Key->Key) : nullptr;
	if (!Data)
	{
		return false;
	}

	// Pogodena komponenta je ili povrsinski set tipa ili set nekog odsjecka podzemlja
	const FChunkInstanceSet* Set = Data->InstanceSets.Find(Key->Value);
	if (!Set || Set->Component.Get() != Hit.GetComponent())
	{
		Set = nullptr;
		for (const TMap<FBlockVisualKey, FChunkInstanceSet>& Sets : Data->DeepSets)
		{
			const FChunkInstanceSet* DeepSet = Sets.Find(Key->Value);
			if (DeepSet && DeepSet->Component.Get() == Hit.GetComponent())
			{
				Set = DeepSet;
				break;
			}
		}
	}
	if (!Set || !Set->InstanceToGrid.IsValidIndex(Hit.Item))
	{
		return false;
	}

	OutPos = Set->InstanceToGrid[Hit.Item];
	OutType = Key->Value.Type;
	return true;
}
