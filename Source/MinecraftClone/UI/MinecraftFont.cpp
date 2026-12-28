#include "MinecraftFont.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "MinecraftClone.h"

const FMinecraftFont& FMinecraftFont::Get()
{
	static FMinecraftFont Font;
	if (!Font.IsLoaded())
	{
		Font.Load();
	}
	return Font;
}

void FMinecraftFont::Load()
{
	const FString Path = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("Generated") / TEXT("Font.json");
	FString Json;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(Json, *Path) || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid())
	{
		UE_LOG(LogVoxelData, Error, TEXT("MinecraftFont: ne mogu procitati %s - pokreni python Scripts/build_block_data.py"), *Path);
		return;
	}

	const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
	if (Root->TryGetArrayField(TEXT("atlasSize"), Size) && Size->Num() == 2)
	{
		AtlasSize = FVector2f((float)(*Size)[0]->AsNumber(), (float)(*Size)[1]->AsNumber());
	}

	// Popisi po kodu znaka (FJsonObject kljuceve ne razlikuje po velikom slovu). Znak izvan
	// osnovne ravnine Unicodea ne stane u TCHAR i preskace se.
	const TArray<TSharedPtr<FJsonValue>>* SpaceJson = nullptr;
	if (Root->TryGetArrayField(TEXT("space"), SpaceJson))
	{
		for (const TSharedPtr<FJsonValue>& Entry : *SpaceJson)
		{
			const TArray<TSharedPtr<FJsonValue>>& V = Entry->AsArray();
			if (V.Num() == 2 && V[0]->AsNumber() < 0x10000)
			{
				Spaces.Add((TCHAR)V[0]->AsNumber(), (float)V[1]->AsNumber());
			}
		}
	}

	// [kod znaka, u, v, sirina celije, visina celije, desni rub, gornji rub, donji rub, pomak]
	const TArray<TSharedPtr<FJsonValue>>* GlyphJson = nullptr;
	if (Root->TryGetArrayField(TEXT("glyphs"), GlyphJson))
	{
		for (const TSharedPtr<FJsonValue>& Entry : *GlyphJson)
		{
			const TArray<TSharedPtr<FJsonValue>>& V = Entry->AsArray();
			if (V.Num() != 9 || V[0]->AsNumber() >= 0x10000)
			{
				continue;
			}
			FMinecraftGlyph Glyph;
			Glyph.UV = FVector2f((float)V[1]->AsNumber(), (float)V[2]->AsNumber());
			Glyph.CellSize = FVector2f((float)V[3]->AsNumber(), (float)V[4]->AsNumber());
			Glyph.Right = (float)V[5]->AsNumber();
			Glyph.Top = (float)V[6]->AsNumber();
			Glyph.Bottom = (float)V[7]->AsNumber();
			Glyph.Advance = (float)V[8]->AsNumber();
			Glyphs.Add((TCHAR)V[0]->AsNumber(), Glyph);
		}
	}
	UE_LOG(LogVoxelData, Log, TEXT("MinecraftFont: %d slova, %d razmaka, atlas %.0f x %.0f"), Glyphs.Num(), Spaces.Num(), AtlasSize.X, AtlasSize.Y);
}

float FMinecraftFont::GetAdvance(TCHAR Char) const
{
	if (const FMinecraftGlyph* Glyph = Glyphs.Find(Char))
	{
		return Glyph->Advance;
	}
	const float* Space = Spaces.Find(Char);
	return Space ? *Space : 0.f;
}

int32 FMinecraftFont::GetWidth(const FString& Text) const
{
	float Width = 0.f;
	for (const TCHAR Char : Text)
	{
		Width += GetAdvance(Char);
	}
	return FMath::CeilToInt32(Width);
}
