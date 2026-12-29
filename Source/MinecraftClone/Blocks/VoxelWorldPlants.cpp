// Biljke (Docs/PLAN_AllBlocks.md, korak 6): nasumicni pomak modela (OffsetType) i doba dana (voxel.time). Ponasanja
// lisca, sadnica, trave, cvijeca, dvostrukih biljaka i oko-cvijeta su u LeavesBlock.cpp i VegetationBlock.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku; testovi su u Tests/LeafTest.cpp i Tests/PlantTest.cpp.

#include "VoxelWorld.h"
#include "VegetationBlock.h"
#include "GameClockSubsystem.h"
#include "BlockRegistry.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

namespace
{
	/** Mth.getSeed: (long)(x * 3129871) ^ (long)z * 116129781L ^ (long)y, pa l * l * 42317861L + l * 11L, >> 16 */
	int64 McSeed(int32 X, int32 Y, int32 Z)
	{
		const int64 Start = (int64)(int32)((uint32)X * 3129871u) ^ ((int64)Z * 116129781LL) ^ (int64)Y;
		const uint64 U = (uint64)Start;
		return (int64)(U * U * 42317861ull + U * 11ull) >> 16;
	}
}

/**
 * voxel.time [ticks] - ispisi ili postavi doba dana u tickovima (kao Minecraftov /time set; 0 jutro, 13000 noc)
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTimeCmd(
	TEXT("voxel.time"),
	TEXT("Doba dana u tickovima (24000 po danu): bez argumenta ispise, s brojem postavi. Oko-cvijet je otvoren od 12600 do 23401."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(World))
			{
				if (Args.Num() > 0)
				{
					Clock->SetDayTime(FCString::Atoi64(*Args[0]));
				}
				UE_LOG(LogVoxelBlocks, Log, TEXT("[PLANT] doba dana %lld (u danu %lld)"), Clock->GetDayTime(), Clock->GetDayTime() % 24000);
			}
		}));

FVector AVoxelWorld::GetBlockOffset(const FBlockDefinition& Def, const FIntVector& Pos) const
{
	if (Def.OffsetType == 0)
	{
		return FVector::ZeroVector;
	}
	// BlockBehaviour.Properties.offsetType (provjereno u bytecodeu): seed iz Minecraftovih x i z (nasi X i Y),
	// visina 0; dijeljenje s 15 u floatu, ostalo u doubleu
	const int64 Seed = McSeed(Pos.X, 0, Pos.Y);
	const double MaxHorizontal = Def.MaxHorizontalOffset;
	const auto Horizontal = [MaxHorizontal](int64 Bits)
	{
		return FMath::Clamp(((double)((float)(Bits & 15) / 15.f) - 0.5) * 0.5, -MaxHorizontal, MaxHorizontal);
	};
	const double X = Horizontal(Seed);
	const double Z = Horizontal(Seed >> 8);
	const double Y = Def.OffsetType == 2 ? ((double)((float)((Seed >> 4) & 15) / 15.f) - 1.0) * (double)Def.MaxVerticalOffset : 0.0;
	// Minecraftovi x, y (gore), z su nasi X, Z, Y
	return FVector(X, Z, Y) * BlockSize;
}

bool AVoxelWorld::IsEyeblossomOpenTime() const
{
	return FEyeblossomBlock::IsOpenTime(GetDayTime());
}
