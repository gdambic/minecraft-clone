// Pristup svijetu kroz UWorldSubsystem (Docs/PLAN_Refactoring.md, korak 5): AVoxelWorld se prijavi pri inicijalizaciji
// i odjavi na kraju igre, a ostatak igre ga dohvaca ovdje umjesto pretrage actora.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "VoxelWorldSubsystem.generated.h"

class AVoxelWorld;
class IVoxelLevelAccessor;

UCLASS()
class MINECRAFTCLONE_API UVoxelWorldSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Svijet mape u kojoj je WorldContext; nullptr dok se svijet ne prijavi */
	static AVoxelWorld* GetVoxelWorld(const UObject* WorldContext);

	/** Isti svijet kroz sucelje za citanje i pisanje */
	static IVoxelLevelAccessor* GetLevel(const UObject* WorldContext);

	AVoxelWorld* GetVoxelWorld() const { return VoxelWorld.Get(); }

	void Register(AVoxelWorld* InVoxelWorld);
	void Unregister(AVoxelWorld* InVoxelWorld);

private:
	TWeakObjectPtr<AVoxelWorld> VoxelWorld;
};
