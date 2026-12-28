#pragma once

#include "CoreMinimal.h"

/**
 * Slovo Minecraftovog bitmap fonta (BitmapProvider). Sve je u pikselima fonta: celija slike
 * u atlasu T_FontAtlas i pravokutnik u kojem se slovo crta, relativno prema olovci.
 */
struct FMinecraftGlyph
{
	/** Gornji lijevi kut i velicina celije u atlasu */
	FVector2f UV = FVector2f::ZeroVector;
	FVector2f CellSize = FVector2f::ZeroVector;

	/** Pravokutnik slova: x od 0 do Right, y od Top do Bottom (GlyphBitmap.getTop = 7 - ascent) */
	float Right = 0.f;
	float Top = 0.f;
	float Bottom = 0.f;

	/** Pomak olovke: (int)(0.5 + sirina * mjerilo) + 1 */
	float Advance = 0.f;
};

/**
 * Minecraftov zadani font (assets/minecraft/font/default.json) iz Content/Data/Generated/Font.json,
 * koji pise Scripts/build_block_data.py. Slike fonta su slozene u atlas /Game/UI/Signs/T_FontAtlas.
 */
class MINECRAFTCLONE_API FMinecraftFont
{
public:
	static const FMinecraftFont& Get();

	/** Slovo ili nullptr (razmak i znakovi bez slike) */
	const FMinecraftGlyph* FindGlyph(TCHAR Char) const { return Glyphs.Find(Char); }

	/** Ima li font znak (slovo ili razmak iz izvora "space") */
	bool HasChar(TCHAR Char) const { return Glyphs.Contains(Char) || Spaces.Contains(Char); }

	/** Pomak olovke za znak; znak bez slike 0 */
	float GetAdvance(TCHAR Char) const;

	/** Font.width: zbroj pomaka zaokruzen navise (StringSplitter.stringWidth, Mth.ceil) */
	int32 GetWidth(const FString& Text) const;

	/** Velicina atlasa u pikselima */
	FVector2f GetAtlasSize() const { return AtlasSize; }

	bool IsLoaded() const { return Glyphs.Num() > 0; }

private:
	void Load();

	TMap<TCHAR, FMinecraftGlyph> Glyphs;
	TMap<TCHAR, float> Spaces;
	FVector2f AtlasSize = FVector2f(1.f, 1.f);
};
