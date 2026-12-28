#include "VoxelWorldSubsystem.h"
#include "Engine/World.h"
#include "VoxelWorld.h"

AVoxelWorld* UVoxelWorldSubsystem::GetVoxelWorld(const UObject* WorldContext)
{
	const UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	const UVoxelWorldSubsystem* Subsystem = World ? World->GetSubsystem<UVoxelWorldSubsystem>() : nullptr;
	return Subsystem ? Subsystem->GetVoxelWorld() : nullptr;
}

IVoxelLevelAccessor* UVoxelWorldSubsystem::GetLevel(const UObject* WorldContext)
{
	return GetVoxelWorld(WorldContext);
}

void UVoxelWorldSubsystem::Register(AVoxelWorld* InVoxelWorld)
{
	ensureMsgf(!VoxelWorld.IsValid() || VoxelWorld == InVoxelWorld, TEXT("Vise od jednog AVoxelWorld u svijetu"));
	VoxelWorld = InVoxelWorld;
}

void UVoxelWorldSubsystem::Unregister(AVoxelWorld* InVoxelWorld)
{
	if (VoxelWorld == InVoxelWorld)
	{
		VoxelWorld = nullptr;
	}
}
