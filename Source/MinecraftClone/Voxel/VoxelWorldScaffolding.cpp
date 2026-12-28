// Skela (Docs/PLAN_AllBlocks.md, dio 4e2): udaljenost do oslonca, tick, pad i pod koji skela daje liku,
// prepisano iz bytecodea ScaffoldingBlock, ScaffoldingBlockItem i LivingEntity.handleOnClimbable. Pod pod
// nogama primjenjuje UVoxelCharacterMovement, test je u Tests/ScaffoldTest.cpp. Dio AVoxelWorld-a izdvojen u
// zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ScaffoldingBlock: udaljenost 7 znaci bez oslonca */
	constexpr int32 GMaxScaffoldingDistance = 7;
}

int32 AVoxelWorld::GetScaffoldingDistance(const FIntVector& Pos) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const auto DistanceOf = [this, Registry](const FIntVector& At)
	{
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(At)) : nullptr;
		return Def ? FCString::Atoi(*Def->GetStatePropertyValue(GetBlockStateAt(At), TEXT("distance"))) : GMaxScaffoldingDistance;
	};

	// Skela ispod daje svoju udaljenost; puna gornja stranica bloka ispod daje 0
	const FIntVector Below = Pos + FIntVector(0, 0, -1);
	int32 Distance = GMaxScaffoldingDistance;
	if (BehaviorByType[(uint16)GetBlockTypeAt(Below)] == EBlockBehavior::Scaffolding)
	{
		Distance = DistanceOf(Below);
	}
	else if (IsFaceSturdy(Below, FIntVector(0, 0, 1)))
	{
		return 0;
	}

	// Vodoravni susjedi redom (Direction.Plane.HORIZONTAL): susjedna skela + 1; 1 je najmanje sto moze biti
	static const FIntVector Horizontal[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
	for (const FIntVector& Direction : Horizontal)
	{
		const FIntVector Neighbor = Pos + Direction;
		if (BehaviorByType[(uint16)GetBlockTypeAt(Neighbor)] != EBlockBehavior::Scaffolding)
		{
			continue;
		}
		Distance = FMath::Min(Distance, DistanceOf(Neighbor) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

bool AVoxelWorld::IsScaffoldingBottom(const FIntVector& Pos, int32 Distance) const
{
	// ScaffoldingBlock.isBottom: distance > 0 i blok ispod nije skela
	return Distance > 0 && BehaviorByType[(uint16)GetBlockTypeAt(Pos + FIntVector(0, 0, -1))] != EBlockBehavior::Scaffolding;
}

void AVoxelWorld::TickScaffolding(const FIntVector& Pos, uint16 State)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	// ScaffoldingBlock.tick: nova udaljenost i bottom. Na 7 skela koja je vec bila na 7 postane blok
	// koji pada (FallingBlockEntity.fall), a ostala se razbije s plijenom (destroyBlock(pos, true))
	const int32 Distance = GetScaffoldingDistance(Pos);
	uint16 NewState = Def->WithStatePropertyValue(State, TEXT("distance"), FString::FromInt(Distance));
	NewState = Def->WithStatePropertyValue(NewState, TEXT("bottom"), IsScaffoldingBottom(Pos, Distance) ? TEXT("true") : TEXT("false"));
	if (Distance == GMaxScaffoldingDistance)
	{
		if (FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("distance"))) == GMaxScaffoldingDistance)
		{
			SetBlockStateAt(Pos, NewState);
			StartFalling(Pos);
		}
		else
		{
			DestroyBlockAt(Pos, /*bDropItems=*/true);
		}
		return;
	}
	if (NewState != State)
	{
		// setBlock s obavijesti susjedima: njihov updateShape im zakaze tick
		SetBlockStateAt(Pos, NewState);
		NotifyNeighborsChanged(Pos);
	}
}

float AVoxelWorld::FindScaffoldingFloorZ(const FVector& Feet, float Radius, bool bDescending, float MinZ) const
{
	// EntityCollisionContext.isAbove(oblik, pos): stopala vise od vrha oblika - 1e-5 bloka.
	// ScaffoldingBlock.getCollisionShape: iznad pune celije i bez spustanja - vrh skele (STABLE_SHAPE,
	// lik ga dotice samo odozgo); inace, za skelu s distance != 0 i bottom i stopala iznad dna
	// celije - donja ploca od 2 piksela (UNSTABLE_SHAPE_BOTTOM); inace nista.
	const float Tolerance = 0.1f;
	const float Half = BlockSize * 0.5f;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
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
				if (Def && Def->GetStatePropertyValue(State, TEXT("distance")) != TEXT("0") && Def->GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true")
					&& Feet.Z > Bottom - Tolerance && Feet.Z > Plate - Tolerance && Plate >= MinZ)
				{
					Best = FMath::Max(Best, Plate);
				}
			}
		}
	}
	return Best;
}
