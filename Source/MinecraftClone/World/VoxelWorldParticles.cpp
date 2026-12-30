// Cestice blokova po Minecraftu (Docs/PLAN_Torches.md): plamen i dim baklje,
// iskre kostanog brasna (Docs/PLAN_AllBlocks.md, dio 6c) i spore cvijeta spora
// (dio 6e). Koji blok i koliko cesto ispusta cestice ponavlja ClientLevel.animateTick;
// gibanje i prikaz su u UBlockParticleComponent. Dio AVoxelWorld-a.

#include "VoxelWorld.h"
#include "BlockBehavior.h"
#include "BlockParticleComponent.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "VoxelConstants.h"

using namespace VoxelGrid;

namespace
{
	/** ClientLevel.animateTick: toliko nasumicnih celija po ticku, jednom u dometu 16 i jednom u dometu 32 */
	constexpr int32 AnimateSamplesPerTick = 667;

	TAutoConsoleVariable<int32> CVarVoxelParticles(
		TEXT("voxel.particles"), 1,
		TEXT("Cestice blokova (plamen i dim baklje): 1 = ukljuceno, 0 = iskljuceno."));
}

bool AVoxelWorld::AnimateBlock(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	return BlockBehaviorByType[(uint16)Type]->AnimateTick(*this, Pos, GetBlockStateAt(Pos), Particles->GetRandom());
}

int32 AVoxelWorld::AnimateTickAround(const FIntVector& Center)
{
	// ClientLevel.animateTick: 667 puta po jedna nasumicna celija u dometu 16 i
	// u dometu 32. Pomak po osi je nextInt(domet) - nextInt(domet), pa su
	// celije blize igracu cesce na redu.
	FRandomStream& ParticleRandom = Particles->GetRandom();
	int32 Animated = 0;
	for (int32 Sample = 0; Sample < AnimateSamplesPerTick; Sample++)
	{
		for (const int32 Range : { 16, 32 })
		{
			const FIntVector Offset(
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range),
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range),
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range));
			Animated += AnimateBlock(Center + Offset) ? 1 : 0;
		}
	}
	return Animated;
}

void AVoxelWorld::StepParticleTick()
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player || !bAssetCacheReady || CVarVoxelParticles.GetValueOnGameThread() == 0)
	{
		return;
	}
	Particles->EnsureComponents();
	StepBlockParticles();
	AnimateTickAround(WorldToGrid(Player->GetActorLocation() + FVector(BlockSize * 0.5f)));
}

void AVoxelWorld::StepBlockParticles()
{
	Particles->StepTick([this](const FIntVector& Cell) { return IsFullCube(GetBlockTypeAt(Cell)); });
}

void AVoxelWorld::UpdateBlockParticles(float Partial)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player || !bAssetCacheReady)
	{
		return;
	}
	if (CVarVoxelParticles.GetValueOnGameThread() == 0)
	{
		if (Particles->GetTotalCount() > 0)
		{
			Particles->Reset();
			Particles->UpdateVisuals(0.f);
		}
		return;
	}
	Particles->EnsureComponents();
	Particles->UpdateVisuals(Partial);
}

void AVoxelWorld::AddParticle(int32 Kind, const FVector& Position, const FVector& Velocity)
{
	Particles->AddParticle(Kind, Position, Velocity);
}

int32 AVoxelWorld::GetParticleCount(int32 Kind) const
{
	return Particles->GetCount(Kind);
}

FRandomStream& AVoxelWorld::GetParticleRandom() const
{
	return Particles->GetRandom();
}
