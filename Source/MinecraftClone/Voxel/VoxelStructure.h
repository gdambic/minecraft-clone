// Nacrt gradevine (Docs/PLAN_Structures.md): JSON u Content/Data/Structures (pise ga Scripts/grabcraft_import.py),
// ucitavanje i postavljanje jednog sloja. Koriste ga AVoxelWorld::BuildStructure (voxel.build) i voxel.buildtest.

#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"

class AVoxelWorld;
class UBlockRegistry;

struct FStructureBlock
{
	/** Pomak od ugla gradevine s najmanjim koordinatama */
	FIntVector Offset = FIntVector::ZeroValue;
	EBlockType Type = EBlockType::Air;
	uint16 State = 0;
};

struct FVoxelStructure
{
	FString DisplayName;
	FIntVector Size = FIntVector::ZeroValue;

	/** Slojevi odozdo prema gore */
	TArray<TArray<FStructureBlock>> Layers;

	int32 NumBlocks() const;
};

namespace VoxelStructure
{
	/** Nacrt koji gradi voxel.buildtest bez imena */
	inline const TCHAR* DefaultName = TEXT("green-atv");

	/** Content/Data/Structures */
	FString Directory();

	/** "Ime[svojstvo=vrijednost,...]" za log */
	FString DescribeBlock(const UBlockRegistry* Registry, EBlockType Type, uint16 State);

	/**
	 * Ucitaj nacrt Content/Data/Structures/<Name>.json:
	 *   "size": [X, Y, Z], "palette": [ { "block": "StoneButton", "state": "face=wall,facing=east" } ],
	 *   "layers": [ [ [x, y, indeks u paleti], ... ], ... ] - slojevi odozdo prema gore.
	 * Nepoznat blok ili stanje je greska: nacrt se ne slaze napola.
	 */
	bool Load(const UBlockRegistry* Registry, const FString& Name, FVoxelStructure& Out, FString& OutError);

	/**
	 * Postavi blokove jednog sloja: prvo pune kocke, pa ostalo (gumb treba blok na
	 * kojem visi). Blok koji jos nema oslonac ceka u Waiting i pokusava ponovno
	 * nakon svakog sloja. Vraca broj postavljenih blokova.
	 */
	int32 PlaceLayer(AVoxelWorld* World, const UBlockRegistry* Registry, const FIntVector& Origin,
		const TArray<FStructureBlock>& Layer, TArray<FStructureBlock>& Waiting);
}
