#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectMacros.h"

UENUM(BlueprintType)
enum class EItemType : uint8
{
	None,
	Dirt,
	Andesite,
	Basalt,
	Limestone,
	Stone,
	Grass,
	OakLog,       // Deblo hrasta
	BirchLog,     // Deblo breze
	OakSapling,   // Sadnica hrasta
	BirchSapling,  // Sadnica breze
	OakPlanks,
	BirchPlanks,   // Daske od breze
	Stick,         // Štap
	CraftingTable, // Crafting stol
	Wool,          // Vuna (od ovce)

	// Weapons - Swords
	WoodenSword,   // Drveni mač
	StoneSword,    // Kameni mač
	IronSword,     // Željezni mač
	DiamondSword,  // Dijamantni mač

	WoodenAxe,

	WoodenPickaxe,

	Porkchop,      // Svinjetina (od svinje)

	Calcite,       // Kalcit
	Gravel,        // Šljunak

	Mace,          // Buzdovan: kugla na lancu (Terraria flail, Docs/PLAN_Mace.md)

	// Podzemlje (Docs/PLAN_Underground.md) - blokovi kamena i dropovi ruda
	Cobblestone,
	Deepslate,
	CobbledDeepslate,
	Granite,
	Diorite,
	Tuff,
	Flint,
	Coal,
	RawIron,
	RawCopper,
	RawGold,
	Redstone,
	LapisLazuli,
	Diamond,
	Emerald,

	Torch,          // Baklja (postavlja blok Torch ili WallTorch)

	// Krampe po Minecraftu (WoodenPickaxe je gore) i poluge od kojih se rade.
	// Poluge se dobivaju taljenjem u peci.
	StonePickaxe,
	CopperPickaxe,
	IronPickaxe,
	GoldenPickaxe,
	DiamondPickaxe,
	CopperIngot,
	IronIngot,
	GoldIngot,

	Furnace,        // Pec
	Charcoal,       // Drveni ugljen: deblo istaljeno u peci, gori i sluzi kao ugljen

	// Sjekire, lopate i macevi u svim materijalima (drvena sjekira i drveni,
	// kameni, zeljezni i dijamantni mac su gore). Brzine i steta su u
	// ToolData.cpp i WeaponData.cpp.
	StoneAxe,
	CopperAxe,
	IronAxe,
	GoldenAxe,
	DiamondAxe,
	WoodenShovel,
	StoneShovel,
	CopperShovel,
	IronShovel,
	GoldenShovel,
	DiamondShovel,
	CopperSword,
	GoldenSword,

	// Blokovi za gradevine po nacrtu (Docs/PLAN_Structures.md)
	GreenWool,
	BlackWool,
	GrayWool,
	SmoothStoneSlab,
	StoneButton,
	Lever,
	OakSign,        // Postavlja zidni znak (OakWallSign)
	RedstoneTorch   // Postavlja blok RedstoneTorch ili RedstoneWallTorch
};
