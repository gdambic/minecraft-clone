// Prikaz svjetla blokova (Docs/PLAN_Torches.md): svjetlina stranica blokova iz razina koje racuna FBlockLightEngine.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockLightEngine.h"
#include "VoxelChunkRenderer.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Red odgovara custom data floatovima 3-8: +X, +Y, +Z, -X, -Y, -Z */
	const FIntVector GLightDirections[6] = {
		FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(0, 0, 1),
		FIntVector(-1, 0, 0), FIntVector(0, -1, 0), FIntVector(0, 0, -1)
	};

	/**
	 * Razina svjetla -> svjetlina, kao Minecraftov lightmap.fsh: get_brightness
	 * (level / (4 - 3 * level)) puta BlockFactor 1.5 iz LightTexture. Boju
	 * (toplo zuto pri srednjim razinama) racuna materijal iz ove vrijednosti.
	 */
	float LightLevelToBrightness(int32 Level)
	{
		const float Normalized = FMath::Clamp(Level, 0, 15) / 15.f;
		return 1.5f * Normalized / (4.f - 3.f * Normalized);
	}

	TAutoConsoleVariable<float> CVarVoxelLightIntensity(
		TEXT("voxel.light.intensity"), 1.0f,
		TEXT("Jacina sjaja kojim svjetlo blokova (baklje) osvjetljava stranice blokova."));
}

float AVoxelWorld::GetBlockLightBrightnessAt(const FVector& WorldLocation) const
{
	// Celija koja sadrzi tocku: sredista celija su na cijelim visekratnicima BlockSize
	const FVector Rel = (WorldLocation - GetActorLocation()) / BlockSize;
	const FIntVector Cell(FMath::FloorToInt(Rel.X + 0.5), FMath::FloorToInt(Rel.Y + 0.5), FMath::FloorToInt(Rel.Z + 0.5));
	return LightLevelToBrightness(GetBlockLightAt(Cell));
}

int32 AVoxelWorld::GetBlockLightAt(FIntVector GridPosition) const
{
	return LightEngine->GetLight(GridPosition);
}

void AVoxelWorld::ComputeFaceLights(const FIntVector& Pos, EBlockType Type, float* OutSix) const
{
	// Blok koji nije puna kocka (baklja) osvijetljen je razinom vlastite celije
	if (!IsFullCube(Type))
	{
		const float Own = LightLevelToBrightness(GetBlockLightAt(Pos));
		for (int32 Face = 0; Face < 6; Face++)
		{
			OutSix[Face] = Own;
		}
		return;
	}

	// Stranica pune kocke je svijetla koliko i celija ispred nje. Materijal
	// stranicu bira po normali u prostoru instance, pa se za zakrenuti blok
	// (pec, polozeno deblo) smjer stranice prvo zakrece u smjer svijeta.
	const TArray<FQuat>& Rotations = StateRotationByType[(uint16)Type];
	const uint16 State = Rotations.Num() > 0 ? GetBlockStateAt(Pos) : 0;
	const FQuat Rotation = Rotations.IsValidIndex(State) ? Rotations[State] : FQuat::Identity;
	const bool bRotated = !Rotation.Equals(FQuat::Identity, 1e-4f);
	for (int32 Face = 0; Face < 6; Face++)
	{
		FIntVector Direction = GLightDirections[Face];
		if (bRotated)
		{
			const FVector Rotated = Rotation.RotateVector(FVector(Direction));
			Direction = FIntVector(FMath::RoundToInt(Rotated.X), FMath::RoundToInt(Rotated.Y), FMath::RoundToInt(Rotated.Z));
		}
		OutSix[Face] = LightLevelToBrightness(GetBlockLightAt(Pos + Direction));
	}
}

void AVoxelWorld::RefreshBlockLightVisual(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return;
	}

	// Promovirani actor: svjetlo ide kroz parametre njegove instance materijala
	if (ABlock* Actor = Blocks.FindRef(Pos))
	{
		float Lights[6];
		UMaterialInstanceDynamic* MID = Actor->MeshComponent
			? Cast<UMaterialInstanceDynamic>(Actor->MeshComponent->GetMaterial(0)) : nullptr;
		if (MID)
		{
			ComputeFaceLights(Pos, Type, Lights);
			MID->SetVectorParameterValue(TEXT("LightFallbackPos"), FLinearColor(Lights[0], Lights[1], Lights[2]));
			MID->SetVectorParameterValue(TEXT("LightFallbackNeg"), FLinearColor(Lights[3], Lights[4], Lights[5]));
		}
		return;
	}

	// Instanca je u povrsinskom setu svoje vrste ili u setu svog odsjecka podzemlja
	Renderer->SetInstanceLight(Pos, [this, &Pos, Type](float* OutLights) { ComputeFaceLights(Pos, Type, OutLights); });
}

void AVoxelWorld::FlushLightDirty()
{
	if (!LightEngine->HasChangedCells())
	{
		return;
	}

	// Promjena svjetla celije mijenja izgled bloka u njoj (baklja) i stranica 6 susjednih blokova
	const TSet<FIntVector> ChangedCells = LightEngine->TakeChangedCells();
	TSet<FIntVector> BlocksToRefresh;
	BlocksToRefresh.Reserve(ChangedCells.Num() * 4);
	for (const FIntVector& Cell : ChangedCells)
	{
		BlocksToRefresh.Add(Cell);
		for (const FIntVector& Direction : GLightDirections)
		{
			BlocksToRefresh.Add(Cell + Direction);
		}
	}

	for (const FIntVector& Pos : BlocksToRefresh)
	{
		RefreshBlockLightVisual(Pos);
	}
}

void AVoxelWorld::UpdateLightIntensity()
{
	const float Intensity = CVarVoxelLightIntensity.GetValueOnGameThread();
	if (Intensity != AppliedLightIntensity && BlockLightCollection)
	{
		AppliedLightIntensity = Intensity;
		UKismetMaterialLibrary::SetScalarParameterValue(this, BlockLightCollection, TEXT("Intensity"), Intensity);
	}
}
