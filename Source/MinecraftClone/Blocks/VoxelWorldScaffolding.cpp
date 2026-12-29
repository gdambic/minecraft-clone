// Skela (Docs/PLAN_AllBlocks.md, dio 4e2): pod koji skela daje liku, prepisano iz bytecodea ScaffoldingBlock i
// LivingEntity.handleOnClimbable; udaljenost, tick i pad su u GroundBlock.cpp. Pod pod nogama primjenjuje
// UVoxelCharacterMovement, test je u Tests/ScaffoldTest.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

float AVoxelWorld::FindScaffoldingFloorZ(const FVector& Feet, float Radius, bool bDescending, float MinZ) const
{
	// EntityCollisionContext.isAbove(oblik, pos): stopala vise od vrha oblika - 1e-5 bloka.
	// ScaffoldingBlock.getCollisionShape: iznad pune celije i bez spustanja - vrh skele (STABLE_SHAPE,
	// lik ga dotice samo odozgo); inace, za skelu s distance != 0 i bottom i stopala iznad dna
	// celije - donja ploca od 2 piksela (UNSTABLE_SHAPE_BOTTOM); inace nista.
	const float Tolerance = 0.1f;
	const float Half = BlockSize * 0.5f;
	const FIntVector Min = WorldToGrid(FVector(Feet.X - Radius + 0.01f, Feet.Y - Radius + 0.01f, MinZ));
	const FIntVector Max = WorldToGrid(FVector(Feet.X + Radius - 0.01f, Feet.Y + Radius - 0.01f, Feet.Z));
	float Best = -MAX_flt;
	for (int32 Z = Min.Z; Z <= Max.Z; Z++)
	{
		for (int32 Y = Min.Y; Y <= Max.Y; Y++)
		{
			for (int32 X = Min.X; X <= Max.X; X++)
			{
				const FIntVector Cell(X, Y, Z);
				const EBlockType Type = GetBlockTypeAt(Cell);
				if (BehaviorByType[(uint16)Type] != EBlockBehavior::Scaffolding)
				{
					continue;
				}
				const float Bottom = (float)const_cast<AVoxelWorld*>(this)->GridToWorld(X, Y, Z).Z - Half;
				const float Top = Bottom + BlockSize;
				if (!bDescending && Feet.Z > Top - Tolerance && Top >= MinZ)
				{
					Best = FMath::Max(Best, Top);
					continue;
				}
				const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
				const uint16 State = GetBlockStateAt(Cell);
				const float Plate = Bottom + BlockSize * 2.f / 16.f;
				if (Def && Def->GetValue(State, BSP::Distance) != 0 && Def->GetValue(State, BSP::Bottom)
					&& Feet.Z > Bottom - Tolerance && Feet.Z > Plate - Tolerance && Plate >= MinZ)
				{
					Best = FMath::Max(Best, Plate);
				}
			}
		}
	}
	return Best;
}
