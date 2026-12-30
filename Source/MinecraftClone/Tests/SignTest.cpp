// voxel.signtest: znakovi (Docs/PLAN_AllBlocks.md, korak 4f1) - stojeci, zidni i visece znakovi, obris po stanju, oslonac,
// plijen i recepti ([SIGN] u logu). Modele pise Scripts/build_block_data.py iz entitetskih modela u dumpu, a pravila su u
// PlaceItemAt i CanBlockSurvive. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FSignTest : public FVoxelTest
{
public:
	FSignTest() : FVoxelTest(TEXT("[SIGN]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FSignTest> GSignTestCommand(
	TEXT("voxel.signtest"),
	TEXT("Provjeri znakove: modele i obris po stanju, postavljanje, oslonac, plijen i recepte."));

float FSignTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto ItemName = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const auto Describe = [World, this, BlockEnum](const FIntVector& Pos)
	{
		const EBlockType Type = World->GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		FString Result = BlockEnum->GetNameStringByValue((int64)Type);
		for (const TCHAR* Name : { TEXT("rotation"), TEXT("attached"), TEXT("facing") })
		{
			const FString Value = Def ? Def->GetValueName(World->GetBlockStateAt(Pos), Name) : FString();
			Result += Value.IsEmpty() ? FString() : FString::Printf(TEXT(" %s=%s"), Name, *Value);
		}
		return Result;
	};
	// Obris u Minecraftovim pikselima celije (x, y gore, z), kao u dumpu
	const auto Outline = [World](EBlockType Type, uint16 State)
	{
		const FBox Box = World->GetBlockOutlineBox(Type, State);
		const auto Px = [](double Value) { return FMath::RoundToInt32((Value / VoxelConstants::BlockSize + 0.5) * 160.0) / 10.0; };
		return FString::Printf(TEXT("[%g,%g,%g,%g,%g,%g]"), Px(Box.Min.X), Px(Box.Min.Z), Px(Box.Min.Y), Px(Box.Max.X), Px(Box.Max.Z), Px(Box.Max.Y));
	};
	const auto RotationState = [this](EBlockType Type, int32 Rotation)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		return Def ? Def->SetValue(0, BSP::Rotation, Rotation) : (uint16)0;
	};
	const auto FacingState = [this](EBlockType Type, const FIntVector& Facing)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		return Def ? Def->SetValue(0, BSP::Facing, Facing) : (uint16)0;
	};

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

	// 1. Svaki znak ima model za svako stanje; po deset vrsta drva od svake od cetiri klase
	{
		int32 Counts[4] = { 0, 0, 0, 0 };
		TArray<FString> Broken;
		for (const TPair<EBlockType, FBlockDefinition>& BlockEntry : Registry->GetBlocks().GetAll())
		{
			const FBlockDefinition& Def = BlockEntry.Value;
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
			Standing.Add(Outline(EBlockType::OakSign, RotationState(EBlockType::OakSign, Rotation)));
		}
		const FString Wall = Outline(EBlockType::OakWallSign, FacingState(EBlockType::OakWallSign, FIntVector(0, -1, 0)));
		const FString Ceiling0 = Outline(EBlockType::OakHangingSign, RotationState(EBlockType::OakHangingSign, 0));
		const FString Ceiling2 = Outline(EBlockType::OakHangingSign, RotationState(EBlockType::OakHangingSign, 2));
		const FString Ceiling4 = Outline(EBlockType::OakHangingSign, RotationState(EBlockType::OakHangingSign, 4));
		const FString WallHanging = Outline(EBlockType::OakWallHangingSign, FacingState(EBlockType::OakWallHangingSign, FIntVector(-1, 0, 0)));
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
		const auto Bounds = [Def](int32 Rotation)
		{
			const int32 Model = Def ? Def->GetStateModel(Def->SetValue(0, BSP::Rotation, Rotation)) : INDEX_NONE;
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

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1), Down(0, 0, -1), East(1, 0, 0);
	TArray<FIntVector> Built;
	const auto Solid = [World, &Built](const FIntVector& Pos, EBlockType Type = EBlockType::Stone)
	{
		World->PlaceBlockAt(Pos, Type);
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
			World->PlaceItemAt(Pos, EItemType::OakSign, Up, Case.Look);
			Got.Add(Describe(Pos));
			bAll &= World->GetBlockTypeAt(Pos) == EBlockType::OakSign && Describe(Pos) == FString(TEXT("OakSign rotation=")) + Case.Expected;
			World->DestroyBlockAt(Pos, false);
		}
		Check(bAll, FString::Printf(TEXT("stojeci znak po pogledu jug, istok, zapad, jugoistok, sjever: %s (rotation 8, 4, 12, 6, 0)"), *FString::Join(Got, TEXT("; "))));
	}

	// 5. Zidni znak: klik na bocnu stranicu daje zidni znak koji gleda od bloka; drzi se cvrste tvari
	//    (isSolid) - stojeceg znaka da, ljestava ne, iako ljestve imaju koliziju
	{
		const FIntVector Wall = Base + FIntVector(0, 4, 1);
		Solid(Wall);
		const FIntVector Pos = Wall + East;
		World->PlaceItemAt(Pos, EItemType::OakSign, East, FVector(-0.95, 0.1, -0.2));
		const FString Placed = Describe(Pos);
		World->DestroyBlockAt(Pos, false);

		const FIntVector SignBase = Base + FIntVector(4, 4, 1);
		Solid(SignBase + Down);
		World->PlaceItemAt(SignBase, EItemType::OakSign, Up, FVector(0.0, 0.95, -0.3));
		const bool bOnSign = World->CanBlockSurvive(EBlockType::OakWallSign, FacingState(EBlockType::OakWallSign, FIntVector(1, 0, 0)), SignBase + East);
		const FIntVector LadderPos = Base + FIntVector(8, 4, 1);
		Solid(LadderPos + FIntVector(-1, 0, 0));
		World->PlaceBlockAt(LadderPos, EBlockType::Ladder, FacingState(EBlockType::Ladder, FIntVector(1, 0, 0)));
		Built.AddUnique(LadderPos);
		const bool bOnLadder = World->CanBlockSurvive(EBlockType::OakWallSign, FacingState(EBlockType::OakWallSign, FIntVector(1, 0, 0)), LadderPos + East);
		World->DestroyBlockAt(SignBase, false);
		Check(Placed == TEXT("OakWallSign facing=east") && bOnSign && !bOnLadder,
			FString::Printf(TEXT("zidni znak: klik na istocnu stranicu -> %s (OakWallSign facing=east); na stojecem znaku %s (da), na ljestvama %s (ne)"),
				*Placed, bOnSign ? TEXT("da") : TEXT("ne"), bOnLadder ? TEXT("da") : TEXT("ne")));
	}

	// 6. Bez oslonca: stojeci znak otpada kad nestane bloka ispod i ispusti znak; zidni isto
	{
		const FIntVector Pos = Base + FIntVector(0, 8, 1);
		Solid(Pos + Down);
		World->PlaceItemAt(Pos, EItemType::SpruceSign, Up, FVector(0.0, 0.95, -0.3));
		const bool bPlaced = World->GetBlockTypeAt(Pos) == EBlockType::SpruceSign;
		const FIntVector WallPos = Pos + Down + East;
		World->PlaceItemAt(WallPos, EItemType::SpruceSign, East, FVector(-0.95, 0.1, -0.2));
		const bool bWallPlaced = World->GetBlockTypeAt(WallPos) == EBlockType::SpruceWallSign;
		World->DestroyBlockAt(Pos + Down, false);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(bPlaced && bWallPlaced && World->GetBlockTypeAt(Pos) == EBlockType::Air && World->GetBlockTypeAt(WallPos) == EBlockType::Air
			&& Drops.FindRef(EItemType::SpruceSign) == 2 && Drops.Num() == 1,
			FString::Printf(TEXT("bez oslonca: stojeci i zidni smrekov znak %s, ispalo SpruceSign %d (2)"),
				World->GetBlockTypeAt(Pos) == EBlockType::Air && World->GetBlockTypeAt(WallPos) == EBlockType::Air ? TEXT("otpali") : TEXT("OSTALI"),
				Drops.FindRef(EItemType::SpruceSign)));
	}

	// 7. Stropni viseci znak (CeilingHangingSignBlock.getStateForPlacement): pod punom donjom stranicom
	//    ravan i okrenut prema igracu (4 smjera), pod sredinom (ograda) ili uz Shift na V-lancima u 16 smjerova
	{
		const FVector LookSouthEast(0.67, 0.67, 0.3);
		const auto Hang = [&](const FIntVector& Pos, EBlockType Above, bool bShift)
		{
			Solid(Pos + Up, Above);
			World->PlaceItemAt(Pos, EItemType::OakHangingSign, Down, LookSouthEast, nullptr, bShift);
			const FString Result = Describe(Pos);
			World->DestroyBlockAt(Pos, false);
			return Result;
		};
		const FString UnderStone = Hang(Base + FIntVector(0, 12, -2), EBlockType::Stone, false);
		const FString UnderFence = Hang(Base + FIntVector(2, 12, -2), EBlockType::OakFence, false);
		const FString WithShift = Hang(Base + FIntVector(4, 12, -2), EBlockType::Stone, true);
		const FIntVector Air = Base + FIntVector(6, 12, -2);
		World->PlaceItemAt(Air, EItemType::OakHangingSign, Down, LookSouthEast);
		const bool bNoAir = World->GetBlockTypeAt(Air) == EBlockType::Air;
		Check(UnderStone == TEXT("OakHangingSign rotation=8 attached=false") && UnderFence == TEXT("OakHangingSign rotation=6 attached=true")
			&& WithShift == TEXT("OakHangingSign rotation=6 attached=true") && bNoAir,
			FString::Printf(TEXT("stropni viseci, pogled jugoistok: pod kamenom %s (rotation=8 attached=false), pod ogradom %s, uz Shift %s (rotation=6 attached=true); bez stropa %s"),
				*UnderStone, *UnderFence, *WithShift, bNoAir ? TEXT("nista") : *Describe(Air)));
	}

	// 8. Viseci znak ispod viseceg: ravan ako je gornji na osi pogleda, inace na V-lancima; otpada bez stropa
	{
		const FIntVector Top = Base + FIntVector(0, 16, -2);
		Solid(Top + Up);
		World->PlaceItemAt(Top, EItemType::OakHangingSign, Down, FVector(0.0, 0.95, 0.3));
		const FString Upper = Describe(Top);
		World->PlaceItemAt(Top + Down, EItemType::OakHangingSign, Down, FVector(0.1, 0.95, 0.3));
		const FString SameAxis = Describe(Top + Down);
		World->DestroyBlockAt(Top + Down, false);
		World->PlaceItemAt(Top + Down, EItemType::OakHangingSign, Down, FVector(0.95, 0.1, 0.3));
		const FString Across = Describe(Top + Down);
		World->DestroyBlockAt(Top + Up, false);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(Upper == TEXT("OakHangingSign rotation=8 attached=false") && SameAxis == TEXT("OakHangingSign rotation=8 attached=false")
			&& Across == TEXT("OakHangingSign rotation=4 attached=true") && World->GetBlockTypeAt(Top) == EBlockType::Air
			&& World->GetBlockTypeAt(Top + Down) == EBlockType::Air && Drops.FindRef(EItemType::OakHangingSign) == 2,
			FString::Printf(TEXT("ispod viseceg: gornji %s, donji po istoj osi %s (ravan), poprijeko %s (rotation=4 attached=true); bez stropa otpala oba, ispalo %d (2)"),
				*Upper, *SameAxis, *Across, Drops.FindRef(EItemType::OakHangingSign)));
	}

	// 9. Zidni viseci znak: klik na bocnu stranicu, greda uz kliknuti blok (canPlace); ne otpada kad
	//    oslonca nestane (WallHangingSignBlock nema canSurvive); greda ima koliziju
	{
		const FIntVector Wall = Base + FIntVector(0, 20, 1);
		Solid(Wall);
		const FIntVector Pos = Wall + East;
		World->PlaceItemAt(Pos, EItemType::OakHangingSign, East, FVector(-0.9, -0.2, -0.3));
		const FString Placed = Describe(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::OakWallHangingSign);
		const uint16 State = World->GetBlockStateAt(Pos);
		const bool bBeam = Def && Def->StateCollision.IsValidIndex(State) && Def->StateCollision[State].Num() == 1
			&& FMath::IsNearlyEqual((float)Def->StateCollision[State][0].Min.Z, 0.375f, 0.001f);
		const FIntVector Lone = Base + FIntVector(4, 20, 1);
		World->PlaceItemAt(Lone, EItemType::OakHangingSign, East, FVector(-0.9, -0.2, -0.3));
		const bool bLoneEmpty = World->GetBlockTypeAt(Lone) == EBlockType::Air;
		World->DestroyBlockAt(Wall, false);
		const bool bStays = World->GetBlockTypeAt(Pos) == EBlockType::OakWallHangingSign;
		World->DestroyBlockAt(Pos, true);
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
		World->DestroyBlockAt(Pos, false);
	}
	NewDrops();

	Finish();
	return 1.0f;
}

#endif
