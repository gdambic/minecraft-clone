// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Main log category used across the project */
DECLARE_LOG_CATEGORY_EXTERN(LogMinecraftClone, Log, All);

/** svijet: streaming chunkova, tickovi, svjetlo, cestice, snimka performansi */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelWorld, Log, All);

/** generacija svijeta: teren, podzemlje, biljke, stabla */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelGen, Log, All);

/** pravila i provjere pojedinih blokova (VoxelWorld<Blok>.cpp) */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelBlocks, Log, All);

/** registri podataka: blokovi, predmeti, recepti, zvukovi, font */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelData, Log, All);

/** inventar i dropovi */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelInventory, Log, All);

/** prozori i widgeti */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelUI, Log, All);

/** stvorenja i njihov AI */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelCreatures, Log, All);

/** igrac i njegovi predmeti */
DECLARE_LOG_CATEGORY_EXTERN(LogVoxelPlayer, Log, All);
