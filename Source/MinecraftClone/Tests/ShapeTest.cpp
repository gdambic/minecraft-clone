// voxel.shapetest: blokovi s modelom iz koraka 4 (Docs/PLAN_AllBlocks.md) - model za svako stanje, ploca, tepih, os lanca,
// drveni gumb i recepti ([SHAPE] u logu). Modele i stanja pise Scripts/build_block_data.py iz blockstates i modela u jaru.
// Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "FaceAttachedBlock.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

class FShapeTest : public FVoxelTest
{
public:
	FShapeTest() : FVoxelTest(TEXT("[SHAPE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FShapeTest> GShapeTestCommand(
	TEXT("voxel.shapetest"),
	TEXT("Provjeri ploce, tepihe, lanac i drvene gumbe iz Minecrafta: modele, postavljanje, oslonac, plijen i recepte."));

float FShapeTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto ItemName = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetValueName(World->GetBlockStateAt(Pos), Name) : FString();
	};
	const auto Height = [World](EBlockType Type, uint16 State)
	{
		return World->GetBlockOutlineBox(Type, State).GetSize().Z / VoxelConstants::BlockSize * 16.0;
	};

	// Novi AItemDrop-ovi od zadnjeg poziva, po vrsti; maknu se da ne padnu igracu u inventar
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [World, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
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

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 6));
	const FIntVector Up(0, 0, 1);
	const FVector LookDown(0.2, 0.3, -0.9);
	TArray<FIntVector> Built;
	const auto Build = [World, &Built](const FIntVector& Pos, EBlockType Type)
	{
		World->PlaceBlockAt(Pos, Type);
		Built.Add(Pos);
	};

	// 2. Hrastova ploca: donja, druga polovica odozgo daje dvostruku, dvostruka ispusti dvije
	{
		const FIntVector Floor = Base;
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const FVector Hit = World->GridToWorld(Floor.X, Floor.Y, Floor.Z) + FVector(0, 0, VoxelConstants::BlockSize * 0.5);
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::OakSlab, Up, LookDown, &Hit);
		const FString First = Property(Pos, TEXT("type"));
		const double FirstHeight = Height(EBlockType::OakSlab, World->GetBlockStateAt(Pos));
		const FVector TopHit = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		World->PlaceItemAt(Pos + Up, EItemType::OakSlab, Up, LookDown, &TopHit);
		const FString Second = Property(Pos, TEXT("type"));
		World->DestroyBlockAt(Pos, true);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bPlaced && First == TEXT("bottom") && FMath::IsNearlyEqual(FirstHeight, 8.0, 0.05) && Second == TEXT("double")
			&& Drops.FindRef(EItemType::OakSlab) == 2 && Drops.Num() == 1,
			FString::Printf(TEXT("hrastova ploca: %s visine %.1f (bottom, 8), druga polovica -> %s (double), lom ispusti %d ploca (2)"),
				*First, FirstHeight, *Second, Drops.FindRef(EItemType::OakSlab)));
	}

	// 3. Tepih: visok 1 piksel, drzi se dok ispod nije zrak (i na tepihu); bez oslonca ispadne
	{
		const FIntVector Floor = Base + FIntVector(2, 0, 0);
		World->PlaceBlockAt(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::RedCarpet, Up, LookDown);
		const bool bOnCarpet = World->PlaceItemAt(Pos + Up, EItemType::WhiteCarpet, Up, LookDown);
		const double CarpetHeight = Height(EBlockType::RedCarpet, 0);
		World->DestroyBlockAt(Floor, false);
		const bool bFell = World->GetBlockTypeAt(Pos) == EBlockType::Air && World->GetBlockTypeAt(Pos + Up) == EBlockType::Air;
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
		World->PlaceItemAt(Pos, EItemType::IronChain, FIntVector(1, 0, 0), LookDown);
		const FString AxisX = Property(Pos, TEXT("axis"));
		World->DestroyBlockAt(Pos, false);
		World->PlaceItemAt(Pos, EItemType::IronChain, Up, LookDown);
		const FString AxisY = Property(Pos, TEXT("axis"));
		const bool bPassable = !World->GetBlockOutlineBox(EBlockType::IronChain, 0).IsValid
			|| World->GetBlockOutlineBox(EBlockType::IronChain, 0).GetSize().X < VoxelConstants::BlockSize;
		World->DestroyBlockAt(Pos, false);
		Check(AxisX == TEXT("x") && AxisY == TEXT("y") && bPassable,
			FString::Printf(TEXT("lanac: klik na istocnu stranicu %s (x), na gornju %s (y), obris uzi od bloka %s"),
				*AxisX, *AxisY, bPassable ? TEXT("da") : TEXT("NE")));
	}

	// 5. Hrastov gumb: ostaje pritisnut 30 tickova (ticksToStayPressed iz jara)
	{
		const FIntVector Floor = Base + FIntVector(6, 0, 0);
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::OakButton, Up, LookDown);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::OakButton);
		World->UseBlockAt(Pos);
		for (int32 i = 0; i < 29; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const FString Before = Property(Pos, TEXT("powered"));
		World->GetClock()->StepServerTick();
		const FString After = Property(Pos, TEXT("powered"));
		World->DestroyBlockAt(Pos, false);
		const int32 PressTicks = Def && Def->Behavior == EBlockBehavior::Button ? static_cast<const FButtonBlock&>(Def->GetBehavior()).GetPressTicks() : -1;
		Check(bPlaced && PressTicks == 30 && Before == TEXT("true") && After == TEXT("false"),
			FString::Printf(TEXT("hrastov gumb: pressTicks %d (30), nakon 29 tickova %s, nakon 30 %s (true, false)"),
				PressTicks, *Before, *After));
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
		World->DestroyBlockAt(Pos, false);
	}
	NewDrops();

	Finish();
	return 1.0f;
}

#endif
