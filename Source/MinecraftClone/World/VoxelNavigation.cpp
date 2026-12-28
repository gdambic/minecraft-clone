#include "VoxelNavigation.h"
#include "VoxelWorldSubsystem.h"
#include "VoxelWorld.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"

UNavArea_Water::UNavArea_Water()
{
	DefaultCost = 20.f;
	DrawColor = FColor(40, 90, 220);
}

UNavFilter_NoWater::UNavFilter_NoWater()
{
	FNavigationFilterArea Water;
	Water.AreaClass = UNavArea_Water::StaticClass();
	Water.bIsExcluded = true;
	Areas.Add(Water);
}

namespace
{
	/** A/B provjera popravka: 0 = mobovi se ponasaju kao prije faze 5 (voda dopustena) */
	TAutoConsoleVariable<int32> CVarMobsAvoidWater(
		TEXT("voxel.mobs.avoidwater"), 1,
		TEXT("1 = mobovi ne ulaze u more (navmesh filter i cilj lutanja), 0 = iskljuceno za usporedbu"));
}

bool VoxelNav::IsOverSea(const UObject* WorldContext, const FVector& Location)
{
	if (CVarMobsAvoidWater.GetValueOnGameThread() == 0)
	{
		return false;
	}
	const AVoxelWorld* VoxelWorld = UVoxelWorldSubsystem::GetVoxelWorld(WorldContext);
	float SurfaceZ = 0.f;
	return VoxelWorld && VoxelWorld->GetSeaSurfaceAt(Location, SurfaceZ);
}

TSubclassOf<UNavigationQueryFilter> VoxelNav::FilterFor(const APawn* Pawn)
{
	if (CVarMobsAvoidWater.GetValueOnGameThread() == 0 || (Pawn && IsOverSea(Pawn, Pawn->GetActorLocation())))
	{
		return nullptr;
	}
	return UNavFilter_NoWater::StaticClass();
}
