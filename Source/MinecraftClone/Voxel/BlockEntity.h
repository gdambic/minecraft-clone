#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "FurnaceData.h"
#include "InventoryComponent.h"   // FInventorySlot

/**
 * Sadrzaj bloka (Minecraft BlockEntity): ono sto blok nosi uz vrstu i stanje.
 * Pripada bloku u svijetu, ne igracu - cuva ga AVoxelWorld po polozaju bloka.
 * Nastaje pri prvom pristupu za vrstu koja u Blocks.json ima "containerSize",
 * prezivi unload chunka i nestaje kad na tom mjestu vise nije ta vrsta bloka.
 */
struct FBlockEntity
{
	/** Vrsta bloka kojoj sadrzaj pripada */
	EBlockType Type = EBlockType::Air;

	/** Polja spremnika (BaseContainerBlockEntity.items); pri lomu bloka ispadnu (Containers.dropContents) */
	TArray<FInventorySlot> Slots;

	/** Brojaci peci; ostali blokovi ih ne koriste */
	FFurnaceData Furnace;
};
