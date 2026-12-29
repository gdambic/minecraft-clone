// Zvono (Docs/PLAN_AllBlocks.md, korak 9, dio 9e): BellRenderer i BellModel, prepisano iz bytecodea 1.21.11. Zvonjava je
// u BellBlock.cpp, ljuljanje u sadrzaju bloka (FBellBlockEntity, BlockEntity.cpp). Okvir je model bloka, a tijelo je u
// modelu stanja shaking=false; dok se ljulja, blok je u stanju shaking=true (nije Minecraftovo) i tijelo crta
// ABlockPartActor. Test je Tests/BellTest.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

namespace
{
	/**
	 * BellModel.setupAnim: kut sin(t / pi) / (4 + t / 3); udarac sa sjevera xRot = -kut, s juga xRot = kut, s istoka
	 * zRot = -kut, sa zapada zRot = kut (ModelPart.translateAndRotate, rotationZYX). Minecraftove osi u nasima: x je X,
	 * y je Z, z je Y.
	 */
	FQuat BellBodyRotation(const FIntVector& Direction, float Ticks)
	{
		const float Angle = FMath::Sin(Ticks / UE_PI) / (4.f + Ticks / 3.f);
		float XRot = 0.f;
		float ZRot = 0.f;
		if (Direction == FIntVector(0, -1, 0))
		{
			XRot = -Angle;
		}
		else if (Direction == FIntVector(0, 1, 0))
		{
			XRot = Angle;
		}
		else if (Direction == FIntVector(1, 0, 0))
		{
			ZRot = -Angle;
		}
		else if (Direction == FIntVector(-1, 0, 0))
		{
			ZRot = Angle;
		}
		if (XRot != 0.f)
		{
			// Oko Minecraftove osi x: y' = cy - sz, z' = sy + cz; nasi Y' = cY + sZ, Z' = -sY + cZ
			const float C = FMath::Cos(XRot), S = FMath::Sin(XRot);
			return FQuat(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		}
		if (ZRot != 0.f)
		{
			// Oko Minecraftove osi z: x' = cx - sy, y' = sx + cy; nasi X' = cX - sZ, Z' = sX + cZ
			const float C = FMath::Cos(ZRot), S = FMath::Sin(ZRot);
			return FQuat(FMatrix(FVector(C, 0., S), FVector(0., 1., 0.), FVector(-S, 0., C), FVector::ZeroVector));
		}
		return FQuat::Identity;
	}
}

ABlockPartActor* AVoxelWorld::GetBellBodyActor(const FIntVector& Pos) const
{
	const TWeakObjectPtr<ABlockPartActor>* Actor = BellBodyActors.Find(Pos);
	return Actor ? Actor->Get() : nullptr;
}

void AVoxelWorld::UpdateBellBody(const FIntVector& Pos)
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FBellBlockEntity* Bell = Found ? CastBlockEntity<FBellBlockEntity>(Found->Get()) : nullptr;
	const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Bell && Bell->bShaking && Bell->Type == Type && Chunk && Chunk->bVisualsBuilt
		? Registry->GetBlockDefinition(Type) : nullptr;
	TWeakObjectPtr<ABlockPartActor>* Existing = BellBodyActors.Find(Pos);
	if (!Def)
	{
		if (Existing && Existing->IsValid())
		{
			(*Existing)->Destroy();
		}
		BellBodyActors.Remove(Pos);
		return;
	}
	// Okvir bez tijela; tijelo je zaseban mesh u prostoru tocke ljuljanja
	UStaticMesh* Mesh = BellBodyMeshes.FindRef(Type);
	const int32* ModelIndex = Def->ModelIndexByName.Find(TEXT("body"));
	const FBlockAssets* Assets = BlockAssetCache.Find(Type);
	if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
	{
		FBlockModel Model = *Def->Models[*ModelIndex];
		const FVector3f Shift = FVector3f(8.f) - Def->BellPivot;
		for (FBlockModelQuad& Quad : Model.Quads)
		{
			for (FVector3f& Position : Quad.Positions)
			{
				Position += Shift;
			}
		}
		Mesh = BlockModel::BuildStaticMesh(this, FName(*FString::Printf(TEXT("SM_BellBody_%s"),
			*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type))), Model, Assets->Material,
			FBox(FVector(-BlockSize), FVector(BlockSize)), BlockSize);
		BellBodyMeshes.Add(Type, Mesh);
	}
	ABlockPartActor* Actor = Existing ? Existing->Get() : nullptr;
	if (!Actor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Pivot = GridToWorld(Pos.X, Pos.Y, Pos.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Actor = GetWorld()->SpawnActor<ABlockPartActor>(ABlockPartActor::StaticClass(), FTransform(Pivot), Params);
		BellBodyActors.Add(Pos, Actor);
	}
	if (Actor && Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Actor->SetPartMesh(Mesh);
	}
}

void AVoxelWorld::UpdateBellVisuals(float Partial)
{
	if (!Registry || BellBodyActors.Num() == 0)
	{
		return;
	}
	for (const TPair<FIntVector, TWeakObjectPtr<ABlockPartActor>>& Pair : BellBodyActors)
	{
		ABlockPartActor* Actor = Pair.Value.Get();
		const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pair.Key);
		const FBellBlockEntity* Bell = Found ? CastBlockEntity<FBellBlockEntity>(Found->Get()) : nullptr;
		const FBlockDefinition* Def = Actor && Bell ? Registry->GetBlockDefinition(Bell->Type) : nullptr;
		if (!Def)
		{
			continue;
		}
		// BellRenderer.extractRenderState: ticks + partialTick; tijelo se ne okrece po smjeru zvona
		const FVector Pivot = GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Actor->SetActorLocationAndRotation(Pivot, BellBodyRotation(Bell->ClickDirection, (float)Bell->Ticks + Partial));
	}
}
