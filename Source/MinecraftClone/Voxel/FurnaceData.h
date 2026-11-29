#pragma once

#include "CoreMinimal.h"
#include "InventoryComponent.h"   // FInventorySlot

/**
 * Sadrzaj jedne peci (Minecraft AbstractFurnaceBlockEntity): tri polja i
 * cetiri brojaca u tickovima (1/20 s). Pripada bloku u svijetu, ne igracu -
 * cuva ga AVoxelWorld po polozaju bloka (Docs/PLAN_Furnace.md).
 */
struct FFurnaceData
{
	static constexpr int32 SlotInput = 0;    // ono sto se tali
	static constexpr int32 SlotFuel = 1;     // gorivo
	static constexpr int32 SlotResult = 2;   // rezultat
	static constexpr int32 NumSlots = 3;

	/** Trajanje taljenja kad recept ne kaze drukcije (BURN_TIME_STANDARD) */
	static constexpr int32 DefaultCookingTime = 200;

	FInventorySlot Slots[NumSlots];

	/** Koliko jos gori upaljeni komad goriva */
	int32 LitTimeRemaining = 0;

	/** Koliko je upaljeni komad goriva gorio ukupno (za plamicak u prozoru) */
	int32 LitTotalTime = 0;

	/** Dokle je stiglo taljenje predmeta na ulazu */
	int32 CookingTimer = 0;

	/** Koliko taljenje tog predmeta traje */
	int32 CookingTotalTime = DefaultCookingTime;

	bool IsLit() const { return LitTimeRemaining > 0; }

	/** Udio preostalog goriva, 0..1 (AbstractFurnaceMenu.getLitProgress) */
	float GetLitProgress() const
	{
		const int32 Total = LitTotalTime == 0 ? DefaultCookingTime : LitTotalTime;
		return FMath::Clamp((float)LitTimeRemaining / (float)Total, 0.f, 1.f);
	}

	/** Udio obavljenog taljenja, 0..1 (AbstractFurnaceMenu.getBurnProgress) */
	float GetBurnProgress() const
	{
		return CookingTimer != 0 && CookingTotalTime != 0
			? FMath::Clamp((float)CookingTimer / (float)CookingTotalTime, 0.f, 1.f) : 0.f;
	}
};
