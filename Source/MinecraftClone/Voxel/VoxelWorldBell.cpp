// Zvono (Docs/PLAN_AllBlocks.md, korak 9, dio 9e): BellBlock, BellBlockEntity, BellRenderer i BellModel, prepisano iz
// bytecodea 1.21.11. Postavljanje je u PlaceItemInCell, oslonac u CanBlockSurvive; ovdje su zvonjava (onHit, isProperHit,
// attemptToRing), ljuljanje tijela (clientTick, setupAnim) i prijelaz izmedu jednog i dva zida (updateShape); test je u Tests/BellTest.cpp.
// Signal (redstone), prepad (raideri) i projektili ne postoje u igri. Okvir je model bloka, a tijelo je u modelu stanja
// shaking=false; dok se ljulja, blok je u stanju shaking=true (nije Minecraftovo) i tijelo crta ABlockPartActor.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** BellBlockEntity.DURATION: ljuljanje traje 50 tickova */
	constexpr int32 GBellDuration = 50;

	/** BellBlock.isProperHit: klik iznad ove visine u bloku (0..1) ne zvoni */
	constexpr double GBellMaxHitHeight = 0.8123999834060669;

	/** Glavna os vektora kao jedinicni smjer (stranica pogotka iz normale) */
	FIntVector DominantDirection(const FVector& Normal)
	{
		const FVector Abs = Normal.GetAbs();
		if (Abs.GetMax() < KINDA_SMALL_NUMBER)
		{
			return FIntVector::ZeroValue;
		}
		if (Abs.X >= Abs.Y && Abs.X >= Abs.Z)
		{
			return FIntVector(Normal.X > 0. ? 1 : -1, 0, 0);
		}
		if (Abs.Y >= Abs.Z)
		{
			return FIntVector(0, Normal.Y > 0. ? 1 : -1, 0);
		}
		return FIntVector(0, 0, Normal.Z > 0. ? 1 : -1);
	}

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

bool AVoxelWorld::RingBellAt(const FIntVector& Pos, const FVector& HitLocation, const FVector& HitNormal)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	// BellBlock.isProperHit(state, getDirection, location.y - pos.y): ne odozgo ni odozdo, ne iznad 0.8124 bloka; pod zvoni
	// po osi facing, zid po drugoj vodoravnoj osi, strop sa svake strane
	const FIntVector Direction = DominantDirection(HitNormal);
	const double HitHeight = (HitLocation.Z - GridToWorld(Pos.X, Pos.Y, Pos.Z).Z) / BlockSize + 0.5;
	if (Direction == FIntVector::ZeroValue || Direction.Z != 0 || HitHeight > GBellMaxHitHeight)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	const FString Attachment = Def->GetStatePropertyValue(State, TEXT("attachment"));
	const FIntVector Facing = Def->GetFacing(State);
	const bool bSameAxis = (Facing.X != 0) == (Direction.X != 0);
	const bool bProper = Attachment == TEXT("ceiling") || (Attachment == TEXT("floor") ? bSameAxis : !bSameAxis);
	if (!bProper)
	{
		return false;
	}
	AttemptToRingBell(Pos, Direction);
	return true;
}

bool AVoxelWorld::AttemptToRingBell(const FIntVector& Pos, const FIntVector& Direction)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (BehaviorByType[(uint16)Type] != EBlockBehavior::Bell)
	{
		return false;
	}
	// BellBlockEntity.onHit i triggerEvent: smjer udarca, ljuljanje (iznova od nule ako vec traje)
	FBellSwing& Swing = BellSwings.FindOrAdd(Pos);
	Swing.Ticks = 0;
	Swing.Direction = Direction;
	StartBellBody(Pos, Swing);
	// Level.playSound(BELL_BLOCK, BLOCKS, 2.0, 1.0)
	PlayEventSoundAt(Pos, TEXT("block.bell.use"), 2.f, 1.f);
	return true;
}

ABlockPartActor* AVoxelWorld::GetBellBodyActor(const FIntVector& Pos) const
{
	const FBellSwing* Swing = BellSwings.Find(Pos);
	return Swing ? Swing->Actor.Get() : nullptr;
}

void AVoxelWorld::TickBells()
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	for (auto It = BellSwings.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = It.Key();
		FBellSwing& Swing = It.Value();
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;

		// BellBlockEntity.tick: ticks raste dok se ljulja, na 50 ljuljanje stane
		Swing.Ticks++;
		if (!Def || Swing.Ticks >= GBellDuration)
		{
			if (Def)
			{
				SetBlockStateAt(Pos, Def->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("shaking"), TEXT("false")));
			}
			if (Swing.Actor.IsValid())
			{
				Swing.Actor->Destroy();
			}
			It.RemoveCurrent();
			continue;
		}
		StartBellBody(Pos, Swing);
	}
}

void AVoxelWorld::StartBellBody(const FIntVector& Pos, FBellSwing& Swing)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	// Okvir bez tijela; tijelo je zaseban mesh u prostoru tocke ljuljanja
	const uint16 State = GetBlockStateAt(Pos);
	const uint16 Wanted = Def->WithStatePropertyValue(State, TEXT("shaking"), TEXT("true"));
	if (Wanted != State)
	{
		SetBlockStateAt(Pos, Wanted);
	}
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
	if (!Swing.Actor.IsValid())
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		const FVector Pivot = GridToWorld(Pos.X, Pos.Y, Pos.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Swing.Actor = GetWorld()->SpawnActor<ABlockPartActor>(ABlockPartActor::StaticClass(), FTransform(Pivot), Params);
	}
	if (Swing.Actor.IsValid() && Swing.Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Swing.Actor->SetPartMesh(Mesh);
	}
}

void AVoxelWorld::UpdateBellVisuals(float Partial)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry || BellSwings.Num() == 0)
	{
		return;
	}
	for (TPair<FIntVector, FBellSwing>& Pair : BellSwings)
	{
		ABlockPartActor* Actor = Pair.Value.Actor.Get();
		const EBlockType Type = GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Actor ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def || Def->Behavior != EBlockBehavior::Bell)
		{
			continue;
		}
		// BellRenderer.extractRenderState: ticks + partialTick; tijelo se ne okrece po smjeru zvona
		const FVector Pivot = GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z) + BlockModel::McToLocal(Def->BellPivot, BlockSize);
		Actor->SetActorLocationAndRotation(Pivot, BellBodyRotation(Pair.Value.Direction, (float)Pair.Value.Ticks + Partial));
	}
}

void AVoxelWorld::StopBellsInChunk(const FIntPoint& Coord)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (auto It = BellSwings.CreateIterator(); It; ++It)
	{
		if (GridToChunk(It.Key()) != Coord)
		{
			continue;
		}
		// Podaci chunka ostaju u memoriji: zvono se vrati u mirovanje
		const EBlockType Type = GetBlockTypeAt(It.Key());
		const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Bell ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Def)
		{
			SetBlockData(It.Key(), Type, /*bMarkModified=*/true, Def->WithStatePropertyValue(GetBlockStateAt(It.Key()), TEXT("shaking"), TEXT("false")));
		}
		if (It.Value().Actor.IsValid())
		{
			It.Value().Actor->Destroy();
		}
		It.RemoveCurrent();
	}
}

uint16 AVoxelWorld::GetBellConnectedState(const FBlockDefinition& Def, const FIntVector& Pos, uint16 State) const
{
	// BellBlock.updateShape za susjede na osi facing. Zvono na dva zida: susjed u smjeru direction kojem stranica direction
	// (ne ona prema zvonu, kao u jaru) nije cvrsta -> jedan zid, facing suprotno od direction. Zvono na jednom zidu: susjed
	// nasuprot zidu sa cvrstom stranicom facing -> dva zida
	const FString Attachment = Def.GetStatePropertyValue(State, TEXT("attachment"));
	const FIntVector Facing = Def.GetFacing(State);
	if (Facing == FIntVector::ZeroValue)
	{
		return State;
	}
	if (Attachment == TEXT("double_wall"))
	{
		for (const FIntVector& Direction : { Facing, Facing * -1 })
		{
			if (!IsFaceSturdy(Pos + Direction, Direction))
			{
				const uint16 Single = Def.WithStatePropertyValue(State, TEXT("attachment"), TEXT("single_wall"));
				return Def.WithStatePropertyValue(Single, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
			}
		}
	}
	else if (Attachment == TEXT("single_wall") && IsFaceSturdy(Pos - Facing, Facing))
	{
		return Def.WithStatePropertyValue(State, TEXT("attachment"), TEXT("double_wall"));
	}
	return State;
}
