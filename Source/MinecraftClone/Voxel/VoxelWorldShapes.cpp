// Oblici iz Minecrafta (Docs/PLAN_AllBlocks.md, korak 4): voxel.shapetest.
// Modele i stanja pise Scripts/build_block_data.py iz blockstates i modela u jaru.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.shapetest - provjeri blokove s modelom iz koraka 4 ([SHAPE] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelShapeTestCmd(
	TEXT("voxel.shapetest"),
	TEXT("Provjeri ploce, tepihe, lanac i drvene gumbe iz Minecrafta: modele, postavljanje, oslonac, plijen i recepte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunShapeTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunShapeTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SHAPE] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SHAPE] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto ItemName = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString();
	};
	const auto Height = [this](EBlockType Type, uint16 State)
	{
		return GetBlockOutlineBox(Type, State).GetSize().Z / BlockSize * 16.0;
	};

	// Novi AItemDrop-ovi od zadnjeg poziva, po vrsti; maknu se da ne padnu igracu u inventar
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};

	// 1. Svaki generirani blok s modelom ima model za svako stanje i ponasanje iz svoje klase
	{
		TArray<TSharedPtr<FJsonValue>> Entries;
		FString Json;
		FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Generated/Blocks.json")));
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Entries);
		int32 WithModel = 0;
		int32 Complete = 0;
		TArray<FString> Broken;
		for (const TSharedPtr<FJsonValue>& Entry : Entries)
		{
			if (!Entry->AsObject()->HasField(TEXT("model")))
			{
				continue;
			}
			WithModel++;
			const FString Name = Entry->AsObject()->GetStringField(TEXT("blockType"));
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name);
			const FBlockDefinition* Def = Value != INDEX_NONE ? Registry->GetBlockDefinition((EBlockType)Value) : nullptr;
			// Model nije puna kocka, osim bacve, visoke peci i dimilice: puna neprozirna kocka s modelom po stanju (dio 7a, 7b)
			const bool bOpaqueModel = Def && (Def->Behavior == EBlockBehavior::Barrel || Def->Behavior == EBlockBehavior::Furnace);
			// Ponasanje None samo kad ga generator izricito navodi: klasa bez pravila postavljanja i opstanka (teska jezgra)
			const bool bBehavior = Def && (Def->Behavior != EBlockBehavior::None || Entry->AsObject()->GetStringField(TEXT("behavior")) == TEXT("None"));
			bool bOk = Def && Def->Models.Num() > 0 && bBehavior && (!Def->bFullCube || bOpaqueModel);
			for (int32 State = 0; bOk && State < Def->GetNumStates(); State++)
			{
				bOk &= Def->Models.IsValidIndex(Def->GetStateModel(State)) && Def->Models[Def->GetStateModel(State)].IsValid();
			}
			Complete += bOk ? 1 : 0;
			if (!bOk)
			{
				Broken.Add(Name);
			}
		}
		Check(WithModel > 0 && Complete == WithModel,
			FString::Printf(TEXT("blokovi s modelom: potpunih %d od %d%s"), Complete, WithModel,
				Broken.Num() ? *(TEXT(", nepotpuni: ") + FString::Join(Broken, TEXT(", "))) : TEXT("")));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 6));
	const FIntVector Up(0, 0, 1);
	const FVector LookDown(0.2, 0.3, -0.9);
	TArray<FIntVector> Built;
	const auto Build = [this, &Built](const FIntVector& Pos, EBlockType Type)
	{
		PlaceBlockAt(Pos, Type);
		Built.Add(Pos);
	};

	// 2. Hrastova ploca: donja, druga polovica odozgo daje dvostruku, dvostruka ispusti dvije
	{
		const FIntVector Floor = Base;
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const FVector Hit = GridToWorld(Floor.X, Floor.Y, Floor.Z) + FVector(0, 0, BlockSize * 0.5);
		const bool bPlaced = PlaceItemAt(Pos, EItemType::OakSlab, Up, LookDown, &Hit);
		const FString First = Property(Pos, TEXT("type"));
		const double FirstHeight = Height(EBlockType::OakSlab, GetBlockStateAt(Pos));
		const FVector TopHit = GridToWorld(Pos.X, Pos.Y, Pos.Z);
		PlaceItemAt(Pos + Up, EItemType::OakSlab, Up, LookDown, &TopHit);
		const FString Second = Property(Pos, TEXT("type"));
		DestroyBlockAt(Pos, true);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bPlaced && First == TEXT("bottom") && FMath::IsNearlyEqual(FirstHeight, 8.0, 0.05) && Second == TEXT("double")
			&& Drops.FindRef(EItemType::OakSlab) == 2 && Drops.Num() == 1,
			FString::Printf(TEXT("hrastova ploca: %s visine %.1f (bottom, 8), druga polovica -> %s (double), lom ispusti %d ploca (2)"),
				*First, FirstHeight, *Second, Drops.FindRef(EItemType::OakSlab)));
	}

	// 3. Tepih: visok 1 piksel, drzi se dok ispod nije zrak (i na tepihu); bez oslonca ispadne
	{
		const FIntVector Floor = Base + FIntVector(2, 0, 0);
		PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = PlaceItemAt(Pos, EItemType::RedCarpet, Up, LookDown);
		const bool bOnCarpet = PlaceItemAt(Pos + Up, EItemType::WhiteCarpet, Up, LookDown);
		const double CarpetHeight = Height(EBlockType::RedCarpet, 0);
		DestroyBlockAt(Floor, false);
		const bool bFell = GetBlockTypeAt(Pos) == EBlockType::Air && GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bPlaced && bOnCarpet && FMath::IsNearlyEqual(CarpetHeight, 1.0, 0.05) && bFell
			&& Drops.FindRef(EItemType::RedCarpet) == 1 && Drops.FindRef(EItemType::WhiteCarpet) == 1,
			FString::Printf(TEXT("tepih: visina %.1f piksela (1), na tepihu %s; bez kamena ispod oba otpala %s, ispalo crvenih %d i bijelih %d (1, 1)"),
				CarpetHeight, bOnCarpet ? TEXT("stoji") : TEXT("NE STOJI"), bFell ? TEXT("da") : TEXT("NE"),
				Drops.FindRef(EItemType::RedCarpet), Drops.FindRef(EItemType::WhiteCarpet)));
	}

	// 4. Lanac se postavlja po osi kliknute stranice, kao deblo
	{
		const FIntVector Pos = Base + FIntVector(4, 0, 2);
		PlaceItemAt(Pos, EItemType::IronChain, FIntVector(1, 0, 0), LookDown);
		const FString AxisX = Property(Pos, TEXT("axis"));
		DestroyBlockAt(Pos, false);
		PlaceItemAt(Pos, EItemType::IronChain, Up, LookDown);
		const FString AxisY = Property(Pos, TEXT("axis"));
		const bool bPassable = !GetBlockOutlineBox(EBlockType::IronChain, 0).IsValid
			|| GetBlockOutlineBox(EBlockType::IronChain, 0).GetSize().X < BlockSize;
		DestroyBlockAt(Pos, false);
		Check(AxisX == TEXT("x") && AxisY == TEXT("y") && bPassable,
			FString::Printf(TEXT("lanac: klik na istocnu stranicu %s (x), na gornju %s (y), obris uzi od bloka %s"),
				*AxisX, *AxisY, bPassable ? TEXT("da") : TEXT("NE")));
	}

	// 5. Hrastov gumb: ostaje pritisnut 30 tickova (ticksToStayPressed iz jara)
	{
		const FIntVector Floor = Base + FIntVector(6, 0, 0);
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = PlaceItemAt(Pos, EItemType::OakButton, Up, LookDown);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::OakButton);
		UseBlockAt(Pos);
		for (int32 i = 0; i < 29; i++)
		{
			StepBlockTick();
		}
		const FString Before = Property(Pos, TEXT("powered"));
		StepBlockTick();
		const FString After = Property(Pos, TEXT("powered"));
		DestroyBlockAt(Pos, false);
		Check(bPlaced && Def && Def->PressTicks == 30 && Before == TEXT("true") && After == TEXT("false"),
			FString::Printf(TEXT("hrastov gumb: pressTicks %d (30), nakon 29 tickova %s, nakon 30 %s (true, false)"),
				Def ? Def->PressTicks : -1, *Before, *After));
	}

	// 6. Recepti iz jara: sest ploca od tri daske, tri tepiha od dvije vune, gumb od jedne daske
	{
		const EItemType N = EItemType::None;
		const auto Result = [&](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *ItemName(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("nista"));
		};
		const EItemType P = EItemType::SprucePlanks;
		const FString Slab = Result({ N, N, N, P, P, P, N, N, N }, 3);
		const FString Carpet = Result({ EItemType::LimeWool, EItemType::LimeWool, N, N }, 2);
		const FString Button = Result({ N, EItemType::CherryPlanks, N, N }, 2);
		const EItemType S = EItemType::StoneBricks;
		const FString BrickSlab = Result({ S, S, S, N, N, N, N, N, N }, 3);
		Check(Slab == TEXT("SpruceSlab x6") && Carpet == TEXT("LimeCarpet x3") && Button == TEXT("CherryButton x1")
			&& BrickSlab == TEXT("StoneBrickSlab x6"),
			FString::Printf(TEXT("recepti: tri smrekove daske %s, dvije vune %s, tresnjina daska %s, tri kamene cigle %s"),
				*Slab, *Carpet, *Button, *BrickSlab));
	}

	for (const FIntVector& Pos : Built)
	{
		DestroyBlockAt(Pos, false);
	}
	NewDrops();

	UE_LOG(LogVoxelBlocks, Log, TEXT("[SHAPE] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
