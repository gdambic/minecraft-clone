// voxel.coppershapetest: bakreni oblici (Docs/PLAN_AllBlocks.md, korak 9, dio 9b) - podaci, recepti, vrata, bakrena
// skrinja, stanje lanca, fenjera i resetke i bakrena baklja ([COPPERSHAPE] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "DoorBlock.h"
#include "TorchBlock.h"
#include "CraftingRecipeRegistry.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelWorld.h"
#include "BlockParticleComponent.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FCopperShapeTest : public FVoxelTest
{
public:
	FCopperShapeTest() : FVoxelTest(TEXT("[COPPERSHAPE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FCopperShapeTest> GCopperShapeTestCommand(
	TEXT("voxel.coppershapetest"),
	TEXT("Provjeri dio 9b: bakrena vrata, poklopce, resetke, lance, fenjere, skrinje i baklju."));

float FCopperShapeTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Name = [BlockEnum](EBlockType Type) { return BlockEnum->GetNameStringByValue((int64)Type); };
	const auto Def = [this](EBlockType Type) { return Registry->GetBlockDefinition(Type); };
	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Prop)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return D ? D->GetValueName(World->GetBlockStateAt(Pos), Prop) : FString(TEXT("-"));
	};

	// 1. Podaci: sest oblika u cetiri stupnja i s voskom (48 blokova) s ponasanjem osnovnog bloka, lanci oksidacije,
	//    baklja sa svjetlom 14 i zelenim plamenom, bakreni grumen, zvuk skrinje po stupnju
	{
		TArray<FString> Wrong;
		struct FShape { const TCHAR* Family; EBlockBehavior Behavior; };
		static const FShape Shapes[] = {
			{ TEXT("CopperDoor"), EBlockBehavior::Door }, { TEXT("CopperTrapdoor"), EBlockBehavior::Trapdoor },
			{ TEXT("CopperBars"), EBlockBehavior::Pane }, { TEXT("CopperChain"), EBlockBehavior::Pillar },
			{ TEXT("CopperLantern"), EBlockBehavior::Lantern }, { TEXT("CopperChest"), EBlockBehavior::Chest } };
		static const TCHAR* Stages[] = { TEXT(""), TEXT("Exposed"), TEXT("Weathered"), TEXT("Oxidized") };
		int32 Count = 0;
		for (const FShape& Shape : Shapes)
		{
			EBlockType Previous = EBlockType::Air;
			for (int32 Age = 0; Age < 4; Age++)
			{
				const FString Base = FString(Stages[Age]) + Shape.Family;
				const int64 Value = BlockEnum->GetValueByNameString(Base);
				const int64 WaxedValue = BlockEnum->GetValueByNameString(TEXT("Waxed") + Base);
				const FBlockDefinition* Block = Value != INDEX_NONE ? Def((EBlockType)Value) : nullptr;
				const FBlockDefinition* Waxed = WaxedValue != INDEX_NONE ? Def((EBlockType)WaxedValue) : nullptr;
				if (!Block || !Waxed)
				{
					Wrong.Add(Base + TEXT(" ne postoji"));
					continue;
				}
				Count += 2;
				if (Block->Behavior != Shape.Behavior || Waxed->Behavior != Shape.Behavior || Block->WeatheringAge != Age
					|| Block->WeatheringPrevious != Previous || Block->WaxedBlock != Waxed->BlockType || Waxed->UnwaxedBlock != Block->BlockType)
				{
					Wrong.Add(Base);
				}
				Previous = Block->BlockType;
			}
		}
		const FBlockDefinition* Torch = Def(EBlockType::CopperTorch);
		const FBlockDefinition* WallTorch = Def(EBlockType::CopperWallTorch);
		if (!Torch || !WallTorch || Torch->Behavior != EBlockBehavior::Torch || WallTorch->Behavior != EBlockBehavior::WallTorch
			|| Torch->GetStateLightLevel(0) != 14 || static_cast<const FTorchBlock&>(Torch->GetBehavior()).GetFlameParticle() != TEXT("copper_fire_flame")
			|| static_cast<const FTorchBlock&>(WallTorch->GetBehavior()).GetFlameParticle() != TEXT("copper_fire_flame"))
		{
			Wrong.Add(TEXT("CopperTorch"));
		}
		const FItemDefinition* TorchItem = Registry->GetItemDefinition(EItemType::CopperTorch);
		if (!TorchItem || TorchItem->WallBlock != EBlockType::CopperWallTorch || !Registry->GetItemDefinition(EItemType::CopperNugget))
		{
			Wrong.Add(TEXT("predmeti CopperTorch, CopperNugget"));
		}
		if (!static_cast<const FDoorBlock&>(Def(EBlockType::CopperDoor)->GetBehavior()).CanOpenByHand()
			|| !static_cast<const FTrapDoorBlock&>(Def(EBlockType::WaxedOxidizedCopperTrapdoor)->GetBehavior()).CanOpenByHand())
		{
			Wrong.Add(TEXT("bakrena vrata se otvaraju rukom"));
		}
		float Volume = 1.f, Pitch = 1.f;
		const bool bChestSounds = Registry->GetUseSound(EBlockType::OxidizedCopperChest, true, Volume, Pitch) != nullptr
			&& Registry->GetUseSound(EBlockType::WaxedCopperChest, false, Volume, Pitch) != nullptr;
		if (!bChestSounds)
		{
			Wrong.Add(TEXT("zvuk bakrene skrinje"));
		}
		Check(Wrong.Num() == 0 && Count == 48, FString::Printf(TEXT("podaci: blokova %d (48) uz baklju, krivih %d%s%s"),
			Count, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti iz jara
	{
		const EItemType N = EItemType::None, I = EItemType::CopperIngot, G = EItemType::CopperNugget;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Door = Made({ I, I, N, I, I, N, I, I, N }, 3);
		const FString Trapdoor = Made({ I, I, I, I }, 2);
		const FString Bars = Made({ I, I, I, I, I, I, N, N, N }, 3);
		const FString Chain = Made({ N, G, N, N, I, N, N, G, N }, 3);
		const FString Torch = Made({ G, N, N, EItemType::Charcoal, N, N, EItemType::Stick, N, N }, 3);
		const FString Lantern = Made({ G, G, G, G, EItemType::CopperTorch, G, G, G, G }, 3);
		const FString Chest = Made({ I, I, I, I, EItemType::Chest, I, I, I, I }, 3);
		const FString Nugget = Made({ I, N, N, N }, 2);
		Check(Door == TEXT("CopperDoor x3") && Trapdoor == TEXT("CopperTrapdoor x1") && Bars == TEXT("CopperBars x16") && Chain == TEXT("CopperChain x1")
			&& Torch == TEXT("CopperTorch x4") && Lantern == TEXT("CopperLantern x1") && Chest == TEXT("CopperChest x1") && Nugget == TEXT("CopperNugget x9"),
			FString::Printf(TEXT("recepti: vrata %s, poklopac %s, resetke %s, lanac %s, baklja %s, fenjer %s, skrinja %s, grumen %s"),
				*Door, *Trapdoor, *Bars, *Chain, *Torch, *Lantern, *Chest, *Nugget));
	}

	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 40, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1);
	TArray<FIntVector> Built;
	const auto Set = [World, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [World, &Built]()
	{
		Built.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Built)
		{
			World->RemoveBlockEntityAt(Pos, /*bDropContents=*/false);
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};
	// Nasumicni tickovi dok se blok ne promijeni (najvise Trials)
	const auto TickUntilChanged = [World](const FIntVector& Pos, int32 Trials)
	{
		const EBlockType Start = World->GetBlockTypeAt(Pos);
		for (int32 Trial = 0; Trial < Trials && World->GetBlockTypeAt(Pos) == Start; Trial++)
		{
			World->RunRandomBlockTick(Pos, Start, World->GetBlockStateAt(Pos));
		}
		return World->GetBlockTypeAt(Pos) != Start;
	};
	const auto DoorText = [&](const FIntVector& Lower)
	{
		return Name(World->GetBlockTypeAt(Lower)) + TEXT("/") + Name(World->GetBlockTypeAt(Lower + Up)) + TEXT(" ") + Property(Lower, TEXT("facing")) + TEXT(",")
			+ Property(Lower + Up, TEXT("facing")) + TEXT(" ") + Property(Lower, TEXT("hinge")) + TEXT(",") + Property(Lower + Up, TEXT("hinge"))
			+ TEXT(" ") + Property(Lower, TEXT("open")) + TEXT(",") + Property(Lower + Up, TEXT("open"));
	};

	// 3. Vrata: oksidira samo donja polovica, gornja je slijedi (DoorBlock.updateShape); sjekira i sace na bilo kojoj
	//    polovici mijenjaju obje; otvaraju se rukom i s voskom
	{
		const FIntVector Floor = Base;
		const FIntVector Lower = Floor + Up;
		Set(Floor, EBlockType::Stone);
		const FBlockDefinition* Door = Def(EBlockType::CopperDoor);
		uint16 State = Door->SetValue(0, BSP::Facing, FIntVector(1, 0, 0));
		State = Door->SetValue(State, BSP::DoorHinge, EDoorHingeSide::Right);
		State = Door->SetValue(State, BSP::Open, true);
		Set(Lower, EBlockType::CopperDoor, Door->SetValue(State, BSP::DoubleBlockHalf, EDoubleBlockHalf::Lower));
		Set(Lower + Up, EBlockType::CopperDoor, Door->SetValue(State, BSP::DoubleBlockHalf, EDoubleBlockHalf::Upper));
		const bool bUpperTicks = TickUntilChanged(Lower + Up, 4000);
		const bool bLowerTicks = TickUntilChanged(Lower, 20000);
		const FString Weathered = DoorText(Lower);
		ItemUseOn(Lower + Up, EItemType::IronAxe);
		const FString Scraped = DoorText(Lower);
		ItemUseOn(Lower, EItemType::Honeycomb);
		const FString Waxed = DoorText(Lower);
		const bool bOpens = World->UseBlockAt(Lower) && Property(Lower, TEXT("open")) == TEXT("false") && Property(Lower + Up, TEXT("open")) == TEXT("false");
		ClearAll();
		Check(!bUpperTicks && bLowerTicks && Weathered == TEXT("ExposedCopperDoor/ExposedCopperDoor east,east right,right true,true")
			&& Scraped == TEXT("CopperDoor/CopperDoor east,east right,right true,true")
			&& Waxed == TEXT("WaxedCopperDoor/WaxedCopperDoor east,east right,right true,true") && bOpens,
			FString::Printf(TEXT("vrata: gornja sama %s, donja %s -> %s; sjekira na gornjoj -> %s; sace na donjoj -> %s; otvaranje rukom %s"),
				bUpperTicks ? TEXT("PROMIJENJENA") : TEXT("ista"), bLowerTicks ? TEXT("oksidira") : TEXT("NE"), *Weathered, *Scraped, *Waxed,
				bOpens ? TEXT("da") : TEXT("NE")));
	}

	// 4. Skrinje: bakrena se spaja sa svakom bakrenom; nova polovica postane manje oksidirana (bez voska ako ga ima samo
	//    jedna), a druga polovica isti blok sa sadrzajem; oksidira samo lijeva ili jednostruka polovica i samo zatvorena
	{
		const FIntVector A = Base;
		const FIntVector B = Base + FIntVector(1, 0, 0);
		const FVector Look(0.f, 1.f, -0.3f);
		Set(A + FIntVector(0, 0, -1), EBlockType::Stone);
		Set(B + FIntVector(0, 0, -1), EBlockType::Stone);
		const bool bFirst = World->PlaceItemAt(A, EItemType::OxidizedCopperChest, Up, Look);
		Built.Add(A);
		if (FContainerBlockEntity* Entity = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(A)))
		{
			Entity->Slots[5].ItemType = EItemType::Diamond;
			Entity->Slots[5].Quantity = 7;
		}
		const bool bSecond = World->PlaceItemAt(B, EItemType::WaxedCopperChest, Up, Look);
		Built.Add(B);
		const FString Placed = Name(World->GetBlockTypeAt(A)) + TEXT(" ") + Property(A, TEXT("type")) + TEXT(" + ") + Name(World->GetBlockTypeAt(B)) + TEXT(" ") + Property(B, TEXT("type"));
		const FContainerBlockEntity* Kept = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(A, /*bCreate=*/false));
		const bool bContents = Kept && Kept->Slots.IsValidIndex(5) && Kept->Slots[5].ItemType == EItemType::Diamond && Kept->Slots[5].Quantity == 7;
		TArray<FIntVector> Positions;
		const bool bDouble = World->GetContainerPositions(A, Positions) && Positions.Num() == 2;

		const FIntVector Right = Property(A, TEXT("type")) == TEXT("right") ? A : B;
		const FIntVector Left = Right == A ? B : A;
		const bool bRightTicks = TickUntilChanged(Right, 4000);
		World->StartOpenContainer(Positions);
		const bool bOpenTicks = TickUntilChanged(Left, 4000);
		World->StopOpenContainer(Positions);
		const bool bLeftTicks = TickUntilChanged(Left, 20000);
		const FString Weathered = Name(World->GetBlockTypeAt(Left)) + TEXT(" + ") + Name(World->GetBlockTypeAt(Right));
		const FContainerBlockEntity* After = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(A, /*bCreate=*/false));
		const bool bContentsAfter = After && After->Slots[5].ItemType == EItemType::Diamond && After->Slots[5].Quantity == 7;
		ItemUseOn(Right, EItemType::Honeycomb);
		const FString Waxed = Name(World->GetBlockTypeAt(Left)) + TEXT(" + ") + Name(World->GetBlockTypeAt(Right));
		ItemUseOn(Left, EItemType::StoneAxe);
		const FString Unwaxed = Name(World->GetBlockTypeAt(Left)) + TEXT(" + ") + Name(World->GetBlockTypeAt(Right)) + TEXT(" ") + Property(Left, TEXT("type"));
		ClearAll();
		Check(bFirst && bSecond && Placed.StartsWith(TEXT("CopperChest")) && Placed.Contains(TEXT("+ CopperChest")) && bDouble && bContents
			&& !bRightTicks && !bOpenTicks && bLeftTicks && Weathered == TEXT("ExposedCopperChest + ExposedCopperChest") && bContentsAfter
			&& Waxed == TEXT("WaxedExposedCopperChest + WaxedExposedCopperChest") && Unwaxed == TEXT("ExposedCopperChest + ExposedCopperChest left"),
			FString::Printf(TEXT("skrinje: oksidirana pa s voskom -> %s, dvostruka %s, sadrzaj %s; desna sama %s, otvorena %s, lijeva -> %s, sadrzaj %s; sace -> %s; sjekira -> %s"),
				*Placed, bDouble ? TEXT("da") : TEXT("NE"), bContents ? TEXT("ostao") : TEXT("NESTAO"), bRightTicks ? TEXT("OKSIDIRA") : TEXT("ne"),
				bOpenTicks ? TEXT("OKSIDIRA") : TEXT("ne"), *Weathered, bContentsAfter ? TEXT("ostao") : TEXT("NESTAO"), *Waxed, *Unwaxed));
	}

	// 5. Lanac, fenjer i resetka zadrze stanje pri oksidaciji (os, viseci, spoj)
	{
		// Dalje od 4 jedan od drugoga, da manje oksidiran susjed ne zaustavi promjenu
		const FIntVector P1 = Base, P2 = Base + FIntVector(6, 0, 0), P3 = Base + FIntVector(12, 0, 0);
		Set(P1, EBlockType::CopperChain, Def(EBlockType::CopperChain)->SetValue(0, BSP::Axis, EBlockAxis::X));
		Set(P2, EBlockType::WeatheredCopperLantern, Def(EBlockType::WeatheredCopperLantern)->SetValue(0, BSP::Hanging, true));
		Set(P3, EBlockType::ExposedCopperBars, Def(EBlockType::ExposedCopperBars)->SetValue(0, BSP::East, true));
		const bool bChain = TickUntilChanged(P1, 20000);
		const bool bLantern = TickUntilChanged(P2, 20000);
		const bool bBars = TickUntilChanged(P3, 20000);
		const FString Text = Name(World->GetBlockTypeAt(P1)) + TEXT(" ") + Property(P1, TEXT("axis")) + TEXT(", ") + Name(World->GetBlockTypeAt(P2)) + TEXT(" ")
			+ Property(P2, TEXT("hanging")) + TEXT(", ") + Name(World->GetBlockTypeAt(P3)) + TEXT(" ") + Property(P3, TEXT("east"));
		ClearAll();
		Check(bChain && bLantern && bBars && Text == TEXT("ExposedCopperChain x, OxidizedCopperLantern true, WeatheredCopperBars true"),
			FString::Printf(TEXT("oksidacija oblika: %s (ExposedCopperChain x, OxidizedCopperLantern true, WeatheredCopperBars true)"), *Text));
	}

	// 6. Bakrena baklja: na pod i na zid, svjetlo 14, dim i zeleni plamen (TorchBlock.animateTick s flameParticle)
	{
		const FIntVector Floor = Base;
		const FIntVector Wall = Base + FIntVector(3, 0, 0);
		Set(Floor, EBlockType::Stone);
		Set(Wall, EBlockType::Stone);
		const bool bFloor = World->PlaceItemAt(Floor + Up, EItemType::CopperTorch, Up, FVector(0.f, 1.f, -0.9f));
		Built.Add(Floor + Up);
		const bool bWall = World->PlaceItemAt(Wall + FIntVector(-1, 0, 0), EItemType::CopperTorch, FIntVector(-1, 0, 0), FVector(1.f, 0.f, -0.1f));
		Built.Add(Wall + FIntVector(-1, 0, 0));
		const FString Placed = Name(World->GetBlockTypeAt(Floor + Up)) + TEXT(", ") + Name(World->GetBlockTypeAt(Wall + FIntVector(-1, 0, 0))) + TEXT(" ")
			+ Property(Wall + FIntVector(-1, 0, 0), TEXT("facing"));
		const int32 Light = World->GetBlockLightAt(Floor + Up);
		const int32 FlameBefore = World->Particles->GetParticles(0).Num();
		const int32 CopperBefore = World->Particles->GetParticles(CopperFlameParticleKind).Num();
		const int32 SmokeBefore = World->Particles->GetParticles(SmokeParticleKind).Num();
		World->AnimateBlock(Floor + Up);
		World->AnimateBlock(Wall + FIntVector(-1, 0, 0));
		const int32 Flames = World->Particles->GetParticles(0).Num() - FlameBefore;
		const int32 CopperFlames = World->Particles->GetParticles(CopperFlameParticleKind).Num() - CopperBefore;
		const int32 Smoke = World->Particles->GetParticles(SmokeParticleKind).Num() - SmokeBefore;
		ClearAll();
		Check(bFloor && bWall && Placed == TEXT("CopperTorch, CopperWallTorch west") && Light == 14 && Flames == 0 && CopperFlames == 2 && Smoke == 2,
			FString::Printf(TEXT("baklja: %s (CopperTorch, CopperWallTorch west), svjetlo %d (14), zeleni plamen %d (2), obicni %d (0), dim %d (2)"),
				*Placed, Light, CopperFlames, Flames, Smoke));
	}

	Finish();
	return 0.5f;
}

#endif
