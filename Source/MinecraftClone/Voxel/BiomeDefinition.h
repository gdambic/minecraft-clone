#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "BiomeDefinition.generated.h"

/**
 * Koji biome tint blok prima (JSON polje "biomeTint" u Blocks.json).
 * None = blok se ne boja po biomu (default). Evergreen i Birch nisu boja bioma
 * nego Minecraftova stalna boja lisca smreke i breze (BlockColors, FoliageColor).
 * DryFoliage je boja suhog lisca bioma (lisce na tlu, BiomeColors.getAverageDryFoliageColor).
 */
UENUM(BlueprintType)
enum class EBiomeTintType : uint8
{
	None,
	Grass,
	Foliage,
	Evergreen,
	Birch,
	DryFoliage
};

/** Stalna boja (FoliageColor.FOLIAGE_EVERGREEN 0x619961, FOLIAGE_BIRCH 0x80A755); false = boja ovisi o biomu */
inline bool GetFixedTint(EBiomeTintType TintType, FLinearColor& OutTint)
{
	switch (TintType)
	{
	case EBiomeTintType::None: OutTint = FLinearColor::White; return true;
	case EBiomeTintType::Evergreen: OutTint = FLinearColor(FColor(0x61, 0x99, 0x61)); return true;
	case EBiomeTintType::Birch: OutTint = FLinearColor(FColor(0x80, 0xA7, 0x55)); return true;
	default: return false;
	}
}

/**
 * Kako biom dobiva mjesto u svijetu (JSON polje "placement" u Biomes.json).
 * Noise = bira ga biome noise jednakim pragovima (default).
 * Peaks = ne sudjeluje u biome noiseu; pripada stupcima koje noise planina
 * podigne barem za AVoxelWorld::PeakBiomeLift (Docs/PLAN_StonyPeaks.md).
 * Ocean = ne sudjeluje u biome noiseu; pripada stupcima cija je kontinentalnost
 * ispod AVoxelWorld::OceanContinentalness (Docs/PLAN_Oceans.md).
 * Coast = Minecraftov beach: pripada stupcima cija je kontinentalnost izmedu
 * OceanContinentalness i CoastContinentalness (pojas obale, Docs/PLAN_AllBlocks.md 5f).
 */
UENUM(BlueprintType)
enum class EBiomePlacement : uint8
{
	Noise,
	Peaks,
	Ocean,
	Coast
};

/**
 * Definicija bioma - ucitava se iz Content/Data/Biomes.json (UBlockRegistry).
 * Biom nema C++ enum: identitet mu je ime + indeks u listi, na biom se nista
 * ne switcha - potrosaci citaju svojstva. Vidi Docs/PLAN_Biomes.md.
 */
USTRUCT(BlueprintType)
struct MINECRAFTCLONE_API FBiomeDefinition
{
	GENERATED_BODY()

	/** Jedinstveno ime bioma (npr. "Plains") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	FName Name;

	/** Ime za prikaz */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	FText DisplayName;

	/** Tint blokova s biomeTint "grass" (JSON: "#RRGGBB") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	FLinearColor GrassTint = FLinearColor::White;

	/** Tint blokova s biomeTint "foliage" - REZERVIRANO, lisce jos nije u opsegu */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	FLinearColor FoliageTint = FLinearColor::White;

	/** Tint blokova s biomeTint "dryFoliage" (colormap/dry_foliage.png po temperaturi i vlazi bioma iz jara) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	FLinearColor DryFoliageTint = FLinearColor::White;

	/** Mnozitelj sanse za stablo na stupcima ovog bioma (1 = puna gustoca, 0 = bez stabala) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	float TreeDensity = 1.0f;

	/** REZERVIRANO: vrste drveca u biomu - generacija ih jos ne cita */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	TArray<FString> TreeTypes;

	/** Najgornji blok stupca (JSON "surfaceBlock") */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType SurfaceBlock = EBlockType::Grass;

	/** Blok ispod najgornjeg, do dubine SubsurfaceDepth (JSON "subsurfaceBlock") */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType SubsurfaceBlock = EBlockType::Dirt;

	/** Debljina povrsinskog sloja ukljucujuci najgornji blok; ispod je Stone (JSON "subsurfaceDepth") */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	int32 SubsurfaceDepth = 3;

	/**
	 * Blok pruga u povrsinskom sloju (JSON "stripeBlock", npr. Calcite za Stony
	 * Peaks). Pruge su linije na karti gdje noise pruga pada blizu nule, kao
	 * Minecraftovo calcite pravilo. Air = biom nema pruge.
	 */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType StripeBlock = EBlockType::Air;

	/**
	 * Treci sloj ispod povrsinskog (JSON "deepBlock", pjescenjak pustinje i obale): debljine
	 * 0..DeepDepthRange po noiseu surface_secondary, kao Minecraftovo stone_depth pravilo sa
	 * secondary_depth_range. Air = biom nema treci sloj.
	 */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType DeepBlock = EBlockType::Air;

	/** Najveca debljina treceg sloja (JSON "deepDepthRange"; pustinja 30, obala 6) */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	int32 DeepDepthRange = 0;

	/**
	 * Blok umjesto povrsinskog ili podpovrsinskog kad je ispod njega zrak (JSON "ceilingBlock",
	 * Minecraftov stone_depth "ceiling": pijesak ne visi nad spiljom). Air = bez pravila.
	 */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType CeilingBlock = EBlockType::Air;

	/** Povrsinski sloj stupca pod plitkim morem (JSON "shallowWaterBlock"; Minecraft: dirt, pustinja i obala sand) */
	UPROPERTY(EditAnywhere, Category = "Biome")
	EBlockType ShallowWaterBlock = EBlockType::Dirt;

	/** REZERVIRANO: mnozitelj amplitude visine terena - generacija ga jos ne cita */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	float HeightAmplitudeScale = 1.0f;

	/** Kako biom dobiva mjesto u svijetu - vidi EBiomePlacement */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Biome")
	EBiomePlacement Placement = EBiomePlacement::Noise;

	bool IsValid() const { return !Name.IsNone(); }

	/** Boja bioma za tint koji ovisi o biomu (trava, lisce, suho lisce) */
	FLinearColor GetTint(EBiomeTintType TintType) const
	{
		return TintType == EBiomeTintType::Foliage ? FoliageTint : TintType == EBiomeTintType::DryFoliage ? DryFoliageTint : GrassTint;
	}
};
