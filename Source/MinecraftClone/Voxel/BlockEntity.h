#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "FurnaceData.h"
#include "InventoryComponent.h"   // FInventorySlot

/**
 * Jedna strana znaka (Minecraftov SignText): cetiri retka, boja teksta (DyeColor.textColor,
 * zadano crna) i svijetli li tekst (tinta koja svijetli; igra je jos nema).
 */
struct FSignText
{
	static constexpr int32 NumLines = 4;

	FString Lines[NumLines];

	/** DyeColor.getTextColor boje teksta, 0xRRGGBB; crna je 0 */
	uint32 Color = 0;

	bool bGlowing = false;

	/** SignText.hasMessage: ima li ijedan redak teksta */
	bool HasMessage() const
	{
		for (const FString& Line : Lines)
		{
			if (!Line.IsEmpty())
			{
				return true;
			}
		}
		return false;
	}

	/** AbstractSignRenderer.getDarkColor: crna svijetleca je -988212, inace boja * 0.4 po kanalu (ARGB.scaleRGB) */
	FColor GetDarkColor() const
	{
		if (Color == 0 && bGlowing)
		{
			return FColor(0xF0, 0xEB, 0xCC);
		}
		return FColor((uint8)((float)((Color >> 16) & 0xFF) * 0.4f), (uint8)((float)((Color >> 8) & 0xFF) * 0.4f),
			(uint8)((float)(Color & 0xFF) * 0.4f));
	}

	/** Boja kojom se tekst crta: svijetleci u svojoj boji, ostali tamniji (renderSignText) */
	FColor GetRenderColor() const
	{
		return bGlowing ? FColor((uint8)(Color >> 16), (uint8)(Color >> 8), (uint8)Color) : GetDarkColor();
	}
};

/** Tekst znaka (SignBlockEntity): prednja i straznja strana i vosak, koji zabrani mijenjanje */
struct FSignData
{
	FSignText Front;
	FSignText Back;
	bool bWaxed = false;

	/** Raste pri svakoj promjeni teksta; mesh teksta u svijetu se po njemu gradi iznova */
	int32 Revision = 0;

	FSignText& GetText(bool bFront) { return bFront ? Front : Back; }
	const FSignText& GetText(bool bFront) const { return bFront ? Front : Back; }
};

/**
 * Sadrzaj bloka (Minecraft BlockEntity): ono sto blok nosi uz vrstu i stanje.
 * Pripada bloku u svijetu, ne igracu - cuva ga AVoxelWorld po polozaju bloka.
 * Nastaje pri prvom pristupu za vrstu koja u Blocks.json ima "containerSize" ili je znak,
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

	/** Tekst znaka; ostali blokovi ga ne koriste */
	FSignData Sign;

	/**
	 * Gramofon (JukeboxSongPlayer): svira li pjesma ploce iz polja 0 i koliko tickova od pocetka.
	 * Pjesma traje lengthInTicks + 20 tickova, pa stane; ploca ostaje unutra (has_record).
	 */
	bool bSongPlaying = false;
	int64 SongTicks = 0;

	/** Ukrasna posuda (DecoratedPotBlockEntity.wobble): tick svijeta pocetka ljuljanja i vrsta (-1 = nema) */
	int64 WobbleStartTick = 0;
	int32 WobbleStyle = -1;

	/** Raste pri svakoj promjeni polja; prikaz predmeta na polici se po njemu gradi iznova */
	int32 Revision = 0;
};
