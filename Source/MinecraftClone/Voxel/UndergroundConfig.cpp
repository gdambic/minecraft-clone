#include "UndergroundConfig.h"
#include "VoxelChunk.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/Class.h"
#include "MinecraftClone.h"

namespace
{
	void ReadBool(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, bool& Value)
	{
		if (Object.IsValid())
		{
			Object->TryGetBoolField(Field, Value);
		}
	}

	void ReadFloat(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, float& Value)
	{
		double Number = 0.0;
		if (Object.IsValid() && Object->TryGetNumberField(Field, Number))
		{
			Value = (float)Number;
		}
	}

	void ReadInt(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, int32& Value)
	{
		if (Object.IsValid())
		{
			Object->TryGetNumberField(Field, Value);
		}
	}

	TSharedPtr<FJsonObject> Child(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field)
	{
		const TSharedPtr<FJsonObject>* Found = nullptr;
		return Object.IsValid() && Object->TryGetObjectField(Field, Found) ? *Found : nullptr;
	}

	/** Ime bloka (EBlockType) -> vrijednost; nepoznato ime javlja Error i vraca Air. */
	EBlockType ParseBlock(const FString& Name, const TCHAR* Context)
	{
		const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name);
		if (Value == INDEX_NONE)
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] Underground.json: nepoznat blok '%s' (%s)"), *Name, Context);
			return EBlockType::Air;
		}
		return (EBlockType)Value;
	}

	void ReadBlock(const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, EBlockType& Value)
	{
		FString Name;
		if (Object.IsValid() && Object->TryGetStringField(Field, Name))
		{
			Value = ParseBlock(Name, Field);
		}
	}

	bool ReadFeature(const TSharedPtr<FJsonObject>& Object, FOreFeature& Feature)
	{
		if (!Object.IsValid() || !Object->TryGetStringField(TEXT("name"), Feature.Name))
		{
			return false;
		}

		int32 Attempts = 1;
		if (Object->TryGetNumberField(TEXT("attempts"), Attempts))
		{
			Feature.AttemptsMin = Feature.AttemptsMax = Attempts;
		}
		ReadInt(Object, TEXT("attemptsMin"), Feature.AttemptsMin);
		ReadInt(Object, TEXT("attemptsMax"), Feature.AttemptsMax);
		ReadInt(Object, TEXT("oneInChunks"), Feature.OneInChunks);
		ReadInt(Object, TEXT("size"), Feature.Size);
		// Nakupina veca od 80 blokova seze dalje od jednog chunka, a generacija gleda samo 3x3 susjedstvo
		if (Feature.Size > 80)
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] Underground.json: nakupina '%s' ima size %d, najvise je 80 - smanjujem"),
				*Feature.Name, Feature.Size);
			Feature.Size = 80;
		}
		ReadFloat(Object, TEXT("discardOnAirExposure"), Feature.DiscardOnAirExposure);

		const TSharedPtr<FJsonObject> Height = Child(Object, TEXT("height"));
		FString HeightType;
		if (Height.IsValid() && Height->TryGetStringField(TEXT("type"), HeightType))
		{
			Feature.HeightType = HeightType == TEXT("triangle") ? EOreHeightType::Triangle : EOreHeightType::Uniform;
		}
		ReadInt(Height, TEXT("min"), Feature.MinZ);
		ReadInt(Height, TEXT("max"), Feature.MaxZ);

		const TArray<TSharedPtr<FJsonValue>>* Targets = nullptr;
		if (Object->TryGetArrayField(TEXT("targets"), Targets))
		{
			for (const TSharedPtr<FJsonValue>& TargetValue : *Targets)
			{
				const TSharedPtr<FJsonObject>* TargetObject = nullptr;
				if (!TargetValue.IsValid() || !TargetValue->TryGetObject(TargetObject))
				{
					continue;
				}
				FOreTarget Target;
				ReadBlock(*TargetObject, TEXT("block"), Target.Block);
				TArray<FString> Replace;
				(*TargetObject)->TryGetStringArrayField(TEXT("replace"), Replace);
				for (const FString& Name : Replace)
				{
					const EBlockType Block = ParseBlock(Name, *Feature.Name);
					if (Block != EBlockType::Air)
					{
						Target.Replace.Add(Block);
					}
				}
				if (Target.Block != EBlockType::Air && !Target.Replace.IsEmpty())
				{
					Feature.Targets.Add(MoveTemp(Target));
				}
			}
		}

		TArray<FString> Biomes;
		Object->TryGetStringArrayField(TEXT("biomes"), Biomes);
		for (const FString& Biome : Biomes)
		{
			Feature.BiomeNames.Add(FName(*Biome));
		}

		if (Feature.Targets.IsEmpty())
		{
			UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] Underground.json: nakupina '%s' nema valjan 'targets' - preskacem"), *Feature.Name);
			return false;
		}
		return true;
	}
}

FUndergroundConfig FUndergroundConfig::Load()
{
	FUndergroundConfig Config;

	const FString FullPath = FPaths::ProjectContentDir() / TEXT("Data") / TEXT("WorldGen") / TEXT("Underground.json");
	FString JsonString;
	TSharedPtr<FJsonObject> Root;
	if (!FFileHelper::LoadFileToString(JsonString, *FullPath))
	{
		UE_LOG(LogVoxelGen, Warning, TEXT("[CAVE] nema datoteke %s - koristim Minecraftove defaulte"), *FullPath);
		return Config;
	}
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(JsonString), Root) || !Root.IsValid())
	{
		UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] %s nije valjan JSON - koristim Minecraftove defaulte"), *FullPath);
		return Config;
	}

	FCaveConfig& Caves = Config.Caves;
	const TSharedPtr<FJsonObject> CavesObject = Child(Root, TEXT("caves"));
	ReadBool(CavesObject, TEXT("enabled"), Caves.bEnabled);
	ReadFloat(CavesObject, TEXT("sizeScale"), Caves.SizeScale);
	ReadFloat(CavesObject, TEXT("surfaceFactor"), Caves.SurfaceFactor);
	ReadInt(CavesObject, TEXT("seaCrustDepth"), Caves.SeaCrustDepth);
	ReadInt(CavesObject, TEXT("seaGuardRadius"), Caves.SeaGuardRadius);

	const TSharedPtr<FJsonObject> Chambers = Child(CavesObject, TEXT("chambers"));
	ReadBool(Chambers, TEXT("enabled"), Caves.bChambers);
	ReadFloat(Chambers, TEXT("offset"), Caves.ChamberOffset);
	ReadBool(Chambers, TEXT("pillars"), Caves.bPillars);
	ReadBool(Child(CavesObject, TEXT("tunnels")), TEXT("enabled"), Caves.bTunnels);
	ReadBool(Child(CavesObject, TEXT("noodles")), TEXT("enabled"), Caves.bNoodles);
	const TSharedPtr<FJsonObject> Entrances = Child(CavesObject, TEXT("entrances"));
	ReadBool(Entrances, TEXT("enabled"), Caves.bEntrances);
	ReadFloat(Entrances, TEXT("offset"), Caves.EntranceOffset);

	FStoneLayers& Layers = Config.Layers;
	const TSharedPtr<FJsonObject> LayersObject = Child(Root, TEXT("layers"));
	const TSharedPtr<FJsonObject> Bedrock = Child(LayersObject, TEXT("bedrock"));
	ReadBlock(Bedrock, TEXT("block"), Layers.BedrockBlock);
	ReadInt(Bedrock, TEXT("layers"), Layers.BedrockLayers);
	const TSharedPtr<FJsonObject> Deepslate = Child(LayersObject, TEXT("deepslate"));
	ReadBlock(Deepslate, TEXT("block"), Layers.DeepBlock);
	ReadBlock(Deepslate, TEXT("replaces"), Layers.DeepReplaces);
	ReadInt(Deepslate, TEXT("fullAtAndBelow"), Layers.DeepFullAtAndBelow);
	ReadInt(Deepslate, TEXT("noneAtAndAbove"), Layers.DeepNoneAtAndAbove);

	const TArray<TSharedPtr<FJsonValue>>* Features = nullptr;
	if (Root->TryGetArrayField(TEXT("features"), Features))
	{
		for (const TSharedPtr<FJsonValue>& FeatureValue : *Features)
		{
			const TSharedPtr<FJsonObject>* FeatureObject = nullptr;
			FOreFeature Feature;
			if (FeatureValue.IsValid() && FeatureValue->TryGetObject(FeatureObject) && ReadFeature(*FeatureObject, Feature))
			{
				Config.Features.Add(MoveTemp(Feature));
			}
		}
	}
	const TArray<TSharedPtr<FJsonValue>>* Disks = nullptr;
	if (Root->TryGetArrayField(TEXT("disks"), Disks))
	{
		for (const TSharedPtr<FJsonValue>& DiskValue : *Disks)
		{
			const TSharedPtr<FJsonObject>* DiskObject = nullptr;
			if (!DiskValue.IsValid() || !DiskValue->TryGetObject(DiskObject))
			{
				continue;
			}
			FDiskFeature Disk;
			(*DiskObject)->TryGetStringField(TEXT("name"), Disk.Name);
			ReadInt(*DiskObject, TEXT("attempts"), Disk.Attempts);
			ReadInt(*DiskObject, TEXT("radiusMin"), Disk.RadiusMin);
			ReadInt(*DiskObject, TEXT("radiusMax"), Disk.RadiusMax);
			ReadInt(*DiskObject, TEXT("halfHeight"), Disk.HalfHeight);
			ReadBlock(*DiskObject, TEXT("block"), Disk.Block);
			ReadBlock(*DiskObject, TEXT("belowAir"), Disk.BelowAirBlock);
			const TArray<TSharedPtr<FJsonValue>>* Replace = nullptr;
			if ((*DiskObject)->TryGetArrayField(TEXT("replace"), Replace))
			{
				for (const TSharedPtr<FJsonValue>& Name : *Replace)
				{
					Disk.Targets.Add(ParseBlock(Name->AsString(), TEXT("disks.replace")));
				}
			}
			if (Disk.Block != EBlockType::Air && !Disk.Targets.IsEmpty())
			{
				Config.Disks.Add(MoveTemp(Disk));
			}
		}
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] konfiguracija: %d diskova na dnu pod vodom"), Config.Disks.Num());

	const TArray<TSharedPtr<FJsonValue>>* Geodes = nullptr;
	if (Root->TryGetArrayField(TEXT("geodes"), Geodes))
	{
		const auto ReadDouble = [](const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, double& Value)
		{
			if (Object.IsValid())
			{
				Object->TryGetNumberField(Field, Value);
			}
		};
		const auto ReadBlocks = [](const TSharedPtr<FJsonObject>& Object, const TCHAR* Field, TArray<EBlockType>& Out)
		{
			const TArray<TSharedPtr<FJsonValue>>* List = nullptr;
			if (Object->TryGetArrayField(Field, List))
			{
				for (const TSharedPtr<FJsonValue>& Name : *List)
				{
					Out.Add(ParseBlock(Name->AsString(), Field));
				}
			}
		};
		for (const TSharedPtr<FJsonValue>& GeodeValue : *Geodes)
		{
			const TSharedPtr<FJsonObject>* GeodeObject = nullptr;
			if (!GeodeValue.IsValid() || !GeodeValue->TryGetObject(GeodeObject))
			{
				continue;
			}
			const TSharedPtr<FJsonObject>& Object = *GeodeObject;
			FGeodeFeature Geode;
			Object->TryGetStringField(TEXT("name"), Geode.Name);
			ReadInt(Object, TEXT("oneInChunks"), Geode.OneInChunks);
			ReadInt(Object, TEXT("minZ"), Geode.MinZ);
			ReadInt(Object, TEXT("maxZ"), Geode.MaxZ);
			ReadBlock(Object, TEXT("filling"), Geode.Filling);
			ReadBlock(Object, TEXT("inner"), Geode.Inner);
			ReadBlock(Object, TEXT("alternateInner"), Geode.AlternateInner);
			ReadBlock(Object, TEXT("middle"), Geode.Middle);
			ReadBlock(Object, TEXT("outer"), Geode.Outer);
			ReadBlocks(Object, TEXT("innerPlacements"), Geode.InnerPlacements);
			ReadBlocks(Object, TEXT("cannotReplace"), Geode.CannotReplace);
			ReadBlocks(Object, TEXT("invalidBlocks"), Geode.InvalidBlocks);
			const TSharedPtr<FJsonObject> GeodeLayers = Child(Object, TEXT("layers"));
			ReadDouble(GeodeLayers, TEXT("filling"), Geode.FillingLayer);
			ReadDouble(GeodeLayers, TEXT("inner"), Geode.InnerLayer);
			ReadDouble(GeodeLayers, TEXT("middle"), Geode.MiddleLayer);
			ReadDouble(GeodeLayers, TEXT("outer"), Geode.OuterLayer);
			const TSharedPtr<FJsonObject> Crack = Child(Object, TEXT("crack"));
			ReadDouble(Crack, TEXT("chance"), Geode.CrackChance);
			ReadDouble(Crack, TEXT("baseSize"), Geode.CrackBaseSize);
			ReadInt(Crack, TEXT("pointOffset"), Geode.CrackPointOffset);
			ReadDouble(Object, TEXT("usePotentialPlacementsChance"), Geode.UsePotentialPlacementsChance);
			ReadDouble(Object, TEXT("useAlternateLayer0Chance"), Geode.UseAlternateLayer0Chance);
			ReadBool(Object, TEXT("placementsRequireLayer0Alternate"), Geode.bPlacementsRequireLayer0Alternate);
			ReadInt(Object, TEXT("outerWallDistanceMin"), Geode.OuterWallDistanceMin);
			ReadInt(Object, TEXT("outerWallDistanceMax"), Geode.OuterWallDistanceMax);
			ReadInt(Object, TEXT("distributionPointsMin"), Geode.DistributionPointsMin);
			ReadInt(Object, TEXT("distributionPointsMax"), Geode.DistributionPointsMax);
			ReadInt(Object, TEXT("pointOffsetMin"), Geode.PointOffsetMin);
			ReadInt(Object, TEXT("pointOffsetMax"), Geode.PointOffsetMax);
			ReadInt(Object, TEXT("minGenOffset"), Geode.MinGenOffset);
			ReadInt(Object, TEXT("maxGenOffset"), Geode.MaxGenOffset);
			ReadDouble(Object, TEXT("noiseMultiplier"), Geode.NoiseMultiplier);
			ReadInt(Object, TEXT("invalidBlocksThreshold"), Geode.InvalidBlocksThreshold);
			// Kocka geode mora stati u 3x3 chunka oko izvora
			if (Geode.MinGenOffset < -VoxelGrid::ChunkSize || Geode.MaxGenOffset > VoxelGrid::ChunkSize)
			{
				UE_LOG(LogVoxelGen, Error, TEXT("[CAVE] Underground.json: geoda %s seze dalje od chunka (%d..%d)"),
					*Geode.Name, Geode.MinGenOffset, Geode.MaxGenOffset);
				continue;
			}
			Config.Geodes.Add(MoveTemp(Geode));
		}
	}
	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] konfiguracija: %d geoda"), Config.Geodes.Num());

	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] konfiguracija: %d nakupina, Bedrock=%s (%d slojeva), duboki kamen=%s (pun do Z %d, nestaje na Z %d)"),
		Config.Features.Num(), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Layers.BedrockBlock), Layers.BedrockLayers,
		*StaticEnum<EBlockType>()->GetNameStringByValue((int64)Layers.DeepBlock), Layers.DeepFullAtAndBelow, Layers.DeepNoneAtAndAbove);

	UE_LOG(LogVoxelGen, Log, TEXT("[CAVE] konfiguracija: spilje=%d dvorane=%d (offset %.2f, stupovi=%d) tuneli=%d prolazi=%d ulazi=%d (offset %.2f) velicina x%.2f, factor %.2f, kora mora %d, radijus %d"),
		Caves.bEnabled, Caves.bChambers, Caves.ChamberOffset, Caves.bPillars, Caves.bTunnels, Caves.bNoodles,
		Caves.bEntrances, Caves.EntranceOffset, Caves.SizeScale, Caves.SurfaceFactor, Caves.SeaCrustDepth, Caves.SeaGuardRadius);
	return Config;
}
