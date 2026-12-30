#pragma once

#include "CoreMinimal.h"
#include "BlockDefinition.h"
#include "VoxelChunk.h"

/**
 * Vrijednosti blokova koje citaju vruce petlje (izlozenost stranica, svjetlo, vizuali, tickovi),
 * predracunate iz definicija po vrsti i po stanju, kao Minecraftov BlockStateBase.Cache. Gradi ga
 * UBlockRegistry nakon ucitavanja; nizovi po vrsti indeksiraju se s (uint16)EBlockType.
 * Dok registry ne postoji (CDO svijeta), vrijedi GetDefault: svaki blok osim zraka je puna kocka.
 */
struct MINECRAFTCLONE_API FBlockStateCache
{
	FBlockStateCache();

	/** Popuni iz definicija registryja */
	void Build(const TMap<EBlockType, FBlockDefinition>& Definitions);

	/** Tablice prije registryja */
	static const FBlockStateCache& GetDefault();

	bool bFullCube[VoxelGrid::MaxBlockTypes];          // puna kocka: sakriva stranice susjeda (JSON "fullCube")
	bool bBlocksLight[VoxelGrid::MaxBlockTypes];       // ne propusta svjetlo blokova
	uint8 Emission[VoxelGrid::MaxBlockTypes];          // razina svjetla koju blok daje
	bool bStateTransform[VoxelGrid::MaxBlockTypes];    // stanje bloka zakrece model ili je model pomaknut po polozaju
	EBlockBehavior Behavior[VoxelGrid::MaxBlockTypes];
	const FBlockBehavior* Behaviors[VoxelGrid::MaxBlockTypes];  // ponasanje vrste; vrsta bez definicije ima osnovu
	bool bRandomTicks[VoxelGrid::MaxBlockTypes];       // reagira na nasumicni tick (JSON "randomTicks")
	bool bAnyRandomTicks = false;

	/** Po stanju, samo za vrste kojima se to mijenja sa stanjem (pec); prazno = vrijedi vrijednost po vrsti */
	TArray<uint8> StateEmission[VoxelGrid::MaxBlockTypes];
	TArray<float> StateVariant[VoxelGrid::MaxBlockTypes];
	TArray<FQuat> StateRotation[VoxelGrid::MaxBlockTypes];   // zakret modela po stanju (yaw i x iz "variants")

	/** Indeks modela po stanju, samo za vrste s vise modela (ploca, ograda); prazno = model 0 */
	TArray<uint16> StateModel[VoxelGrid::MaxBlockTypes];

	/** Razina svjetla koju daje blok vrste Type u stanju State */
	uint8 GetEmission(EBlockType Type, uint16 State) const
	{
		const TArray<uint8>& ByState = StateEmission[(uint16)Type];
		return ByState.IsValidIndex(State) ? ByState[State] : Emission[(uint16)Type];
	}
};
