// voxel.flatplanttest: plosnate i visece biljke (Docs/PLAN_AllBlocks.md, korak 6, dio 6e) - latice i lisce na tlu,
// svjetlucavi lisaj, povijusa, blijedi mahovinasti tepih, viseci korijen, viseca mahovina i spore cvijeta spora
// ([FLATPLANT] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "MultifaceBlock.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "Sound/SoundBase.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FFlatPlantTest : public FVoxelTest
{
public:
	FFlatPlantTest() : FVoxelTest(TEXT("[FLATPLANT]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FFlatPlantTest> GFlatPlantTestCommand(
	TEXT("voxel.flatplanttest"),
	TEXT("Provjeri dio 6e: latice, lisce na tlu, blijedi tepih, lisaj, povijusu, viseci korijen, viseci mahovinu i cvijet spora."));

float FFlatPlantTest::Run(const TArray<FString>& Args)
{
	/** Direction.values() redom: down, up, north, south, west, east (Minecraftov sjever je nas -Y) */
	struct FTestFace
	{
		FIntVector Direction;
		const FBooleanProperty* Side;
	};
	static const FTestFace FaceTable[6] = {
		{ FIntVector(0, 0, -1), &BSP::Down },
		{ FIntVector(0, 0, 1), &BSP::Up },
		{ FIntVector(0, -1, 0), &BSP::North },
		{ FIntVector(0, 1, 0), &BSP::South },
		{ FIntVector(-1, 0, 0), &BSP::West },
		{ FIntVector(1, 0, 0), &BSP::East },
	};
	/** ParticleLimit.SPORE_BLOSSOM: najvise toliko cestica spora u zraku */
	static constexpr int32 SporeAirLimit = 1000;

	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	const UBlockMiningComponent* Mining = Player.IsValid() ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Mining)
	{
		Warn(TEXT("test: nema igraca, registryja, recepata ili kopanja"));
		return 0.f;
	}

	const auto Def = [this](EBlockType Type) { return Registry->GetBlockDefinition(Type); };
	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return D ? D->GetValueName(World->GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	// Ima li blok u Pos stranicu Face (blok bez tog svojstva je nema)
	const auto HasFace = [World, this](const FIntVector& Pos, const FTestFace& Face)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return D && D->GetOptionalValue(World->GetBlockStateAt(Pos), *Face.Side).Get(false);
	};
	// Stranice redom down, up, north, south, west, east kao "1" i "0" (Direction.values())
	const auto Faces = [&HasFace](const FIntVector& Pos)
	{
		FString Out;
		for (const FTestFace& Face : FaceTable)
		{
			Out += HasFace(Pos, Face) ? TEXT("1") : TEXT("0");
		}
		return Out;
	};
	const auto StateOf = [this](EBlockType Type, const TArray<TPair<FString, FString>>& Values)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(Type);
		uint16 State = 0;
		for (const TPair<FString, FString>& Value : Values)
		{
			State = D ? D->SetValueByName(State, Value.Key, Value.Value) : 0;
		}
		return State;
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
	const FVector LookDown(0.2f, 0.3f, -0.93f);
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0), South(0, 1, 0), West(-1, 0, 0);

	// 1. Podaci: devet blokova, ponasanje po klasi, broj stanja (bez waterlogged), svjetlo lisaja, boje, brasno,
	//    nasumicni tick povijuse, penjalica, obris po stanju i boja suhog lisca bioma
	{
		TArray<FString> Wrong;
		const auto Expect = [&](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const struct { EBlockType Type; EBlockBehavior Behavior; int32 States; EBoneMealType BoneMeal; } Expected[] = {
			{ EBlockType::PinkPetals, EBlockBehavior::FlowerBed, 16, EBoneMealType::Segment },
			{ EBlockType::Wildflowers, EBlockBehavior::FlowerBed, 16, EBoneMealType::Segment },
			{ EBlockType::LeafLitter, EBlockBehavior::LeafLitter, 16, EBoneMealType::None },
			{ EBlockType::PaleMossCarpet, EBlockBehavior::MossyCarpet, 162, EBoneMealType::MossyCarpet },
			{ EBlockType::GlowLichen, EBlockBehavior::Multiface, 64, EBoneMealType::Multiface },
			{ EBlockType::Vine, EBlockBehavior::Vine, 32, EBoneMealType::None },
			{ EBlockType::HangingRoots, EBlockBehavior::HangingRoots, 1, EBoneMealType::None },
			{ EBlockType::PaleHangingMoss, EBlockBehavior::HangingMoss, 2, EBoneMealType::HangingMoss },
			{ EBlockType::SporeBlossom, EBlockBehavior::SporeBlossom, 1, EBoneMealType::None },
		};
		for (const auto& E : Expected)
		{
			const FBlockDefinition* D = Def(E.Type);
			Expect(D && D->Behavior == E.Behavior && D->GetNumStates() == E.States && D->BoneMeal.Type == E.BoneMeal && D->Models.Num() > 0
				&& Registry->GetItemDefinition(Registry->GetItemTypeForBlock(E.Type)) != nullptr, *StaticEnum<EBlockType>()->GetNameStringByValue((int64)E.Type));
		}
		const FBlockDefinition* Lichen = Def(EBlockType::GlowLichen);
		const FBlockDefinition* Vine = Def(EBlockType::Vine);
		const FBlockDefinition* Petals = Def(EBlockType::PinkPetals);
		Expect(Lichen && Lichen->LightLevel == 7 && !Lichen->bHasCollision && !Lichen->bBlocksLight, TEXT("lisaj svjetlo 7"));
		Expect(Petals && Petals->BiomeTint == EBiomeTintType::Grass && Def(EBlockType::LeafLitter)->BiomeTint == EBiomeTintType::DryFoliage
			&& Vine && Vine->BiomeTint == EBiomeTintType::Foliage, TEXT("boje"));
		Expect(Vine && Vine->bRandomTicks && Registry->HasBlockTag(EBlockType::Vine, TEXT("climbable")), TEXT("povijusa tick i penjalica"));
		Expect(Def(EBlockType::PaleMossCarpet)->bHasCollision && Def(EBlockType::PaleMossBlock)->BoneMeal.Feature.Vegetation[0].Block == EBlockType::PaleMossCarpet,
			TEXT("blijedi tepih kolizija i brasno blijede mahovine"));
		// Obris jednog komada latica gledanih na sjever: Minecraftov kvadrant [0, 0, 0, 8, 3, 8] (sjeverozapad)
		const FBox One = World->GetBlockOutlineBox(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("facing"), TEXT("north") }, { TEXT("flower_amount"), TEXT("1") } }));
		const FBox Four = World->GetBlockOutlineBox(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("facing"), TEXT("north") }, { TEXT("flower_amount"), TEXT("4") } }));
		Expect(One.Min.Equals(FVector(-50.f, -50.f, -50.f), 0.1f) && One.Max.Equals(FVector(0.f, 0.f, -50.f + 300.f / 16.f), 0.1f)
			&& Four.Min.Equals(FVector(-50.f, -50.f, -50.f), 0.1f) && Four.Max.Equals(FVector(50.f, 50.f, -50.f + 300.f / 16.f), 0.1f), TEXT("obris latica"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.pale_hanging_moss.idle"), Volume, Pitch) != nullptr, TEXT("zvuk block.pale_hanging_moss.idle"));
		const FString Dry = World->GetBiomeAt(0, 0).DryFoliageTint.ToFColor(true).ToHex();
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 9 blokova (ponasanje, stanja, brasno, predmet), lisaj svjetlo 7, boje (trava, suho lisce, lisce), povijusa penjalica, obris latica, zvuk mahovine; suho lisce bioma %s; krivih %d%s%s"),
			*Dry, Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti: latice i divlje cvijece u boju, blijedi tepih iz blijede mahovine, mahovinasta kaldrma od povijuse
	{
		const EItemType N = EItemType::None;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Pink = Made({ EItemType::PinkPetals, N, N, N }, 2);
		const FString Yellow = Made({ N, EItemType::Wildflowers, N, N }, 2);
		const FString Carpet = Made({ EItemType::PaleMossBlock, EItemType::PaleMossBlock, N, N }, 2);
		const FString Cobble = Made({ EItemType::Cobblestone, EItemType::Vine, N, N }, 2);
		Check(Pink == TEXT("PinkDye x1") && Yellow == TEXT("YellowDye x1") && Carpet == TEXT("PaleMossCarpet x3") && Cobble == TEXT("MossyCobblestone x1"),
			FString::Printf(TEXT("recepti: latice %s (PinkDye x1), divlje cvijece %s (YellowDye x1), 2 blijede mahovine %s (PaleMossCarpet x3), kaldrma i povijusa %s (MossyCobblestone x1)"),
				*Pink, *Yellow, *Carpet, *Cobble));
	}

	// 3. Plijen po tablicama iz jara: komadi latica i lisca na tlu, tepih samo s dnom, lisaj po stranicama samo
	//    skarama, povijusa, viseci korijen i mahovina samo skarama, cvijet spora sebe
	{
		FRandomStream Random(31);
		const auto Count = [this, World, &Random](EBlockType Type, uint16 State, EItemType Tool)
		{
			TArray<FLootDrop> Out;
			World->GetBlockDrops(Type, State, Tool, Out, &Random);
			int32 Total = 0;
			for (const FLootDrop& Drop : Out)
			{
				Total += Drop.Item == Registry->GetItemTypeForBlock(Type) ? Drop.Count : 100;
			}
			return Total;
		};
		FString Text;
		bool bOk = true;
		for (int32 Amount = 1; Amount <= 4; Amount++)
		{
			const int32 Petals = Count(EBlockType::PinkPetals, StateOf(EBlockType::PinkPetals, { { TEXT("flower_amount"), FString::FromInt(Amount) } }), EItemType::None);
			const int32 Litter = Count(EBlockType::LeafLitter, StateOf(EBlockType::LeafLitter, { { TEXT("segment_amount"), FString::FromInt(Amount) } }), EItemType::None);
			bOk &= Petals == Amount && Litter == Amount;
			Text += FString::Printf(TEXT("%s%d/%d"), Text.IsEmpty() ? TEXT("") : TEXT(" "), Petals, Litter);
		}
		const int32 CarpetBase = Count(EBlockType::PaleMossCarpet, 0, EItemType::None);
		const int32 CarpetTop = Count(EBlockType::PaleMossCarpet, StateOf(EBlockType::PaleMossCarpet, { { TEXT("bottom"), TEXT("false") }, { TEXT("north"), TEXT("low") } }), EItemType::None);
		const uint16 ThreeFaces = StateOf(EBlockType::GlowLichen, { { TEXT("down"), TEXT("true") }, { TEXT("north"), TEXT("true") }, { TEXT("east"), TEXT("true") } });
		const int32 LichenShears = Count(EBlockType::GlowLichen, ThreeFaces, EItemType::Shears);
		const int32 LichenHand = Count(EBlockType::GlowLichen, ThreeFaces, EItemType::None);
		const uint16 NorthVine = StateOf(EBlockType::Vine, { { TEXT("north"), TEXT("true") } });
		const int32 VineShears = Count(EBlockType::Vine, NorthVine, EItemType::Shears);
		const int32 VineHand = Count(EBlockType::Vine, NorthVine, EItemType::None);
		const int32 Roots = Count(EBlockType::HangingRoots, 0, EItemType::Shears) * 10 + Count(EBlockType::HangingRoots, 0, EItemType::None);
		const int32 Moss = Count(EBlockType::PaleHangingMoss, 0, EItemType::Shears) * 10 + Count(EBlockType::PaleHangingMoss, 0, EItemType::None);
		const int32 Spore = Count(EBlockType::SporeBlossom, 0, EItemType::None);
		bOk &= CarpetBase == 1 && CarpetTop == 0 && LichenShears == 3 && LichenHand == 0 && VineShears == 1 && VineHand == 0 && Roots == 10 && Moss == 10 && Spore == 1;
		Check(bOk, FString::Printf(TEXT("plijen: latice/lisce po komadima %s (1/1 2/2 3/3 4/4); tepih s dnom %d (1), bez dna %d (0); lisaj s 3 stranice skarama %d (3), rukom %d (0); povijusa skarama %d (1), rukom %d (0); korijen %d i mahovina %d (10 = samo skarama); cvijet spora %d (1)"),
			*Text, CarpetBase, CarpetTop, LichenShears, LichenHand, VineShears, VineHand, Roots, Moss, Spore));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 16));
	TArray<FIntVector> Built;
	const auto Set = [World, &Built](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
		Built.Add(Pos);
	};
	const auto ClearAll = [World, &Built]()
	{
		TSet<FIntVector> Cells;
		for (const FIntVector& Pos : Built)
		{
			for (int32 DZ = -3; DZ <= 3; DZ++)
			{
				for (int32 DX = -1; DX <= 1; DX++)
				{
					for (int32 DY = -1; DY <= 1; DY++)
					{
						Cells.Add(Pos + FIntVector(DX, DY, DZ));
					}
				}
			}
		}
		TArray<FIntVector> Sorted = Cells.Array();
		Sorted.Sort([](const FIntVector& A, const FIntVector& B) { return A.Z > B.Z; });
		for (const FIntVector& Pos : Sorted)
		{
			if (World->GetBlockTypeAt(Pos) != EBlockType::Air)
			{
				World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		Built.Reset();
	};

	// 4. Latice i lisce na tlu: komad gleda prema igracu, klik istim predmetom doda komad do cetiri (Shift ne),
	//    latice samo na zemlji, lisce na cvrstoj gornjoj stranici, bez oslonca ispadnu svi komadi; brasno na
	//    laticama doda komad, na cetiri ispusti latice
	{
		const FIntVector Grass = Base;
		Set(Grass, EBlockType::Grass);
		const FIntVector Petal = Grass + Up;
		// Igrac gleda na istok: komad gleda na zapad
		const bool bFirst = World->PlaceItemAt(Petal, EItemType::PinkPetals, Up, FVector(0.8f, 0.1f, -0.6f));
		const FString Facing = Property(Petal, TEXT("facing"));
		FString Amounts = Property(Petal, TEXT("flower_amount"));
		for (int32 Click = 0; Click < 4; Click++)
		{
			// Klik na gornju stranicu samih latica: latice se dopune (kliknuti blok je zamjenjiv)
			World->PlaceItemAt(Petal + Up, EItemType::PinkPetals, Up, LookDown);
			Amounts += Property(Petal, TEXT("flower_amount"));
		}
		const bool bAbove = World->GetBlockTypeAt(Petal + Up) == EBlockType::Air;
		Set(Grass + East * 2, EBlockType::Grass);
		World->PlaceItemAt(Grass + East * 2 + Up, EItemType::Wildflowers, Up, LookDown);
		const bool bShift = !World->PlaceItemAt(Grass + East * 2 + Up * 2, EItemType::Wildflowers, Up, LookDown, nullptr, /*bSecondaryUse=*/true)
			&& Property(Grass + East * 2 + Up, TEXT("flower_amount")) == TEXT("1");
		Set(Grass + East * 4, EBlockType::Stone);
		const bool bPetalOnStone = World->PlaceItemAt(Grass + East * 4 + Up, EItemType::PinkPetals, Up, LookDown);
		const bool bLitterOnStone = World->PlaceItemAt(Grass + East * 4 + Up, EItemType::LeafLitter, Up, LookDown);
		Set(Grass + East * 6, EBlockType::OakSlab);
		const bool bLitterOnSlab = World->PlaceItemAt(Grass + East * 6 + Up, EItemType::LeafLitter, Up, LookDown);
		// Brasno: 1 -> 2 -> 3 -> 4, pa latice
		NewDrops();
		FString Meal = Property(Grass + East * 2 + Up, TEXT("flower_amount"));
		for (int32 Use = 0; Use < 4; Use++)
		{
			World->ApplyBoneMeal(Grass + East * 2 + Up);
			Meal += Property(Grass + East * 2 + Up, TEXT("flower_amount"));
		}
		const int32 MealDrops = NewDrops().FindRef(EItemType::Wildflowers);
		// Bez oslonca ispadnu svi komadi
		World->SetBlockType(Grass.X, Grass.Y, Grass.Z, EBlockType::Air);
		const int32 Fallen = NewDrops().FindRef(EItemType::PinkPetals);
		ClearAll();
		Check(bFirst && Facing == TEXT("west") && Amounts == TEXT("12344") && bAbove && bShift && !bPetalOnStone && bLitterOnStone && !bLitterOnSlab
			&& Meal == TEXT("12344") && MealDrops == 1 && Fallen == 4,
			FString::Printf(TEXT("latice: postavljene %s, facing %s (west, prema igracu), komadi %s (12344), peti klik nista iznad %s; Shift ne dopunjava %s; latice na kamenu %s (ne), lisce na kamenu %s (da), na ploci %s (ne); brasno %s (12344), ispustilo %d (1); bez zemlje ispalo %d (4)"),
				bFirst ? TEXT("da") : TEXT("NE"), *Facing, *Amounts, bAbove ? TEXT("da") : TEXT("NE"), bShift ? TEXT("da") : TEXT("NE"),
				bPetalOnStone ? TEXT("DA") : TEXT("ne"), bLitterOnStone ? TEXT("da") : TEXT("NE"), bLitterOnSlab ? TEXT("DA") : TEXT("ne"), *Meal, MealDrops, Fallen));
	}

	// 5. Svjetlucavi lisaj: stranica na kliknutom zidu, isti predmet doda stranicu (pod), drugi predmet ga zamijeni;
	//    svjetlo 7; stranica bez oslonca otpada, bez ijedne stranice lisaj nestaje (rukom bez plijena); brasno doda
	//    tocno jednu stranicu s osloncem
	{
		const FIntVector Pos = Base + Up * 2;
		Set(Pos + North, EBlockType::Stone);
		Set(Pos - Up, EBlockType::Stone);
		// Klik na juznu stranicu kamena sjeverno od Pos, pogled na sjever
		const bool bWall = World->PlaceItemAt(Pos, EItemType::GlowLichen, South, FVector(0.f, -1.f, -0.1f));
		const FString First = Faces(Pos);
		// Klik na sam lisaj (istim predmetom): pogled dolje, stranica na pod
		const bool bFloor = World->PlaceItemAt(Pos + South, EItemType::GlowLichen, South, FVector(0.f, -0.3f, -0.95f));
		const FString Second = Faces(Pos);
		const int32 Light = World->GetBlockLightAt(Pos);
		const bool bValid = World->IsValidBoneMealTarget(Pos, EBlockType::GlowLichen, World->GetBlockStateAt(Pos));
		// Kamen ispod nestane: podna stranica otpada, lisaj ostaje na zidu
		NewDrops();
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z - 1, EBlockType::Air);
		const FString AfterFloor = Faces(Pos);
		World->SetBlockType(Pos.X, Pos.Y - 1, Pos.Z, EBlockType::Air);
		const bool bGone = World->GetBlockTypeAt(Pos) == EBlockType::Air;
		const int32 Dropped = NewDrops().Num();
		ClearAll();

		// Brasno na lisaju na sredini kamenog poda: nova stranica (isti blok ili susjed) na punoj stranici
		World->BoneMealRandom.Initialize(66);
		int32 Added = 0, Bad = 0, Spread = 0;
		const FIntVector Center = Base + Up * 2 + East * 3;
		for (int32 Trial = 0; Trial < 40; Trial++)
		{
			for (int32 X = -2; X <= 2; X++)
			{
				for (int32 Y = -2; Y <= 2; Y++)
				{
					Set(Center + FIntVector(X, Y, -1), EBlockType::Stone);
				}
			}
			Set(Center + North, EBlockType::Stone);
			Set(Center, EBlockType::GlowLichen, StateOf(EBlockType::GlowLichen, { { TEXT("down"), TEXT("true") } }));
			World->ApplyBoneMeal(Center);
			int32 FacesAfter = 0;
			for (int32 X = -1; X <= 1; X++)
			{
				for (int32 Y = -1; Y <= 1; Y++)
				{
					const FIntVector At = Center + FIntVector(X, Y, 0);
					if (World->GetBlockTypeAt(At) != EBlockType::GlowLichen)
					{
						continue;
					}
					for (int32 Face = 0; Face < 6; Face++)
					{
						if (HasFace(At, FaceTable[Face]))
						{
							FacesAfter++;
							Bad += FMultifaceBlock::CanAttachTo(*World, At, FaceTable[Face].Direction) ? 0 : 1;
						}
					}
					Spread += At != Center ? 1 : 0;
				}
			}
			Added += FacesAfter - 1;
			ClearAll();
		}
		Check(bWall && First == TEXT("001000") && bFloor && Second == TEXT("101000") && Light == 7 && bValid && AfterFloor == TEXT("001000") && bGone && Dropped == 0
			&& Added == 40 && Bad == 0 && Spread > 0,
			FString::Printf(TEXT("lisaj: na zidu %s (001000 = sjever), drugom stranicom %s (101000 + pod), svjetlo %d (7), brasno meta %s; bez poda %s (001000), bez zida nestao %s, plijen rukom %d (0); brasno x40: novih stranica %d (40), bez oslonca %d (0), u susjednu celiju %d"),
				*First, *Second, Light, bValid ? TEXT("da") : TEXT("NE"), *AfterFloor, bGone ? TEXT("da") : TEXT("NE"), Dropped, Added, Bad, Spread));
	}

	// 6. Povijusa: stranica na zidu, ispod nje povijusa koja se drzi one iznad, penjalica; zid nestane - povijuse
	//    ispadnu (samo skarama). Skare je kopaju 2 puta brze.
	{
		const FIntVector Pos = Base + Up * 3 + West * 4;
		Set(Pos + North, EBlockType::Stone);
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::Vine, South, FVector(0.f, -1.f, 0.f));
		// Ispod: nema zida, ali povijusa iznad ima sjevernu stranicu (canSupportAtFace). Klik na povijusu bi je samo
		// dopunio (canBeReplaced), pa se celija zadaje izravno, bez kliknute stranice
		const bool bBelow = World->PlaceItemAt(Pos - Up, EItemType::Vine, FIntVector::ZeroValue, FVector(0.f, -0.6f, 0.8f));
		const FString BelowFaces = Faces(Pos - Up);
		FIntVector Facing = FIntVector::ZeroValue;
		const bool bClimb = World->IsClimbableAt(Pos, &Facing);
		const bool bReplace = World->IsReplaceableFor(Pos, EItemType::Stone);
		const float Hand = Mining->GetBreakTime(Pos, EItemType::None);
		const float Shears = Mining->GetBreakTime(Pos, EItemType::Shears);
		NewDrops();
		World->SetBlockType(Pos.X, Pos.Y - 1, Pos.Z, EBlockType::Air);
		const bool bBothGone = World->GetBlockTypeAt(Pos) == EBlockType::Air && World->GetBlockTypeAt(Pos - Up) == EBlockType::Air;
		const int32 Dropped = NewDrops().Num();
		ClearAll();
		Check(bPlaced && bBelow && BelowFaces == TEXT("001000") && bClimb && Facing == South && bReplace && FMath::IsNearlyEqual(Hand, 0.3f)
			&& FMath::IsNearlyEqual(Shears, 0.15f) && bBothGone && Dropped == 0,
			FString::Printf(TEXT("povijusa: na zidu %s, ispod povijuse %s %s (001000), penjalica %s, zid iza (%d,%d) (0,1); drugi predmet je zamijeni %s; rukom %.2f s (0.30), skarama %.2f s (0.15); bez zida obje nestale %s, plijen rukom %d (0)"),
				bPlaced ? TEXT("da") : TEXT("NE"), bBelow ? TEXT("da") : TEXT("NE"), *BelowFaces, bClimb ? TEXT("da") : TEXT("NE"), Facing.X, Facing.Y,
				bReplace ? TEXT("da") : TEXT("NE"), Hand, Shears, bBothGone ? TEXT("da") : TEXT("NE"), Dropped));
	}

	// 7. Rast povijuse (VineBlock.randomTick): povijusa na sjevernom zidu sirokom tri bloka, ispod stropa. U cetvrtini
	//    tickova smjer: dolje i sjever (stranica koju ima) daju povijusu ispod u pola slucajeva, istok i zapad povijusu
	//    uz zid, gore gornju stranicu, jug nista - svaki ishod 1/24. Pet povijusa u kvadru 9 x 3 x 9 zaustavi sirenje.
	{
		const FIntVector Pos = Base + Up * 3 + East * 8;
		const uint16 NorthVine = StateOf(EBlockType::Vine, { { TEXT("north"), TEXT("true") } });
		World->BlockTickRandom.Initialize(808);
		constexpr int32 Trials = 4800;
		int32 Down = 0, Sideways = 0, UpFace = 0, Other = 0;
		const auto Reset = [&]()
		{
			for (const FIntVector& Cell : { Pos - Up, Pos + East, Pos + West, Pos + South, Pos + East - Up, Pos + West - Up })
			{
				if (World->GetBlockTypeAt(Cell) != EBlockType::Air)
				{
					World->SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Air);
				}
			}
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Vine, NorthVine);
		};
		for (int32 X = -1; X <= 1; X++)
		{
			Set(Pos + North + East * X, EBlockType::Stone);
		}
		Set(Pos + Up, EBlockType::Stone);
		for (int32 Trial = 0; Trial < Trials; Trial++)
		{
			Reset();
			Def(EBlockType::Vine)->GetBehavior().RandomTick(*World, Pos, NorthVine, World->BlockTickRandom);
			const bool bDown = World->GetBlockTypeAt(Pos - Up) == EBlockType::Vine;
			const bool bSide = World->GetBlockTypeAt(Pos + East) == EBlockType::Vine || World->GetBlockTypeAt(Pos + West) == EBlockType::Vine;
			const bool bUp = Property(Pos, TEXT("up")) == TEXT("true");
			Down += bDown ? 1 : 0;
			Sideways += bSide ? 1 : 0;
			UpFace += bUp ? 1 : 0;
			Other += World->GetBlockTypeAt(Pos + South) != EBlockType::Air ? 1 : 0;
		}
		Reset();
		// Pet povijusa u kvadru (cetiri uz isti zid, tri i cetiri bloka dalje): sirenje u stranu staje, prema dolje ne
		for (const int32 X : { -4, -3, 3, 4 })
		{
			Set(Pos + North + East * X, EBlockType::Stone);
			Set(Pos + East * X, EBlockType::Vine, NorthVine);
		}
		int32 CrowdedSide = 0, CrowdedDown = 0;
		for (int32 Trial = 0; Trial < 2400; Trial++)
		{
			Reset();
			Def(EBlockType::Vine)->GetBehavior().RandomTick(*World, Pos, NorthVine, World->BlockTickRandom);
			CrowdedSide += World->GetBlockTypeAt(Pos + East) == EBlockType::Vine || World->GetBlockTypeAt(Pos + West) == EBlockType::Vine ? 1 : 0;
			CrowdedDown += World->GetBlockTypeAt(Pos - Up) == EBlockType::Vine ? 1 : 0;
		}
		ClearAll();
		const float Expected = Trials / 24.f;
		const float Tolerance = 3.f * FMath::Sqrt(Expected);
		Check(FMath::Abs(Down - Expected) < Tolerance && FMath::Abs(Sideways - 2.f * Expected) < 1.5f * Tolerance && FMath::Abs(UpFace - Expected) < Tolerance
			&& Other == 0 && CrowdedSide == 0 && CrowdedDown > 0,
			FString::Printf(TEXT("rast povijuse x%d: dolje %d (%.0f), u stranu %d (%.0f), gornja stranica %d (%.0f), prema jugu %d (0); s pet povijusa u kvadru u stranu %d (0), dolje %d (>0)"),
				Trials, Down, Expected, Sideways, 2.f * Expected, UpFace, Expected, Other, CrowdedSide, CrowdedDown));
	}

	// 8. Blijedi mahovinasti tepih: tepih s dnom i niskim stranicama uz zidove; tepih iznad bez dna nastaje uz zid koji
	//    se nastavlja, a donja stranica tada postane visoka; bez dna nema kolizije; brasno postavi tepih sa svim
	//    stranicama; tepih bez dna nestane kad ispod nema tepiha s dnom
	{
		const FIntVector Pos = Base + Up * 2 + South * 5;
		Set(Pos - Up, EBlockType::Stone);
		Set(Pos + North, EBlockType::Stone);
		Set(Pos + North + Up, EBlockType::Stone);
		Set(Pos + East, EBlockType::Stone);
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::PaleMossCarpet, Up, LookDown);
		const FString Placed = Property(Pos, TEXT("bottom")) + TEXT(" ") + Property(Pos, TEXT("north")) + TEXT(" ") + Property(Pos, TEXT("east"))
			+ TEXT(" ") + Property(Pos, TEXT("south"));
		// Iznad: tepih bez dna uz sjeverni zid (istocni se ne nastavlja) ili nista, svaka stranica 50 %
		if (World->GetBlockTypeAt(Pos + Up) == EBlockType::PaleMossCarpet)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Air);
		}
		// Brasno: tepih sa svim stranicama koje mogu nastati (sjever), a donji tepih dobije visoku stranicu
		const bool bValid = World->IsValidBoneMealTarget(Pos, EBlockType::PaleMossCarpet, World->GetBlockStateAt(Pos));
		World->ApplyBoneMeal(Pos);
		const FString Topper = Property(Pos + Up, TEXT("bottom")) + TEXT(" ") + Property(Pos + Up, TEXT("north")) + TEXT(" ") + Property(Pos + Up, TEXT("east"));
		const FString Tall = Property(Pos, TEXT("north"));
		const bool bTopperPassable = !World->IsCollisionFaceFull(Pos + Up, FIntVector(0, 0, -1)) && Def(EBlockType::PaleMossCarpet)->StateCollision.IsValidIndex(World->GetBlockStateAt(Pos + Up))
			&& Def(EBlockType::PaleMossCarpet)->StateCollision[World->GetBlockStateAt(Pos + Up)].Num() == 0;
		const bool bAgain = World->IsValidBoneMealTarget(Pos, EBlockType::PaleMossCarpet, World->GetBlockStateAt(Pos));
		// Bez zida nestaje stranica gornjeg tepiha, a s njom i tepih (nema stranica ni dna); donji ostaje, stranica niska
		NewDrops();
		World->SetBlockType(Pos.X, Pos.Y - 1, Pos.Z + 1, EBlockType::Air);
		const bool bTopGone = World->GetBlockTypeAt(Pos + Up) == EBlockType::Air;
		const FString BaseNorth = Property(Pos, TEXT("north"));
		const int32 TopDrops = NewDrops().Num();
		// Statistika setPlacedBy: tepih iznad u pola slucajeva
		int32 Toppers = 0;
		for (int32 Trial = 0; Trial < 400; Trial++)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Air);
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			Set(Pos + North + Up, EBlockType::Stone);
			World->PlaceItemAt(Pos, EItemType::PaleMossCarpet, Up, LookDown);
			Toppers += World->GetBlockTypeAt(Pos + Up) == EBlockType::PaleMossCarpet ? 1 : 0;
		}
		NewDrops();
		ClearAll();
		Check(bPlaced && Placed == TEXT("true low low none") && bValid && Topper == TEXT("false low none") && Tall == TEXT("tall") && bTopperPassable
			&& !bAgain && bTopGone && BaseNorth == TEXT("low") && TopDrops == 0 && FMath::Abs(Toppers - 200) < 45,
			FString::Printf(TEXT("blijedi tepih: postavljen %s (true low low none = dno, sjever i istok uz zid), brasno meta %s, tepih iznad %s (false low none), donja stranica %s (tall), gornji bez kolizije %s, ponovno meta %s (ne); bez zida gornji nestao %s, donja stranica %s (low: tepih s dnom stranicu stvara iznova), plijen %d (0); tepih iznad pri postavljanju %d od 400 (200)"),
				*Placed, bValid ? TEXT("da") : TEXT("NE"), *Topper, *Tall, bTopperPassable ? TEXT("da") : TEXT("NE"), bAgain ? TEXT("DA") : TEXT("ne"),
				bTopGone ? TEXT("da") : TEXT("NE"), *BaseNorth, TopDrops, Toppers));
	}

	// 9. Visece biljke: korijen i cvijet spora na donjoj stranici kamena, ne na podu; viseca mahovina u nizu (vrh je
	//    samo najdonja), brasno je produlji, a bez oslonca se niz rusi tick po tick
	{
		const FIntVector Ceiling = Base + Up * 8 + West * 8;
		Set(Ceiling, EBlockType::Stone);
		Set(Ceiling + East * 2, EBlockType::Stone);
		Set(Ceiling + East * 4, EBlockType::Stone);
		const FVector LookUp(0.1f, 0.2f, 0.97f);
		const bool bRoots = World->PlaceItemAt(Ceiling - Up, EItemType::HangingRoots, Up * -1, LookUp);
		const bool bSpore = World->PlaceItemAt(Ceiling + East * 2 - Up, EItemType::SporeBlossom, Up * -1, LookUp);
		const bool bRootsFloor = World->PlaceItemAt(Ceiling + Up, EItemType::HangingRoots, Up, LookDown);
		const bool bSporeFloor = World->PlaceItemAt(Ceiling + East * 2 + Up, EItemType::SporeBlossom, Up, LookDown);
		const FIntVector Moss = Ceiling + East * 4 - Up;
		World->PlaceItemAt(Moss, EItemType::PaleHangingMoss, Up * -1, LookUp);
		World->PlaceItemAt(Moss - Up, EItemType::PaleHangingMoss, Up * -1, LookUp);
		FString Tips = Property(Moss, TEXT("tip")) + Property(Moss - Up, TEXT("tip"));
		World->ApplyBoneMeal(Moss);
		Tips += TEXT(" ") + Property(Moss, TEXT("tip")) + Property(Moss - Up, TEXT("tip")) + Property(Moss - Up * 2, TEXT("tip"));
		const bool bNoMossFloor = !World->PlaceItemAt(Ceiling + East * 4 + Up, EItemType::PaleHangingMoss, Up, LookDown);
		// Rusenje: oslonac nestane; svaki blok niza padne tick nakon onoga iznad
		NewDrops();
		World->SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z, EBlockType::Air);
		const bool bRootsGone = World->GetBlockTypeAt(Ceiling - Up) == EBlockType::Air;
		World->SetBlockType(Ceiling.X + 4, Ceiling.Y, Ceiling.Z, EBlockType::Air);
		FString Collapse;
		for (int32 Tick = 0; Tick < 4; Tick++)
		{
			int32 Left = 0;
			for (int32 Index = 0; Index < 3; Index++)
			{
				Left += World->GetBlockTypeAt(Moss - Up * Index) == EBlockType::PaleHangingMoss ? 1 : 0;
			}
			Collapse += FString::FromInt(Left);
			World->GetClock()->StepServerTick();
		}
		const int32 Dropped = NewDrops().Num();
		ClearAll();
		Check(bRoots && bSpore && !bRootsFloor && !bSporeFloor && Tips == TEXT("falsetrue falsefalsetrue") && bNoMossFloor && bRootsGone && Collapse == TEXT("3210")
			&& Dropped == 0,
			FString::Printf(TEXT("visece: korijen %s, cvijet spora %s, na podu %s/%s (ne/ne); vrh mahovine %s (falsetrue falsefalsetrue), mahovina na podu %s (ne); bez oslonca korijen nestao %s, niz mahovine po ticku %s (3210), plijen rukom %d (0)"),
				bRoots ? TEXT("da") : TEXT("NE"), bSpore ? TEXT("da") : TEXT("NE"), bRootsFloor ? TEXT("DA") : TEXT("ne"), bSporeFloor ? TEXT("DA") : TEXT("ne"),
				*Tips, bNoMossFloor ? TEXT("ne") : TEXT("DA"), bRootsGone ? TEXT("da") : TEXT("NE"), *Collapse, Dropped));
	}

	// 10. Cvijet spora: po animateTicku spora koja pada (0.7 bloka iznad dna celije) i 14 spora u zraku u praznim
	//     celijama do 10 blokova oko i 9 ispod; spora koja pada nestane na tlu; spora u zraku zivi 500-1000 tickova
	//     (ParticleLimit 1000). Viseca mahovina pod blijedim hrastom sumi jednom u 500 animateTickova.
	{
		const FIntVector Spore = Base + Up * 8;
		Set(Spore + Up, EBlockType::Stone);
		Set(Spore, EBlockType::SporeBlossom);
		Set(Spore - Up * 3, EBlockType::Stone);
		World->EnsureParticleComponents();
		for (TArray<FBlockParticle>& List : World->BlockParticles)
		{
			List.Reset();
		}
		World->ParticleRandom.Initialize(5);
		const bool bAnimated = World->AnimateBlock(Spore);
		const int32 Falls = World->BlockParticles[SporeFallParticleKind].Num();
		const int32 Airs = World->BlockParticles[SporeAirParticleKind].Num();
		const FVector FallAt = Falls ? World->BlockParticles[SporeFallParticleKind][0].Position : FVector::ZeroVector;
		const bool bFallInCell = FMath::Abs(FallAt.X - Spore.X) <= 0.5 && FMath::Abs(FallAt.Y - Spore.Y) <= 0.5 && FMath::IsNearlyEqual(FallAt.Z, Spore.Z + 0.2, 1e-3);
		int32 AirLifetimeMin = MAX_int32, AirLifetimeMax = 0;
		for (const FBlockParticle& Particle : World->BlockParticles[SporeAirParticleKind])
		{
			AirLifetimeMin = FMath::Min(AirLifetimeMin, Particle.Lifetime);
			AirLifetimeMax = FMath::Max(AirLifetimeMax, Particle.Lifetime);
		}
		// Spora koja pada stigne do kamena tri bloka nize i nestane prije kraja trajanja
		int32 Ticks = 0;
		while (World->BlockParticles[SporeFallParticleKind].Num() > 0 && Ticks < 2000)
		{
			World->StepBlockParticles();
			Ticks++;
		}
		const int32 Lifetime = Falls ? (int32)(64.f / 0.9f) : 0;
		// Ogranicenje broja spora u zraku
		for (int32 Animate = 0; Animate < 120; Animate++)
		{
			World->AnimateBlock(Spore);
		}
		const int32 Limited = World->BlockParticles[SporeAirParticleKind].Num();
		for (TArray<FBlockParticle>& List : World->BlockParticles)
		{
			List.Reset();
		}
		ClearAll();

		// Zvuk mahovine: pod deblom blijedog hrasta da, pod kamenom ne
		const FIntVector Moss = Base + Up * 8 + East * 6;
		Set(Moss + Up, EBlockType::PaleOakLog);
		Set(Moss, EBlockType::PaleHangingMoss);
		Set(Moss + East * 2 + Up, EBlockType::Stone);
		Set(Moss + East * 2, EBlockType::PaleHangingMoss);
		World->EventSoundsPlayed = 0;
		for (int32 Animate = 0; Animate < 20000; Animate++)
		{
			World->AnimateBlock(Moss);
		}
		const int32 UnderLog = World->EventSoundsPlayed;
		World->EventSoundsPlayed = 0;
		for (int32 Animate = 0; Animate < 20000; Animate++)
		{
			World->AnimateBlock(Moss + East * 2);
		}
		const int32 UnderStone = World->EventSoundsPlayed;
		ClearAll();
		Check(bAnimated && Falls == 1 && Airs == 14 && bFallInCell && AirLifetimeMin >= 500 && AirLifetimeMax <= 1000 && Ticks > 0 && Ticks < Lifetime
			&& Limited == SporeAirLimit && FMath::Abs(UnderLog - 40) < 20 && UnderStone == 0,
			FString::Printf(TEXT("spore: padajucih %d (1) na visini %.3f iznad sredista (0.200), u zraku %d (14), trajanje %d-%d (500-1000); padajuca na tlu nakon %d tickova (< %d); spora u zraku nakon 120 animateTickova %d (%d); mahovina pod blijedim hrastom %d od 20000 (40), pod kamenom %d (0)"),
				Falls, FallAt.Z - Spore.Z, Airs, AirLifetimeMin, AirLifetimeMax, Ticks, Lifetime, Limited, SporeAirLimit, UnderLog, UnderStone));
	}

	NewDrops();
	UE_LOG(LogVoxelBlocks, Warning, TEXT("[FLATPLANT] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 0.5f;
}

#endif
