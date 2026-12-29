// Spremnici (Docs/PLAN_AllBlocks.md, korak 7, dio 7a): skrinja (ChestBlock, ChestRenderer) i bacva (BarrelBlock).
// Prepisano iz bytecodea 1.21.11. Ovdje su blokovi ciji se sadrzaj otvara (ChestBlock.combine), otvaranje i zatvaranje
// (startOpen, stopOpen; zvuk, poklopac i svojstvo open su u BlockEntity.cpp) i poklopac skrinje u svijetu; test je u
// Tests/ChestTest.cpp. Polja otvorenog spremnika su u UInventoryComponent, a prozor je UContainerScreenWidget.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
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

ABlockPartActor* AVoxelWorld::GetChestLidActor(const FIntVector& Pos) const
{
	const TWeakObjectPtr<ABlockPartActor>* Actor = ChestLidActors.Find(Pos);
	return Actor ? Actor->Get() : nullptr;
}

void AVoxelWorld::UpdateChestLid(const FIntVector& Pos)
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FChestBlockEntity* Chest = Found ? CastBlockEntity<FChestBlockEntity>(Found->Get()) : nullptr;
	const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Chest && Chest->Type == Type && Chunk && Chunk->bVisualsBuilt
		? Registry->GetBlockDefinition(Type) : nullptr;
	const uint16 State = GetBlockStateAt(Pos);
	TWeakObjectPtr<ABlockPartActor>* Existing = ChestLidActors.Find(Pos);
	// Podignut poklopac (stanje lid=open) crta zaseban mesh, a instanca bloka tada ima samo donji dio
	if (!Def || !Def->HasProperty(BSP::ChestLid) || Def->GetValue(State, BSP::ChestLid) != EChestLid::Open)
	{
		if (Existing && Existing->IsValid())
		{
			(*Existing)->Destroy();
		}
		ChestLidActors.Remove(Pos);
		return;
	}

	// Mesh poklopca po vrsti skrinje (jednostruka, lijeva, desna), u prostoru sarke
	const FString Kind = BSP::GetValueName(BSP::ChestType, Def->GetValue(State, BSP::ChestType));
	const FName MeshKey(*FString::Printf(TEXT("%s_%s"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type), *Kind));
	UStaticMesh* Mesh = ChestLidMeshes.FindRef(MeshKey);
	const int32* ModelIndex = Def->ModelIndexByName.Find(Kind + TEXT("_lid"));
	const FBlockAssets* Assets = BlockAssetCache.Find(Type);
	if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
	{
		FBlockModel Model = *Def->Models[*ModelIndex];
		const FVector3f Shift = FVector3f(8.f) - Def->ChestLidPivot;
		for (FBlockModelQuad& Quad : Model.Quads)
		{
			for (FVector3f& Position : Quad.Positions)
			{
				Position += Shift;
			}
		}
		Mesh = BlockModel::BuildStaticMesh(this, FName(*FString::Printf(TEXT("SM_ChestLid_%s"), *MeshKey.ToString())), Model,
			Assets->Material, FBox(FVector(-BlockSize), FVector(BlockSize)), BlockSize);
		ChestLidMeshes.Add(MeshKey, Mesh);
	}
	ABlockPartActor* Actor = Existing ? Existing->Get() : nullptr;
	if (!Actor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Actor = GetWorld()->SpawnActor<ABlockPartActor>(ABlockPartActor::StaticClass(), FTransform(GridToWorld(Pos.X, Pos.Y, Pos.Z)), Params);
		ChestLidActors.Add(Pos, Actor);
	}
	if (Actor && Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Actor->SetPartMesh(Mesh);
	}
}

void AVoxelWorld::UpdateChestLidVisuals(float Partial)
{
	if (!Registry || ChestLidActors.Num() == 0)
	{
		return;
	}
	const auto LerpOpenness = [this, Partial](const FIntVector& At)
	{
		const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(At);
		const FChestBlockEntity* Chest = Found ? CastBlockEntity<FChestBlockEntity>(Found->Get()) : nullptr;
		return Chest ? FMath::Lerp(Chest->PrevOpenness, Chest->Openness, Partial) : 0.f;
	};
	for (const TPair<FIntVector, TWeakObjectPtr<ABlockPartActor>>& Pair : ChestLidActors)
	{
		ABlockPartActor* Actor = Pair.Value.Get();
		const EBlockType Type = GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Actor ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def || Def->Behavior != EBlockBehavior::Chest)
		{
			continue;
		}
		const uint16 State = GetBlockStateAt(Pair.Key);
		// ChestBlock.opennessCombiner: dvostruka skrinja uzima vecu otvorenost polovica
		float Open = LerpOpenness(Pair.Key);
		if (Def->GetValue(State, BSP::ChestType) != EChestType::Single)
		{
			Open = FMath::Max(Open, LerpOpenness(Pair.Key + FChestBlock::GetConnectedDirection(*Def, State)));
		}
		// ChestRenderer.submit: 1 - (1 - o)^3; ChestModel.setupAnim: poklopac i brava xRot = -o * pi/2
		Open = 1.f - (1.f - Open) * (1.f - Open) * (1.f - Open);
		const float Angle = -Open * UE_HALF_PI;
		const float C = FMath::Cos(Angle);
		const float S = FMath::Sin(Angle);
		// Zakret oko Minecraftove osi x (istok) u nasim osima, gdje je Minecraftov y nas Z, a z nas Y:
		// Y' = cY + sZ, Z' = -sY + cZ
		const FQuat LidRotation(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		const FTransform Instance = GetBlockInstanceTransform(Pair.Key, Type, State);
		const FVector Pivot = BlockModel::McToLocal(Def->ChestLidPivot, BlockSize);
		Actor->SetActorLocationAndRotation(Instance.GetLocation() + Instance.GetRotation().RotateVector(Pivot),
			Instance.GetRotation() * LidRotation);
	}
}
