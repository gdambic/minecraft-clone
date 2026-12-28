// Znakovi (Docs/PLAN_AllBlocks.md, korak 4f1): voxel.signtest. Modele pise Scripts/build_block_data.py
// iz entitetskih modela u dumpu (SignRenderer, HangingSignRenderer), a pravila su u PlaceItemAt i
// CanBlockSurvive, prepisana iz bytecodea StandingSignBlock, WallSignBlock, CeilingHangingSignBlock,
// WallHangingSignBlock i StandingAndWallBlockItem. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.signtest - provjeri stojece, zidne i visece znakove ([SIGN] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSignTestCmd(
	TEXT("voxel.signtest"),
	TEXT("Provjeri znakove: modele i obris po stanju, postavljanje, oslonac, plijen i recepte."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunSignTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunSignTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	if (!Player || !Registry || !Recipes)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SIGN] test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SIGN] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto ItemName = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const auto Describe = [this, Registry, BlockEnum](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		FString Result = BlockEnum->GetNameStringByValue((int64)Type);
		for (const TCHAR* Name : { TEXT("rotation"), TEXT("attached"), TEXT("facing") })
		{
			const FString Value = Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString();
			Result += Value.IsEmpty() ? FString() : FString::Printf(TEXT(" %s=%s"), Name, *Value);
		}
		return Result;
	};
	// Obris u Minecraftovim pikselima celije (x, y gore, z), kao u dumpu
	const auto Outline = [this](EBlockType Type, uint16 State)
	{
		const FBox Box = GetBlockOutlineBox(Type, State);
		const auto Px = [this](double Value) { return FMath::RoundToInt32((Value / BlockSize + 0.5) * 160.0) / 10.0; };
		return FString::Printf(TEXT("[%g,%g,%g,%g,%g,%g]"), Px(Box.Min.X), Px(Box.Min.Z), Px(Box.Min.Y), Px(Box.Max.X), Px(Box.Max.Z), Px(Box.Max.Y));
	};
	const auto StateOf = [Registry](EBlockType Type, const TCHAR* Name, const FString& Value)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		return Def ? Def->WithStatePropertyValue(0, Name, Value) : (uint16)0;
	};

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

	// 1. Svaki znak ima model za svako stanje; po deset vrsta drva od svake od cetiri klase
	{
		int32 Counts[4] = { 0, 0, 0, 0 };
		TArray<FString> Broken;
		for (const FBlockDefinition& Def : Registry->GetAllBlockDefinitions())
		{
			const int32 Kind = Def.Behavior == EBlockBehavior::StandingSign ? 0 : Def.Behavior == EBlockBehavior::WallSign ? 1
				: Def.Behavior == EBlockBehavior::CeilingHangingSign ? 2 : Def.Behavior == EBlockBehavior::WallHangingSign ? 3 : -1;
			if (Kind < 0)
			{
				continue;
			}
			Counts[Kind]++;
			bool bOk = Def.Models.Num() > 0 && !Def.bFullCube;
			for (int32 State = 0; bOk && State < Def.GetNumStates(); State++)
			{
				const int32 Model = Def.GetStateModel(State);
				bOk &= Def.Models.IsValidIndex(Model) && Def.Models[Model].IsValid() && Def.Models[Model]->Quads.Num() > 0;
			}
			if (!bOk)
			{
				Broken.Add(BlockEnum->GetNameStringByValue((int64)Def.BlockType));
			}
		}
		Check(Counts[0] == 10 && Counts[1] == 10 && Counts[2] == 10 && Counts[3] == 10 && Broken.Num() == 0,
			FString::Printf(TEXT("znakovi: stojecih %d, zidnih %d, stropnih visecih %d, zidnih visecih %d (po 10); bez modela stanja %d %s"),
				Counts[0], Counts[1], Counts[2], Counts[3], Broken.Num(), *FString::Join(Broken, TEXT(", "))));
	}

	// 2. Obris po stanju prema dumpu: stojeci znak ima isti obris u svih 16 smjerova, stropni ovisi o smjeru
	{
		TSet<FString> Standing;
		for (int32 Rotation = 0; Rotation < 16; Rotation++)
		{
			Standing.Add(Outline(EBlockType::OakSign, StateOf(EBlockType::OakSign, TEXT("rotation"), FString::FromInt(Rotation))));
		}
		const FString Wall = Outline(EBlockType::OakWallSign, StateOf(EBlockType::OakWallSign, TEXT("facing"), TEXT("north")));
		const FString Ceiling0 = Outline(EBlockType::OakHangingSign, StateOf(EBlockType::OakHangingSign, TEXT("rotation"), TEXT("0")));
		const FString Ceiling2 = Outline(EBlockType::OakHangingSign, StateOf(EBlockType::OakHangingSign, TEXT("rotation"), TEXT("2")));
		const FString Ceiling4 = Outline(EBlockType::OakHangingSign, StateOf(EBlockType::OakHangingSign, TEXT("rotation"), TEXT("4")));
		const FString WallHanging = Outline(EBlockType::OakWallHangingSign, StateOf(EBlockType::OakWallHangingSign, TEXT("facing"), TEXT("west")));
		const FString StandingOne = Standing.Num() == 1 ? *Standing.CreateConstIterator() : FString::Printf(TEXT("%d razlicitih"), Standing.Num());
		Check(StandingOne == TEXT("[4,0,4,12,16,12]") && Wall == TEXT("[0,4.5,14,16,12.5,16]") && Ceiling0 == TEXT("[1,0,7,15,10,9]")
			&& Ceiling2 == TEXT("[3,0,3,13,16,13]") && Ceiling4 == TEXT("[7,0,1,9,10,15]") && WallHanging == TEXT("[6,0,0,10,16,16]"),
			FString::Printf(TEXT("obris: stojeci %s ([4,0,4,12,16,12] u svih 16), zidni north %s, stropni rotation 0 %s, 2 %s, 4 %s, zidni viseci west %s"),
				*StandingOne, *Wall, *Ceiling0, *Ceiling2, *Ceiling4, *WallHanging));
	}

	// 3. Model po renderu: ploca stojeceg znaka seze do 17.33 piksela (renderer: mjerilo 2/3), a znak
	//    zakrenut za 90 stupnjeva (rotation 4) lezi uz os sjever-jug
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::OakSign);
		const auto Bounds = [this, Def](int32 Rotation)
		{
			const int32 Model = Def ? Def->GetStateModel(Def->WithStatePropertyValue(0, TEXT("rotation"), FString::FromInt(Rotation))) : INDEX_NONE;
			return Def && Def->Models.IsValidIndex(Model) ? BlockModel::GetBounds(*Def->Models[Model], 16.f) : FBox(ForceInit);
		};
		const FBox Front = Bounds(0);
		const FBox Side = Bounds(4);
		const float Top = (float)Front.Max.Z + 8.f;
		Check(FMath::IsNearlyEqual(Top, 17.3333f, 0.01f) && FMath::IsNearlyEqual((float)Front.GetSize().X, 16.f, 0.01f)
			&& FMath::IsNearlyEqual((float)Side.GetSize().Y, 16.f, 0.01f) && Side.GetSize().X < 2.f,
			FString::Printf(TEXT("model stojeceg znaka: vrh %.2f px (17.33), sirina %.2f px uz X (16); rotation 4: uz Y %.2f (16), uz X %.2f (< 2)"),
				Top, Front.GetSize().X, Side.GetSize().Y, Side.GetSize().X));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1), Down(0, 0, -1), East(1, 0, 0);
	TArray<FIntVector> Built;
	const auto Solid = [this, &Built](const FIntVector& Pos, EBlockType Type = EBlockType::Stone)
	{
		PlaceBlockAt(Pos, Type);
		Built.AddUnique(Pos);
	};

	// 4. Stojeci znak: 16 smjerova po pogledu (convertToSegment(yRot + 180)), lice prema igracu
	{
		struct FLookCase { FVector Look; const TCHAR* Expected; };
		const FLookCase Cases[] = {
			{ FVector(0.0, 0.95, -0.3), TEXT("8") },     // pogled na jug: yRot 0
			{ FVector(0.95, 0.0, -0.3), TEXT("4") },     // istok: yRot -90
			{ FVector(-0.95, 0.0, -0.3), TEXT("12") },   // zapad: yRot 90
			{ FVector(0.67, 0.67, -0.3), TEXT("6") },    // jugoistok: yRot -45
			{ FVector(0.0, -0.95, -0.3), TEXT("0") },    // sjever: yRot 180
		};
		TArray<FString> Got;
		bool bAll = true;
		int32 Index = 0;
		for (const FLookCase& Case : Cases)
		{
			const FIntVector Pos = Base + FIntVector(2 * Index++, 0, 1);
			Solid(Pos + Down);
			PlaceItemAt(Pos, EItemType::OakSign, Up, Case.Look);
			Got.Add(Describe(Pos));
			bAll &= GetBlockTypeAt(Pos) == EBlockType::OakSign && Describe(Pos) == FString(TEXT("OakSign rotation=")) + Case.Expected;
			DestroyBlockAt(Pos, false);
		}
		Check(bAll, FString::Printf(TEXT("stojeci znak po pogledu jug, istok, zapad, jugoistok, sjever: %s (rotation 8, 4, 12, 6, 0)"), *FString::Join(Got, TEXT("; "))));
	}

	// 5. Zidni znak: klik na bocnu stranicu daje zidni znak koji gleda od bloka; drzi se cvrste tvari
	//    (isSolid) - stojeceg znaka da, ljestava ne, iako ljestve imaju koliziju
	{
		const FIntVector Wall = Base + FIntVector(0, 4, 1);
		Solid(Wall);
		const FIntVector Pos = Wall + East;
		PlaceItemAt(Pos, EItemType::OakSign, East, FVector(-0.95, 0.1, -0.2));
		const FString Placed = Describe(Pos);
		DestroyBlockAt(Pos, false);

		const FIntVector SignBase = Base + FIntVector(4, 4, 1);
		Solid(SignBase + Down);
		PlaceItemAt(SignBase, EItemType::OakSign, Up, FVector(0.0, 0.95, -0.3));
		const bool bOnSign = CanBlockSurvive(EBlockType::OakWallSign, StateOf(EBlockType::OakWallSign, TEXT("facing"), TEXT("east")), SignBase + East);
		const FIntVector LadderPos = Base + FIntVector(8, 4, 1);
		Solid(LadderPos + FIntVector(-1, 0, 0));
		PlaceBlockAt(LadderPos, EBlockType::Ladder, StateOf(EBlockType::Ladder, TEXT("facing"), TEXT("east")));
		Built.AddUnique(LadderPos);
		const bool bOnLadder = CanBlockSurvive(EBlockType::OakWallSign, StateOf(EBlockType::OakWallSign, TEXT("facing"), TEXT("east")), LadderPos + East);
		DestroyBlockAt(SignBase, false);
		Check(Placed == TEXT("OakWallSign facing=east") && bOnSign && !bOnLadder,
			FString::Printf(TEXT("zidni znak: klik na istocnu stranicu -> %s (OakWallSign facing=east); na stojecem znaku %s (da), na ljestvama %s (ne)"),
				*Placed, bOnSign ? TEXT("da") : TEXT("ne"), bOnLadder ? TEXT("da") : TEXT("ne")));
	}

	// 6. Bez oslonca: stojeci znak otpada kad nestane bloka ispod i ispusti znak; zidni isto
	{
		const FIntVector Pos = Base + FIntVector(0, 8, 1);
		Solid(Pos + Down);
		PlaceItemAt(Pos, EItemType::SpruceSign, Up, FVector(0.0, 0.95, -0.3));
		const bool bPlaced = GetBlockTypeAt(Pos) == EBlockType::SpruceSign;
		const FIntVector WallPos = Pos + Down + East;
		PlaceItemAt(WallPos, EItemType::SpruceSign, East, FVector(-0.95, 0.1, -0.2));
		const bool bWallPlaced = GetBlockTypeAt(WallPos) == EBlockType::SpruceWallSign;
		DestroyBlockAt(Pos + Down, false);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bPlaced && bWallPlaced && GetBlockTypeAt(Pos) == EBlockType::Air && GetBlockTypeAt(WallPos) == EBlockType::Air
			&& Drops.FindRef(EItemType::SpruceSign) == 2 && Drops.Num() == 1,
			FString::Printf(TEXT("bez oslonca: stojeci i zidni smrekov znak %s, ispalo SpruceSign %d (2)"),
				GetBlockTypeAt(Pos) == EBlockType::Air && GetBlockTypeAt(WallPos) == EBlockType::Air ? TEXT("otpali") : TEXT("OSTALI"),
				Drops.FindRef(EItemType::SpruceSign)));
	}

	// 7. Stropni viseci znak (CeilingHangingSignBlock.getStateForPlacement): pod punom donjom stranicom
	//    ravan i okrenut prema igracu (4 smjera), pod sredinom (ograda) ili uz Shift na V-lancima u 16 smjerova
	{
		const FVector LookSouthEast(0.67, 0.67, 0.3);
		const auto Hang = [&](const FIntVector& Pos, EBlockType Above, bool bShift)
		{
			Solid(Pos + Up, Above);
			PlaceItemAt(Pos, EItemType::OakHangingSign, Down, LookSouthEast, nullptr, bShift);
			const FString Result = Describe(Pos);
			DestroyBlockAt(Pos, false);
			return Result;
		};
		const FString UnderStone = Hang(Base + FIntVector(0, 12, -2), EBlockType::Stone, false);
		const FString UnderFence = Hang(Base + FIntVector(2, 12, -2), EBlockType::OakFence, false);
		const FString WithShift = Hang(Base + FIntVector(4, 12, -2), EBlockType::Stone, true);
		const FIntVector Air = Base + FIntVector(6, 12, -2);
		PlaceItemAt(Air, EItemType::OakHangingSign, Down, LookSouthEast);
		const bool bNoAir = GetBlockTypeAt(Air) == EBlockType::Air;
		Check(UnderStone == TEXT("OakHangingSign rotation=8 attached=false") && UnderFence == TEXT("OakHangingSign rotation=6 attached=true")
			&& WithShift == TEXT("OakHangingSign rotation=6 attached=true") && bNoAir,
			FString::Printf(TEXT("stropni viseci, pogled jugoistok: pod kamenom %s (rotation=8 attached=false), pod ogradom %s, uz Shift %s (rotation=6 attached=true); bez stropa %s"),
				*UnderStone, *UnderFence, *WithShift, bNoAir ? TEXT("nista") : *Describe(Air)));
	}

	// 8. Viseci znak ispod viseceg: ravan ako je gornji na osi pogleda, inace na V-lancima; otpada bez stropa
	{
		const FIntVector Top = Base + FIntVector(0, 16, -2);
		Solid(Top + Up);
		PlaceItemAt(Top, EItemType::OakHangingSign, Down, FVector(0.0, 0.95, 0.3));
		const FString Upper = Describe(Top);
		PlaceItemAt(Top + Down, EItemType::OakHangingSign, Down, FVector(0.1, 0.95, 0.3));
		const FString SameAxis = Describe(Top + Down);
		DestroyBlockAt(Top + Down, false);
		PlaceItemAt(Top + Down, EItemType::OakHangingSign, Down, FVector(0.95, 0.1, 0.3));
		const FString Across = Describe(Top + Down);
		DestroyBlockAt(Top + Up, false);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(Upper == TEXT("OakHangingSign rotation=8 attached=false") && SameAxis == TEXT("OakHangingSign rotation=8 attached=false")
			&& Across == TEXT("OakHangingSign rotation=4 attached=true") && GetBlockTypeAt(Top) == EBlockType::Air
			&& GetBlockTypeAt(Top + Down) == EBlockType::Air && Drops.FindRef(EItemType::OakHangingSign) == 2,
			FString::Printf(TEXT("ispod viseceg: gornji %s, donji po istoj osi %s (ravan), poprijeko %s (rotation=4 attached=true); bez stropa otpala oba, ispalo %d (2)"),
				*Upper, *SameAxis, *Across, Drops.FindRef(EItemType::OakHangingSign)));
	}

	// 9. Zidni viseci znak: klik na bocnu stranicu, greda uz kliknuti blok (canPlace); ne otpada kad
	//    oslonca nestane (WallHangingSignBlock nema canSurvive); greda ima koliziju
	{
		const FIntVector Wall = Base + FIntVector(0, 20, 1);
		Solid(Wall);
		const FIntVector Pos = Wall + East;
		PlaceItemAt(Pos, EItemType::OakHangingSign, East, FVector(-0.9, -0.2, -0.3));
		const FString Placed = Describe(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::OakWallHangingSign);
		const uint16 State = GetBlockStateAt(Pos);
		const bool bBeam = Def && Def->StateCollision.IsValidIndex(State) && Def->StateCollision[State].Num() == 1
			&& FMath::IsNearlyEqual((float)Def->StateCollision[State][0].Min.Z, 0.375f, 0.001f);
		const FIntVector Lone = Base + FIntVector(4, 20, 1);
		PlaceItemAt(Lone, EItemType::OakHangingSign, East, FVector(-0.9, -0.2, -0.3));
		const bool bLoneEmpty = GetBlockTypeAt(Lone) == EBlockType::Air;
		DestroyBlockAt(Wall, false);
		const bool bStays = GetBlockTypeAt(Pos) == EBlockType::OakWallHangingSign;
		DestroyBlockAt(Pos, true);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(Placed == TEXT("OakWallHangingSign facing=south") && bBeam && bLoneEmpty && bStays && Drops.FindRef(EItemType::OakHangingSign) == 1,
			FString::Printf(TEXT("zidni viseci: klik na istocnu stranicu, pogled zapad -> %s (facing=south); greda kolizija %s; u zraku %s; bez oslonca %s; lom ispusti %d (1)"),
				*Placed, bBeam ? TEXT("da") : TEXT("NE"), bLoneEmpty ? TEXT("nista") : TEXT("POSTAVLJEN"),
				bStays ? TEXT("ostaje") : TEXT("OTPAO"), Drops.FindRef(EItemType::OakHangingSign)));
	}

	// 10. Recepti iz jara: tri znaka od sest dasaka i stapa, sest visecih od dva lanca i sest oguljenih debala
	{
		const EItemType N = EItemType::None;
		const auto Result = [&](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *ItemName(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("nista"));
		};
		const EItemType P = EItemType::BirchPlanks;
		const EItemType L = EItemType::StrippedOakLog;
		const EItemType C = EItemType::IronChain;
		const FString Sign = Result({ P, P, P, P, P, P, N, EItemType::Stick, N }, 3);
		const FString Hanging = Result({ C, N, C, L, L, L, L, L, L }, 3);
		Check(Sign == TEXT("BirchSign x3") && Hanging == TEXT("OakHangingSign x6"),
			FString::Printf(TEXT("recepti: brezove daske i stap %s (BirchSign x3), lanci i oguljeno deblo %s (OakHangingSign x6)"), *Sign, *Hanging));
	}

	for (const FIntVector& Pos : Built)
	{
		DestroyBlockAt(Pos, false);
	}
	NewDrops();

	UE_LOG(LogVoxelBlocks, Log, TEXT("[SIGN] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
