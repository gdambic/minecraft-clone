// Spremnici (Docs/PLAN_AllBlocks.md, korak 7, dio 7a): skrinja (ChestBlock, ChestRenderer) i bacva (BarrelBlock).
// Prepisano iz bytecodea 1.21.11. Ovdje su blokovi ciji se sadrzaj otvara (ChestBlock.combine), otvaranje i zatvaranje
// (startOpen, stopOpen; zvuk, poklopac i svojstvo open su u BlockEntity.cpp) i poklopac skrinje u svijetu; test je u
// Tests/ChestTest.cpp. Polja otvorenog spremnika vodi FChestMenu, a prozor je UContainerScreenWidget.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "VoxelChunkRenderer.h"
#include "ContainerBlock.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;
namespace BSP = BlockStateProperties;

bool AVoxelWorld::GetContainerPositions(const FIntVector& Pos, TArray<FIntVector>& OutPositions) const
{
	OutPositions.Reset();
	const EBlockType Type = GetBlockTypeAt(Pos);
	const EBlockBehavior Behavior = BehaviorByType[(uint16)Type];
	if (Behavior == EBlockBehavior::Barrel)
	{
		OutPositions.Add(Pos);
		return true;
	}
	const FBlockDefinition* Def = Registry && Behavior == EBlockBehavior::Chest ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	// ChestBlock.isChestBlockedAt: iznad skrinje je vodic redstonea (puna kocka; macka se ne gleda, macaka nema)
	const auto IsBlocked = [this](const FIntVector& At)
	{
		return Registry->HasBlockTag(GetBlockTypeAt(At + FIntVector(0, 0, 1)), TEXT("redstone_conductor"));
	};
	if (IsBlocked(Pos))
	{
		return false;
	}

	// DoubleBlockCombiner.combineWithNeigbour: par je skrinja iste vrste i smjera, druga polovica; prva
	// (FIRST, gornjih 27 polja) je desna polovica
	const uint16 State = GetBlockStateAt(Pos);
	const EChestType ChestType = Def->GetValue(State, BSP::ChestType);
	if (ChestType != EChestType::Single)
	{
		const FIntVector Other = Pos + FChestBlock::GetConnectedDirection(*Def, State);
		const uint16 OtherState = GetBlockStateAt(Other);
		const EChestType OtherType = Def->GetValue(OtherState, BSP::ChestType);
		if (FChestBlock::CanConnectTo(*this, Type, GetBlockTypeAt(Other)) && OtherType != EChestType::Single && OtherType != ChestType
			&& Def->GetFacing(OtherState) == Def->GetFacing(State))
		{
			if (IsBlocked(Other))
			{
				return false;
			}
			OutPositions.Add(ChestType == EChestType::Right ? Pos : Other);
			OutPositions.Add(ChestType == EChestType::Right ? Other : Pos);
			return true;
		}
	}
	OutPositions.Add(Pos);
	return true;
}

void AVoxelWorld::StartOpenContainer(const TArray<FIntVector>& Positions)
{
	for (const FIntVector& Pos : Positions)
	{
		if (FContainerBlockEntity* Container = CastBlockEntity<FContainerBlockEntity>(GetBlockEntity(Pos)))
		{
			Container->StartOpen(*this, Pos);
		}
	}
}

void AVoxelWorld::StopOpenContainer(const TArray<FIntVector>& Positions)
{
	for (const FIntVector& Pos : Positions)
	{
		if (FContainerBlockEntity* Container = CastBlockEntity<FContainerBlockEntity>(GetBlockEntity(Pos, /*bCreate=*/false)))
		{
			Container->StopOpen(*this, Pos);
		}
	}
}

bool AVoxelWorld::IsContainerOpen(const FIntVector& Pos) const
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FContainerBlockEntity* Container = Found ? CastBlockEntity<FContainerBlockEntity>(Found->Get()) : nullptr;
	return Container && Container->IsOpen();
}

float AVoxelWorld::GetChestLidOpenness(const FIntVector& Pos) const
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FChestBlockEntity* Chest = Found ? CastBlockEntity<FChestBlockEntity>(Found->Get()) : nullptr;
	return Chest ? Chest->Openness : 0.f;
}

