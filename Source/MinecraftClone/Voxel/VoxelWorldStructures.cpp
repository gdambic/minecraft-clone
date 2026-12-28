// Gradevine po nacrtu (Docs/PLAN_Structures.md): nacrt je JSON u
// Content/Data/Structures (pise ga Scripts/grabcraft_import.py), a svijet ga
// slaze sloj po sloj ispred igraca. Komande voxel.build i voxel.buildtest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Dom/JsonObject.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Razmak izmedu slojeva pri gradnji, u sekundama */
	constexpr float StructureLayerSeconds = 0.5f;

	/** Koliko blokova ispred igraca pocinje gradevina */
	constexpr int32 StructureDistance = 3;

	const TCHAR* GDefaultStructure = TEXT("green-atv");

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

		int32 NumBlocks() const
		{
			int32 Count = 0;
			for (const TArray<FStructureBlock>& Layer : Layers)
			{
				Count += Layer.Num();
			}
			return Count;
		}
	};

	/** Gradnja u tijeku: slojevi se postavljaju jedan po jedan na timeru */
	struct FStructureJob
	{
		FString Name;
		FVoxelStructure Structure;
		FIntVector Origin = FIntVector::ZeroValue;
		int32 NextLayer = 0;
		int32 Placed = 0;

		/** Blokovi kojima oslonac jos nije postavljen (gumb na stropu bloka iz visega sloja) */
		TArray<FStructureBlock> Waiting;
		FTimerHandle Timer;
	};

	FString StructureDirectory()
	{
		return FPaths::ProjectContentDir() / TEXT("Data/Structures");
	}

	FString DescribeBlock(const UBlockRegistry* Registry, EBlockType Type, uint16 State)
	{
		FString Text = StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Def)
		{
			FString Properties;
			for (const FBlockStateProperty& Property : Def->StateProperties)
			{
				Properties += (Properties.IsEmpty() ? TEXT("") : TEXT(",")) + Property.Name + TEXT("=") + Def->GetStatePropertyValue(State, Property.Name);
			}
			if (!Properties.IsEmpty())
			{
				Text += TEXT("[") + Properties + TEXT("]");
			}
		}
		return Text;
	}

	/** "svojstvo=vrijednost[,svojstvo=vrijednost]" -> indeks stanja; false ako blok nema to svojstvo ili vrijednost */
	bool ParseBlockState(const FBlockDefinition& Def, const FString& Text, uint16& OutState)
	{
		OutState = 0;
		TArray<FString> Parts;
		Text.ParseIntoArray(Parts, TEXT(","));
		for (const FString& Part : Parts)
		{
			FString Name, Value;
			if (!Part.Split(TEXT("="), &Name, &Value) || Def.GetStatePropertyValue(0, Name).IsEmpty())
			{
				return false;
			}
			OutState = Def.WithStatePropertyValue(OutState, Name, Value);
			if (Def.GetStatePropertyValue(OutState, Name) != Value)
			{
				return false;
			}
		}
		return true;
	}

	/**
	 * Ucitaj nacrt Content/Data/Structures/<Name>.json:
	 *   "size": [X, Y, Z], "palette": [ { "block": "StoneButton", "state": "face=wall,facing=east" } ],
	 *   "layers": [ [ [x, y, indeks u paleti], ... ], ... ] - slojevi odozdo prema gore.
	 * Nepoznat blok ili stanje je greska: nacrt se ne slaze napola.
	 */
	bool LoadStructure(const UBlockRegistry* Registry, const FString& Name, FVoxelStructure& Out, FString& OutError)
	{
		const FString Path = StructureDirectory() / (Name + TEXT(".json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			OutError = FString::Printf(TEXT("ne mogu ucitati %s"), *Path);
			return false;
		}
		TSharedPtr<FJsonObject> Root;
		const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
		if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
		{
			OutError = FString::Printf(TEXT("neispravan JSON u %s"), *Path);
			return false;
		}

		Out.DisplayName = Name;
		Root->TryGetStringField(TEXT("name"), Out.DisplayName);

		const TArray<TSharedPtr<FJsonValue>>* Size = nullptr;
		if (!Root->TryGetArrayField(TEXT("size"), Size) || Size->Num() != 3)
		{
			OutError = TEXT("'size' treba tri broja");
			return false;
		}
		Out.Size = FIntVector((int32)(*Size)[0]->AsNumber(), (int32)(*Size)[1]->AsNumber(), (int32)(*Size)[2]->AsNumber());

		const TArray<TSharedPtr<FJsonValue>>* Palette = nullptr;
		if (!Root->TryGetArrayField(TEXT("palette"), Palette) || Palette->Num() == 0)
		{
			OutError = TEXT("nema 'palette'");
			return false;
		}
		TArray<FStructureBlock> PaletteBlocks;
		for (const TSharedPtr<FJsonValue>& Value : *Palette)
		{
			const TSharedPtr<FJsonObject>* Entry = nullptr;
			FString BlockName;
			if (!Value.IsValid() || !Value->TryGetObject(Entry) || !(*Entry)->TryGetStringField(TEXT("block"), BlockName))
			{
				OutError = TEXT("unos palete nema 'block'");
				return false;
			}
			const int64 TypeValue = StaticEnum<EBlockType>()->GetValueByNameString(BlockName);
			const FBlockDefinition* Def = TypeValue != INDEX_NONE ? Registry->GetBlockDefinition((EBlockType)TypeValue) : nullptr;
			if (!Def)
			{
				OutError = FString::Printf(TEXT("nepoznat blok '%s'"), *BlockName);
				return false;
			}
			FStructureBlock Block;
			Block.Type = Def->BlockType;
			FString StateText;
			if ((*Entry)->TryGetStringField(TEXT("state"), StateText) && !ParseBlockState(*Def, StateText, Block.State))
			{
				OutError = FString::Printf(TEXT("blok '%s' nema stanje '%s'"), *BlockName, *StateText);
				return false;
			}
			PaletteBlocks.Add(Block);
		}

		const TArray<TSharedPtr<FJsonValue>>* Layers = nullptr;
		if (!Root->TryGetArrayField(TEXT("layers"), Layers) || Layers->Num() != Out.Size.Z)
		{
			OutError = FString::Printf(TEXT("'layers' treba %d slojeva (visina iz 'size')"), Out.Size.Z);
			return false;
		}
		for (int32 Z = 0; Z < Layers->Num(); Z++)
		{
			TArray<FStructureBlock>& Layer = Out.Layers.AddDefaulted_GetRef();
			for (const TSharedPtr<FJsonValue>& Value : (*Layers)[Z]->AsArray())
			{
				const TArray<TSharedPtr<FJsonValue>>* Cell = nullptr;
				if (!Value.IsValid() || !Value->TryGetArray(Cell) || Cell->Num() != 3)
				{
					OutError = FString::Printf(TEXT("sloj %d: blok treba [x, y, indeks u paleti]"), Z + 1);
					return false;
				}
				const int32 X = (int32)(*Cell)[0]->AsNumber();
				const int32 Y = (int32)(*Cell)[1]->AsNumber();
				const int32 Index = (int32)(*Cell)[2]->AsNumber();
				if (X < 0 || X >= Out.Size.X || Y < 0 || Y >= Out.Size.Y || !PaletteBlocks.IsValidIndex(Index))
				{
					OutError = FString::Printf(TEXT("sloj %d: blok [%d, %d, %d] je izvan gradevine ili palete"), Z + 1, X, Y, Index);
					return false;
				}
				FStructureBlock Block = PaletteBlocks[Index];
				Block.Offset = FIntVector(X, Y, Z);
				Layer.Add(Block);
			}
		}
		return true;
	}

	/**
	 * Postavi blokove jednog sloja: prvo pune kocke, pa ostalo (gumb treba blok na
	 * kojem visi). Blok koji jos nema oslonac ceka u Waiting i pokusava ponovno
	 * nakon svakog sloja. Vraca broj postavljenih blokova.
	 */
	int32 PlaceStructureLayer(AVoxelWorld* World, const UBlockRegistry* Registry, const FIntVector& Origin,
		const TArray<FStructureBlock>& Layer, TArray<FStructureBlock>& Waiting)
	{
		int32 Placed = 0;
		for (int32 Pass = 0; Pass < 2; Pass++)
		{
			for (const FStructureBlock& Block : Layer)
			{
				const FBlockDefinition* Def = Registry->GetBlockDefinition(Block.Type);
				const bool bFullCube = Def && Def->bFullCube;
				if (bFullCube != (Pass == 0))
				{
					continue;
				}
				if (World->PlaceBlockAt(Origin + Block.Offset, Block.Type, Block.State))
				{
					Placed++;
				}
				else
				{
					Waiting.Add(Block);
				}
			}
		}

		// Sve dok se nesto postavlja: novi blok moze biti oslonac sljedecem
		bool bProgress = true;
		while (bProgress)
		{
			bProgress = false;
			for (int32 Index = Waiting.Num() - 1; Index >= 0; Index--)
			{
				if (World->PlaceBlockAt(Origin + Waiting[Index].Offset, Waiting[Index].Type, Waiting[Index].State))
				{
					Waiting.RemoveAt(Index);
					Placed++;
					bProgress = true;
				}
			}
		}
		return Placed;
	}

	AVoxelWorld* FindVoxelWorldForStructures(UWorld* World)
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

/**
 * voxel.build <ime> [instant] - slozi gradevinu iz Content/Data/Structures/<ime>.json
 * ispred igraca, sloj po sloj ([BUILD] u logu). Bez imena ispise dostupne nacrte.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBuildCmd(
	TEXT("voxel.build"),
	TEXT("Slozi gradevinu po nacrtu ispred igraca: voxel.build <ime> [instant]. Bez imena ispise nacrte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForStructures(World) : nullptr;
			if (!VoxelWorld)
			{
				return;
			}
			if (Args.Num() == 0)
			{
				TArray<FString> Files;
				IFileManager::Get().FindFiles(Files, *(StructureDirectory() / TEXT("*.json")), true, false);
				UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] nacrti u %s: %s"), *StructureDirectory(),
					Files.Num() > 0 ? *FString::Join(Files, TEXT(", ")).Replace(TEXT(".json"), TEXT("")) : TEXT("nema nijednog"));
				return;
			}
			VoxelWorld->BuildStructure(Args[0], Args.Num() > 1 && Args[1].Equals(TEXT("instant"), ESearchCase::IgnoreCase));
		}));

/**
 * voxel.buildtest [ime] - slozi gradevinu (default green-atv) i provjeri da svaki
 * blok nacrta stoji na svom mjestu u svom stanju ([BUILD] u logu). Headless run
 * se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBuildTestCmd(
	TEXT("voxel.buildtest"),
	TEXT("Slozi gradevinu po nacrtu i provjeri svaki blok: voxel.buildtest [ime]."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForStructures(World) : nullptr)
			{
				const float Duration = VoxelWorld->RunBuildTest(Args.Num() > 0 ? Args[0] : FString(GDefaultStructure));
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
			}
		}));

bool AVoxelWorld::FindStructureOrigin(const FIntVector& Size, FIntVector& OutOrigin) const
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player)
	{
		return false;
	}

	// Gradevina se ne zakrece (smjerovi blokova ostaju kao u nacrtu): stoji
	// StructureDistance blokova od igraca u vodoravnom smjeru njegovog pogleda,
	// poravnata po sredini na drugoj osi
	const FIntVector PlayerCell = WorldToGrid(Player->GetActorLocation());
	const FVector Look = Player->GetControlRotation().Vector();
	FIntVector Origin = PlayerCell;
	if (FMath::Abs(Look.X) >= FMath::Abs(Look.Y))
	{
		Origin.X = Look.X >= 0. ? PlayerCell.X + StructureDistance : PlayerCell.X - StructureDistance - (Size.X - 1);
		Origin.Y = PlayerCell.Y - Size.Y / 2;
	}
	else
	{
		Origin.Y = Look.Y >= 0. ? PlayerCell.Y + StructureDistance : PlayerCell.Y - StructureDistance - (Size.Y - 1);
		Origin.X = PlayerCell.X - Size.X / 2;
	}

	// Najnizi sloj stoji na najvisem bloku pod tlocrtom, da nista ne zavrsi u tlu
	int32 Top = WorldMinZ;
	for (int32 X = 0; X < Size.X; X++)
	{
		for (int32 Y = 0; Y < Size.Y; Y++)
		{
			const int32 Start = FMath::Min(PlayerCell.Z + 16, WorldMaxZ);
			for (int32 Z = Start; Z >= FMath::Max(Start - 64, WorldMinZ); Z--)
			{
				if (GetBlockTypeAt(FIntVector(Origin.X + X, Origin.Y + Y, Z)) != EBlockType::Air)
				{
					Top = FMath::Max(Top, Z);
					break;
				}
			}
		}
	}
	Origin.Z = Top + 1;
	if (Origin.Z + Size.Z - 1 > WorldMaxZ)
	{
		return false;
	}
	OutOrigin = Origin;
	return true;
}

bool AVoxelWorld::BuildStructure(const FString& Name, bool bInstant)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	TSharedRef<FStructureJob> Job = MakeShared<FStructureJob>();
	Job->Name = Name;
	FString Error;
	if (!Registry || !LoadStructure(Registry, Name, Job->Structure, Error))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] %s: %s"), *Name, Registry ? *Error : TEXT("nema registryja"));
		return false;
	}
	if (!FindStructureOrigin(Job->Structure.Size, Job->Origin))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] %s: nema igraca ili gradevina ne stane ispod vrha svijeta"), *Name);
		return false;
	}

	const FVoxelStructure& Structure = Job->Structure;
	UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s (%s): %d x %d x %d, slojeva %d, blokova %d, ugao na (%d,%d,%d)"),
		*Name, *Structure.DisplayName, Structure.Size.X, Structure.Size.Y, Structure.Size.Z,
		Structure.Layers.Num(), Structure.NumBlocks(), Job->Origin.X, Job->Origin.Y, Job->Origin.Z);

	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	const auto Step = [WeakThis, Job]()
	{
		AVoxelWorld* World = WeakThis.Get();
		const UBlockRegistry* StepRegistry = World ? UBlockRegistry::Get(World) : nullptr;
		if (!StepRegistry)
		{
			return true;
		}
		const TArray<FStructureBlock>& Layer = Job->Structure.Layers[Job->NextLayer];
		const int32 Placed = PlaceStructureLayer(World, StepRegistry, Job->Origin, Layer, Job->Waiting);
		Job->Placed += Placed;
		Job->NextLayer++;
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s sloj %d od %d: blokova u sloju %d, postavljeno %d, ceka oslonac %d"),
			*Job->Name, Job->NextLayer, Job->Structure.Layers.Num(), Layer.Num(), Placed, Job->Waiting.Num());
		if (Job->NextLayer < Job->Structure.Layers.Num())
		{
			return false;
		}

		for (const FStructureBlock& Block : Job->Waiting)
		{
			const FIntVector Pos = Job->Origin + Block.Offset;
			UE_LOG(LogVoxelBlocks, Warning, TEXT("[BUILD] %s: %s nije postavljen na (%d,%d,%d) - mjesto je zauzeto ili blok nema oslonac"),
				*Job->Name, *DescribeBlock(StepRegistry, Block.Type, Block.State), Pos.X, Pos.Y, Pos.Z);
		}
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s GOTOVO: postavljeno %d od %d blokova"),
			*Job->Name, Job->Placed, Job->Structure.NumBlocks());
		return true;
	};

	if (bInstant)
	{
		while (!Step())
		{
		}
		return Job->Placed == Structure.NumBlocks();
	}

	// Prvi sloj odmah, svaki sljedeci nakon StructureLayerSeconds
	if (!Step())
	{
		GetWorldTimerManager().SetTimer(Job->Timer, FTimerDelegate::CreateLambda([WeakThis, Job, Step]()
		{
			if (Step())
			{
				if (AVoxelWorld* World = WeakThis.Get())
				{
					World->GetWorldTimerManager().ClearTimer(Job->Timer);
				}
			}
		}), StructureLayerSeconds, true);
	}
	return true;
}

float AVoxelWorld::RunBuildTest(const FString& Name)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	FVoxelStructure Structure;
	FIntVector Origin;
	FString Error;
	if (!Registry || !LoadStructure(Registry, Name, Structure, Error))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] test %s: %s"), *Name, Registry ? *Error : TEXT("nema registryja"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] test GOTOVO: nacrt nije ucitan -> FAIL"));
		return 0.f;
	}

	TSharedRef<int32> Failures = MakeShared<int32>(0);
	const auto Check = [Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		*Failures += bOk ? 0 : 1;
	};

	// 1. Svaki blok nacrta ima mesh i materijal (inace bi bio siva kocka ili nevidljiv)
	BuildBlockAssetCache();
	{
		TSet<EBlockType> Types;
		for (const TArray<FStructureBlock>& Layer : Structure.Layers)
		{
			for (const FStructureBlock& Block : Layer)
			{
				Types.Add(Block.Type);
			}
		}
		FString Missing;
		for (const EBlockType Type : Types)
		{
			const FBlockAssets* Assets = BlockAssetCache.Find(Type);
			if (!Assets || !Assets->Mesh || !Assets->Material)
			{
				Missing += TEXT(" ") + DescribeBlock(Registry, Type, 0);
			}
		}
		Check(Missing.IsEmpty(), FString::Printf(TEXT("asseti: vrsta blokova %d, bez mesha ili materijala:%s"),
			Types.Num(), Missing.IsEmpty() ? TEXT(" nijedna") : *Missing));
	}

	// 2. Obris bloka koji visi na susjedu dodiruje stranicu celije prema osloncu.
	// Time se provjerava zakret stanja (x pa yaw) i pomak gornje ploce.
	{
		int32 Checked = 0;
		FString Wrong;
		TSet<uint32> Seen;
		for (const TArray<FStructureBlock>& Layer : Structure.Layers)
		{
			for (const FStructureBlock& Block : Layer)
			{
				const FBlockDefinition* Def = Registry->GetBlockDefinition(Block.Type);
				bool bAlreadySeen = false;
				Seen.Add(((uint32)Block.Type << 8) | Block.State, &bAlreadySeen);
				if (!Def || bAlreadySeen)
				{
					continue;
				}

				// Smjer od bloka prema osloncu
				FIntVector Toward = FIntVector::ZeroValue;
				const FString Face = Def->GetStatePropertyValue(Block.State, TEXT("face"));
				switch (Def->Behavior)
				{
				case EBlockBehavior::FaceAttached:
				case EBlockBehavior::Lever:
				case EBlockBehavior::Button:
					Toward = Face == TEXT("floor") ? FIntVector(0, 0, -1) : Face == TEXT("ceiling") ? FIntVector(0, 0, 1) : Def->GetFacing(Block.State) * -1;
					break;
				case EBlockBehavior::WallSign:
				case EBlockBehavior::WallTorch:
				case EBlockBehavior::RedstoneWallTorch:
					Toward = Def->GetFacing(Block.State) * -1;
					break;
				case EBlockBehavior::Slab:
					Toward = Def->GetStatePropertyValue(Block.State, TEXT("type")) == TEXT("top") ? FIntVector(0, 0, 1) : FIntVector(0, 0, -1);
					break;
				default:
					break;
				}
				if (Toward == FIntVector::ZeroValue)
				{
					continue;
				}

				const FBox Box = GetBlockOutlineBox(Block.Type, Block.State);
				const FVector Direction(Toward);
				const float Reach = (float)FMath::Max(Box.Min | Direction, Box.Max | Direction);
				const float Far = (float)FMath::Min(Box.Min | Direction, Box.Max | Direction);
				Checked++;
				// Dodiruje stranicu prema osloncu (pola bloka od sredine) i ne ispunjava celiju do suprotne
				if (!FMath::IsNearlyEqual(Reach, BlockSize * 0.5f, 0.5f) || (Far < -BlockSize * 0.5f + 1.f && Def->Behavior != EBlockBehavior::Slab))
				{
					Wrong += FString::Printf(TEXT(" %s (doseg %.1f, drugi kraj %.1f)"), *DescribeBlock(Registry, Block.Type, Block.State), Reach, Far);
				}
				else if (Def->Behavior == EBlockBehavior::Slab && !FMath::IsNearlyEqual(Far, 0.f, 0.5f))
				{
					Wrong += FString::Printf(TEXT(" %s (ploca od %.1f do %.1f)"), *DescribeBlock(Registry, Block.Type, Block.State), Far, Reach);
				}
			}
		}
		Check(Wrong.IsEmpty(), FString::Printf(TEXT("obrisi: provjereno stanja %d, obris ne dodiruje oslonac:%s"),
			Checked, Wrong.IsEmpty() ? TEXT(" nijedan") : *Wrong));
	}

	// 3. Gradnja sloj po sloj, odjednom
	if (!FindStructureOrigin(Structure.Size, Origin))
	{
		Check(false, TEXT("mjesto: nema igraca ili gradevina ne stane ispod vrha svijeta"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] test GOTOVO: neuspjelih provjera %d -> FAIL"), *Failures);
		return 0.f;
	}
	UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] test %s (%s): %d x %d x %d, ugao na (%d,%d,%d)"), *Name, *Structure.DisplayName,
		Structure.Size.X, Structure.Size.Y, Structure.Size.Z, Origin.X, Origin.Y, Origin.Z);

	TArray<FStructureBlock> Waiting;
	for (int32 Z = 0; Z < Structure.Layers.Num(); Z++)
	{
		const int32 Placed = PlaceStructureLayer(this, Registry, Origin, Structure.Layers[Z], Waiting);
		UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] sloj %d od %d: blokova u sloju %d, postavljeno %d, ceka oslonac %d"),
			Z + 1, Structure.Layers.Num(), Structure.Layers[Z].Num(), Placed, Waiting.Num());
	}
	Check(Waiting.Num() == 0, FString::Printf(TEXT("gradnja: blokova %d, nepostavljenih %d (0)"), Structure.NumBlocks(), Waiting.Num()));

	// 4. Svaki blok stoji na svom mjestu u svom stanju - odmah i nakon 2 s
	// (blok bez oslonca otpadne kad mu se promijeni susjed)
	const auto Verify = [this, Registry, Structure, Origin, Check](const TCHAR* When)
	{
		int32 Wrong = 0;
		FString Detail;
		for (const TArray<FStructureBlock>& Layer : Structure.Layers)
		{
			for (const FStructureBlock& Block : Layer)
			{
				const FIntVector Pos = Origin + Block.Offset;
				const EBlockType Type = GetBlockTypeAt(Pos);
				const uint16 State = GetBlockStateAt(Pos);
				if (Type != Block.Type || State != Block.State)
				{
					Wrong++;
					Detail += FString::Printf(TEXT(" (%d,%d,%d) je %s, treba %s;"), Block.Offset.X, Block.Offset.Y, Block.Offset.Z,
						*DescribeBlock(Registry, Type, State), *DescribeBlock(Registry, Block.Type, Block.State));
				}
			}
		}
		Check(Wrong == 0, FString::Printf(TEXT("%s: provjereno blokova %d, krivih %d (0)%s"), When, Structure.NumBlocks(), Wrong, *Detail));
	};
	Verify(TEXT("odmah nakon gradnje"));

	const float Duration = 2.f;
	TWeakObjectPtr<AVoxelWorld> WeakThis(this);
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([WeakThis, Verify, Failures]()
	{
		if (WeakThis.IsValid())
		{
			Verify(TEXT("nakon 2 s"));
			UE_LOG(LogVoxelBlocks, Log, TEXT("[BUILD] test GOTOVO: neuspjelih provjera %d -> %s"), *Failures, *Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
		}
	}), Duration, false);
	return Duration;
}
