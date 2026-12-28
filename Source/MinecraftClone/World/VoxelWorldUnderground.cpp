// Alat za provjeru podzemlja (Docs/PLAN_Underground.md): voxel.slice. Testovi su u Tests/CaveTest.cpp i Tests/DeepTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku da VoxelWorld.cpp ne raste.

#include "VoxelWorld.h"
#include "ChunkGenerator.h"
#include "Async/ParallelFor.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Boja bloka na presjeku. Tipovi bez unosa dobivaju boju iz hasha, da se razlikuju. */
	FColor SliceColor(EBlockType Type)
	{
		switch (Type)
		{
		case EBlockType::Air: return FColor(255, 255, 255);
		case EBlockType::Stone: return FColor(125, 125, 125);
		case EBlockType::Dirt: return FColor(134, 96, 67);
		case EBlockType::Grass: return FColor(88, 160, 50);
		case EBlockType::Gravel: return FColor(160, 150, 170);
		case EBlockType::Andesite: return FColor(150, 155, 150);
		case EBlockType::Basalt: return FColor(70, 70, 80);
		case EBlockType::Limestone: return FColor(205, 195, 160);
		case EBlockType::Calcite: return FColor(225, 215, 235);
		case EBlockType::Cobblestone: return FColor(110, 110, 105);
		case EBlockType::Deepslate: return FColor(72, 72, 80);
		case EBlockType::CobbledDeepslate: return FColor(60, 60, 66);
		case EBlockType::Bedrock: return FColor(10, 10, 10);
		case EBlockType::Granite: return FColor(165, 110, 92);
		case EBlockType::Diorite: return FColor(200, 200, 205);
		case EBlockType::Tuff: return FColor(98, 104, 92);
		case EBlockType::CoalOre:
		case EBlockType::DeepslateCoalOre: return FColor(40, 40, 40);
		case EBlockType::IronOre:
		case EBlockType::DeepslateIronOre: return FColor(216, 175, 147);
		case EBlockType::CopperOre:
		case EBlockType::DeepslateCopperOre: return FColor(224, 115, 60);
		case EBlockType::GoldOre:
		case EBlockType::DeepslateGoldOre: return FColor(252, 238, 75);
		case EBlockType::RedstoneOre:
		case EBlockType::DeepslateRedstoneOre: return FColor(210, 20, 20);
		case EBlockType::LapisOre:
		case EBlockType::DeepslateLapisOre: return FColor(20, 40, 160);
		case EBlockType::DiamondOre:
		case EBlockType::DeepslateDiamondOre: return FColor(90, 225, 220);
		case EBlockType::EmeraldOre:
		case EBlockType::DeepslateEmeraldOre: return FColor(20, 200, 80);
		case EBlockType::OakLog:
		case EBlockType::BirchLog: return FColor(100, 75, 45);
		case EBlockType::OakLeaves:
		case EBlockType::BirchLeaves: return FColor(40, 110, 40);
		default:
		{
			const uint32 Hash = GetTypeHash((uint16)Type) * 2654435761u;
			return FColor(64 + (Hash & 127), 64 + ((Hash >> 8) & 127), 64 + ((Hash >> 16) & 127));
		}
		}
	}

	const FColor SeaColor(40, 90, 200);
	const FColor PlayerColor(255, 0, 255);

	AVoxelWorld* FindVoxelWorld(UWorld* World)
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}

	/** Headless run se nakon komande sam gasi da se log flusha; u editoru se ne gasi nista. */
	void QuitIfHeadless(UWorld* World, float Delay)
	{
		if (!GIsEditor && World)
		{
			FTimerHandle QuitHandle;
			World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
				[]() { FPlatformMisc::RequestExit(false); }), Delay, false);
		}
	}
}

/**
 * voxel.slice [x|y|z] [Z] - snimi presjek svijeta kroz igraca kao PNG u
 * Saved/VoxelSlices. Bez argumenata: okomiti rez duz osi X. "z -40" =
 * vodoravni rez na visini -40. Headless run se nakon toga sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSliceCmd(
	TEXT("voxel.slice"),
	TEXT("Snimi presjek svijeta kroz igraca kao PNG: [x|y] okomito, [z <visina>] vodoravno."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AVoxelWorld* VoxelWorld = World ? FindVoxelWorld(World) : nullptr;
			if (!VoxelWorld)
			{
				return;
			}
			const TCHAR Axis = Args.Num() > 0 && !Args[0].IsEmpty() ? FChar::ToLower(Args[0][0]) : TEXT('x');
			const int32 Level = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : -40;
			VoxelWorld->SaveSlice(Axis, Level);
			QuitIfHeadless(World, 2.0f);
		}));

FString AVoxelWorld::SaveSlice(TCHAR Axis, int32 Level)
{
	if (Axis != TEXT('x') && Axis != TEXT('y') && Axis != TEXT('z'))
	{
		UE_LOG(LogVoxelGen, Warning, TEXT("[CAVE] voxel.slice: os mora biti x, y ili z"));
		return FString();
	}

	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	const FIntVector Center = Player ? WorldToGrid(Player->GetActorLocation())
		: ChunkOrigin(SpawnCenterChunk) + FIntVector(ChunkSize / 2, ChunkSize / 2, 0);

	constexpr int32 Extent = 512;
	constexpr int32 Half = Extent / 2;
	const bool bHorizontal = Axis == TEXT('z');
	const int32 Width = Extent;
	const int32 Height = bHorizontal ? Extent : WorldHeight;
	Level = FMath::Clamp(Level, WorldMinZ, WorldMaxZ);

	// Chunkovi koje rez sijece: ucitani daju svoje podatke (s igracevim
	// izmjenama), ostali se generiraju samo za sliku
	const FIntPoint MinColumn = Axis == TEXT('y') ? FIntPoint(Center.X, Center.Y - Half) : FIntPoint(Center.X - Half, Axis == TEXT('x') ? Center.Y : Center.Y - Half);
	const FIntPoint MaxColumn = Axis == TEXT('y') ? FIntPoint(Center.X, Center.Y + Half - 1)
		: FIntPoint(Center.X + Half - 1, Axis == TEXT('x') ? Center.Y : Center.Y + Half - 1);
	const FIntPoint MinChunk = GridToChunk(MinColumn.X, MinColumn.Y);
	const FIntPoint MaxChunk = GridToChunk(MaxColumn.X, MaxColumn.Y);
	const int32 ChunksX = MaxChunk.X - MinChunk.X + 1;
	const int32 ChunksY = MaxChunk.Y - MinChunk.Y + 1;

	TArray<TArray<EBlockType>> Generated;
	Generated.SetNum(ChunksX * ChunksY);
	TArray<const TArray<EBlockType>*> ChunkBlocks;
	ChunkBlocks.SetNumZeroed(ChunksX * ChunksY);
	for (int32 Index = 0; Index < ChunkBlocks.Num(); Index++)
	{
		const FVoxelChunk* Loaded = FindChunk(MinChunk + FIntPoint(Index % ChunksX, Index / ChunksX));
		if (Loaded && Loaded->State != EChunkState::Generating)
		{
			ChunkBlocks[Index] = &Loaded->Blocks;
		}
	}
	const FChunkGenParams& Params = CachedGenParams;
	ParallelFor(ChunkBlocks.Num(), [&](int32 Index)
	{
		if (!ChunkBlocks[Index])
		{
			TArray<uint8> Biomes;
			Generated[Index] = FChunkGenerator::GenerateChunkData(Params, MinChunk + FIntPoint(Index % ChunksX, Index / ChunksX), Biomes);
			ChunkBlocks[Index] = &Generated[Index];
		}
	});

	const auto PixelAt = [&](int32 X, int32 Y, int32 Z)
	{
		const FIntPoint Chunk = GridToChunk(X, Y) - MinChunk;
		const EBlockType Type = (*ChunkBlocks[Chunk.Y * ChunksX + Chunk.X])[LocalIndex(GridToLocal(FIntVector(X, Y, Z)))];
		if (Type == EBlockType::Air && FChunkGenerator::IsSeaWater(Params, X, Y, Z))
		{
			return SeaColor;
		}
		return SliceColor(Type);
	};

	TArray<FColor> Pixels;
	Pixels.SetNumUninitialized(Width * Height);
	for (int32 Row = 0; Row < Height; Row++)
	{
		for (int32 Col = 0; Col < Width; Col++)
		{
			FIntVector Pos;
			if (bHorizontal)
			{
				// Sjever (+Y) je gore
				Pos = FIntVector(Center.X - Half + Col, Center.Y + Half - 1 - Row, Level);
			}
			else
			{
				// Vrh svijeta je gore
				const int32 Along = -Half + Col;
				Pos = Axis == TEXT('x') ? FIntVector(Center.X + Along, Center.Y, WorldMaxZ - Row)
					: FIntVector(Center.X, Center.Y + Along, WorldMaxZ - Row);
			}
			const bool bPlayer = Pos.X == Center.X && Pos.Y == Center.Y && (bHorizontal || Pos.Z == Center.Z);
			Pixels[Row * Width + Col] = bPlayer ? PlayerColor : PixelAt(Pos.X, Pos.Y, Pos.Z);
		}
	}

	TArray64<uint8> Png;
	FImageUtils::PNGCompressImageArray(Width, Height, TArrayView64<const FColor>(Pixels.GetData(), Pixels.Num()), Png);

	const FString Directory = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("VoxelSlices"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString FileName = bHorizontal
		? FString::Printf(TEXT("slice_seed%d_z%d_at_%d_%d.png"), WorldSeed, Level, Center.X, Center.Y)
		: FString::Printf(TEXT("slice_seed%d_%c_at_%d_%d.png"), WorldSeed, Axis, Center.X, Center.Y);
	const FString FullPath = Directory / FileName;
	if (!FFileHelper::SaveArrayToFile(Png, *FullPath))
	{
		UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] presjek NIJE spremljen: %s"), *FullPath);
		return FString();
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] presjek spremljen: %s (%dx%d, igrac na (%d,%d,%d) ljubicasto)"),
		*FullPath, Width, Height, Center.X, Center.Y, Center.Z);
	return FullPath;
}
