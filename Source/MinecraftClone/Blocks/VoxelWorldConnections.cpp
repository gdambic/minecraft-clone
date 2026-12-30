// Stanje po susjedima (Minecraftov updateShape): svijet zove UpdateShape klase ponasanja (Docs/PLAN_Refactoring.md,
// korak 7); ograda, zid, staklena ploca, resetke i stepenice su u CrossCollisionBlock.cpp i StairBlock.cpp. Testovi su u
// Tests/ConnectTest.cpp, Tests/StairTest.cpp i Tests/DoorTest.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockBehavior.h"
#include "BlockModel.h"
#include "BlockRegistry.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

bool AVoxelWorld::IsClimbableAt(const FIntVector& Pos, FIntVector* OutFacing) const
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	if (Registry->HasBlockTag(Type, TEXT("climbable")))
	{
		if (OutFacing)
		{
			*OutFacing = Def->GetFacing(State);
			// Povijusa nema facing: zid je iza prve vodoravne stranice koju ima
			if (Def->Behavior == EBlockBehavior::Vine)
			{
				// Redom sjever, istok, jug, zapad (Minecraftov sjever je -z, kod nas -Y)
				static const FIntVector Sides[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
				for (const FIntVector& Side : Sides)
				{
					if (Def->GetValue(State, *BSP::BySide(Side)))
					{
						*OutFacing = Side * -1;
						break;
					}
				}
			}
		}
		return true;
	}
	// trapdoorUsableAsLadder: otvoren poklopac, ispod ljestve istog smjera
	if (Def->Behavior == EBlockBehavior::Trapdoor && Def->GetValue(State, BSP::Open))
	{
		const FIntVector Below = Pos + FIntVector(0, 0, -1);
		const FBlockDefinition* BelowDef = Registry->GetBlockDefinition(GetBlockTypeAt(Below));
		if (BelowDef && BelowDef->Behavior == EBlockBehavior::Ladder && BelowDef->GetFacing(GetBlockStateAt(Below)) == Def->GetFacing(State))
		{
			if (OutFacing)
			{
				*OutFacing = Def->GetFacing(State);
			}
			return true;
		}
	}
	return false;
}

bool AVoxelWorld::IsModelPassable(const FBlockDefinition& Def, int32 ModelIndex) const
{
	if (!Def.bHasCollision)
	{
		return true;
	}
	// Model kojem stanja imaju praznu Minecraftovu koliziju (otvorena vrata ograde)
	for (int32 State = 0; State < Def.StateCollision.Num(); State++)
	{
		if (Def.GetStateModel(State) == ModelIndex)
		{
			return Def.StateCollision[State].Num() == 0;
		}
	}
	return false;
}

uint16 AVoxelWorld::GetConnectedState(const FIntVector& Pos, EBlockType Type, uint16 State) const
{
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return State;
	}
	return Def->GetBehavior().UpdateShape(*this, Pos, State).State;
}

void AVoxelWorld::UpdateConnections(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);
	// Klasa ponasanja moze dati i drugu vrstu ili zrak (FBlockBehavior::UpdateShape)
	const FBlockCellState Shape = BlockBehaviorByType[(uint16)Type]->UpdateShape(*this, Pos, State);
	if (Shape.Type == EBlockType::Air)
	{
		DestroyBlockAt(Pos, /*bDropItems=*/true);
		return;
	}
	if (Shape.Type != Type)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Shape.Type, Shape.State);
		return;
	}
	const uint16 Connected = Shape.State;
	if (Connected != State && SetBlockStateAt(Pos, Connected))
	{
		// Promjena oblika javlja se susjedima (zid ispod ovisi o stupu ovog zida)
		NotifyNeighborsChanged(Pos);
	}
}
