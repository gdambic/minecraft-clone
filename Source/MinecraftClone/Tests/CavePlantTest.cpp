// voxel.caveplanttest: biljke koje rastu bez neba (Docs/PLAN_AllBlocks.md, korak 6, dio 6f) - kakao, spiljske vrijeze,
// bambus, veliki kapljicasti list s nagibom pod igracem i mali kapljicasti list ([CAVEPLANT] u logu). Headless run se
// nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "BlockBehavior.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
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

class FCavePlantTest : public FVoxelTest
{
public:
	FCavePlantTest() : FVoxelTest(TEXT("[CAVEPLANT]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Stopala igraca 2.5 s nakon pada na list (kad je list vec nagnut do kraja) */
	float FeetAfterFull = 0.f;

	/** Promjene nagiba lista (vrijeme igre, polozaj, nagib) iz sonde promjena stanja svijeta */
	TArray<TTuple<int64, FIntVector, ETilt>> TiltLog;
};

static TVoxelTestCommand<FCavePlantTest> GCavePlantTestCommand(
	TEXT("voxel.caveplanttest"),
	TEXT("Provjeri dio 6f: kakao, spiljske vrijeze, bambus, veliki i mali kapljicasti list."));

float FCavePlantTest::Run(const TArray<FString>& Args)
{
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
	const auto Name = [World](const FIntVector& Pos) { return StaticEnum<EBlockType>()->GetNameStringByValue((int64)World->GetBlockTypeAt(Pos)); };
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
	const FVector LookUp(0.2f, 0.3f, 0.93f);
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0), South(0, 1, 0);

	// 1. Podaci: osam blokova, ponasanje po klasi, broj stanja (bez waterlogged), brasno, predmeti koji ih postavljaju,
	//    svjetlo bobica, penjalice, kolizija bambusa i lista po nagibu, zvukovi
	{
		TArray<FString> Wrong;
		const auto Expect = [&](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		const struct { EBlockType Type; EBlockBehavior Behavior; int32 States; EBoneMealType BoneMeal; EItemType Item; } Expected[] = {
			{ EBlockType::Cocoa, EBlockBehavior::Cocoa, 12, EBoneMealType::Cocoa, EItemType::CocoaBeans },
			{ EBlockType::CaveVines, EBlockBehavior::CaveVines, 52, EBoneMealType::CaveVines, EItemType::GlowBerries },
			{ EBlockType::CaveVinesPlant, EBlockBehavior::CaveVinesPlant, 2, EBoneMealType::CaveVines, EItemType::None },
			{ EBlockType::Bamboo, EBlockBehavior::Bamboo, 12, EBoneMealType::Bamboo, EItemType::Bamboo },
			{ EBlockType::BambooSapling, EBlockBehavior::BambooSapling, 1, EBoneMealType::BambooSapling, EItemType::None },
			{ EBlockType::BigDripleaf, EBlockBehavior::BigDripleaf, 16, EBoneMealType::BigDripleaf, EItemType::BigDripleaf },
			{ EBlockType::BigDripleafStem, EBlockBehavior::BigDripleafStem, 4, EBoneMealType::BigDripleafStem, EItemType::None },
			{ EBlockType::SmallDripleaf, EBlockBehavior::DoublePlant, 8, EBoneMealType::SmallDripleaf, EItemType::SmallDripleaf },
		};
		for (const auto& E : Expected)
		{
			const FBlockDefinition* D = Def(E.Type);
			const FBlockDefinition* ByItem = E.Item != EItemType::None ? Registry->GetBlockForItem(E.Item) : nullptr;
			Expect(D && D->Behavior == E.Behavior && D->GetNumStates() == E.States && D->BoneMeal.Type == E.BoneMeal && D->Models.Num() > 0
				&& D->PlaceableFromItem == E.Item && (E.Item == EItemType::None || (ByItem && ByItem->BlockType == E.Type)),
				*StaticEnum<EBlockType>()->GetNameStringByValue((int64)E.Type));
		}
		const FBlockDefinition* Vines = Def(EBlockType::CaveVines);
		const FBlockDefinition* Plant = Def(EBlockType::CaveVinesPlant);
		const uint16 Lit = StateOf(EBlockType::CaveVines, { { TEXT("berries"), TEXT("true") }, { TEXT("age"), TEXT("7") } });
		Expect(Vines && Plant && Vines->GetStateLightLevel(Lit) == 14 && Vines->GetStateLightLevel(0) == 0
			&& Plant->GetStateLightLevel(StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } })) == 14 && Plant->GetStateLightLevel(0) == 0,
			TEXT("svjetlo bobica 14"));
		Expect(Registry->HasBlockTag(EBlockType::CaveVines, TEXT("climbable")) && Registry->HasBlockTag(EBlockType::CaveVinesPlant, TEXT("climbable")),
			TEXT("vrijeze penjalice"));
		// Kolizija bambusa Block.column(3, 0, 16); lista po nagibu: none i unstable 11-15 piksela, partial 11-13, full nista
		const FBlockDefinition* Bamboo = Def(EBlockType::Bamboo);
		const bool bBambooBox = Bamboo && Bamboo->StateCollision.Num() == 12 && Bamboo->StateCollision[0].Num() == 1
			&& FMath::IsNearlyEqual(Bamboo->StateCollision[0][0].GetSize().X, 3.0 / 16.0, 1e-4) && FMath::IsNearlyEqual(Bamboo->StateCollision[0][0].GetSize().Z, 1.0, 1e-4);
		Expect(bBambooBox, TEXT("kolizija bambusa"));
		const auto LeafTop = [&](const TCHAR* Tilt)
		{
			const FBlockDefinition* Leaf = Def(EBlockType::BigDripleaf);
			const uint16 State = StateOf(EBlockType::BigDripleaf, { { TEXT("tilt"), Tilt } });
			if (!Leaf || !Leaf->StateCollision.IsValidIndex(State))
			{
				return -1.0;
			}
			return Leaf->StateCollision[State].Num() == 0 ? 0.0 : (Leaf->StateCollision[State][0].Max.Z + 0.5) * 16.0;
		};
		Expect(FMath::IsNearlyEqual(LeafTop(TEXT("none")), 15.0, 1e-3) && FMath::IsNearlyEqual(LeafTop(TEXT("unstable")), 15.0, 1e-3)
			&& FMath::IsNearlyEqual(LeafTop(TEXT("partial")), 13.0, 1e-3) && LeafTop(TEXT("full")) == 0.0, TEXT("kolizija lista po nagibu"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.cave_vines.pick_berries"), Volume, Pitch) && Registry->GetEventSound(TEXT("block.big_dripleaf.tilt_down"), Volume, Pitch)
			&& Registry->GetEventSound(TEXT("block.big_dripleaf.tilt_up"), Volume, Pitch), TEXT("zvukovi branja i nagiba"));
		const FItemDefinition* BambooItem = Registry->GetItemDefinition(EItemType::Bamboo);
		Expect(BambooItem && BambooItem->BurnTime == 50, TEXT("bambus gori 50 tickova"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: 8 blokova (ponasanje, stanja, brasno, predmet), bobice svjetlo 14, vrijeze penjalice, kolizija bambusa 3 piksela, list po nagibu 15/15/13/nista, zvukovi, gorivo; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti: zrna kakaa u smedu boju, dva bambusa u stap, devet bambusa u blok bambusa
	{
		const EItemType N = EItemType::None;
		const EItemType B = EItemType::Bamboo;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Dye = Made({ EItemType::CocoaBeans, N, N, N }, 2);
		const FString Stick = Made({ B, N, B, N }, 2);
		const FString Block = Made({ B, B, B, B, B, B, B, B, B }, 3);
		Check(Dye == TEXT("BrownDye x1") && Stick == TEXT("Stick x1") && Block == TEXT("BambooBlock x1"),
			FString::Printf(TEXT("recepti: zrna kakaa %s (BrownDye x1), 2 bambusa %s (Stick x1), 9 bambusa %s (BambooBlock x1)"), *Dye, *Stick, *Block));
	}

	// 3. Plijen po tablicama iz jara: zreli kakao 3 zrna, vrijeze samo s bobicama, mali list samo skarama,
	//    stabljika daje list, mladica bambus
	{
		FRandomStream Random(17);
		const auto Count = [World, &Random](EBlockType Type, uint16 State, EItemType Tool, EItemType Item)
		{
			TArray<FLootDrop> Out;
			World->GetBlockDrops(Type, State, Tool, Out, &Random);
			int32 Total = 0;
			for (const FLootDrop& Drop : Out)
			{
				Total += Drop.Item == Item ? Drop.Count : 100;
			}
			return Total;
		};
		const int32 Cocoa0 = Count(EBlockType::Cocoa, 0, EItemType::None, EItemType::CocoaBeans);
		const int32 Cocoa2 = Count(EBlockType::Cocoa, StateOf(EBlockType::Cocoa, { { TEXT("age"), TEXT("2") } }), EItemType::None, EItemType::CocoaBeans);
		const int32 VinesLit = Count(EBlockType::CaveVines, StateOf(EBlockType::CaveVines, { { TEXT("berries"), TEXT("true") } }), EItemType::None, EItemType::GlowBerries);
		const int32 VinesBare = Count(EBlockType::CaveVines, 0, EItemType::None, EItemType::GlowBerries);
		const int32 PlantLit = Count(EBlockType::CaveVinesPlant, StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } }), EItemType::None, EItemType::GlowBerries);
		const int32 PlantBare = Count(EBlockType::CaveVinesPlant, 0, EItemType::None, EItemType::GlowBerries);
		const int32 SmallHand = Count(EBlockType::SmallDripleaf, 0, EItemType::None, EItemType::SmallDripleaf);
		const int32 SmallShears = Count(EBlockType::SmallDripleaf, 0, EItemType::Shears, EItemType::SmallDripleaf);
		const int32 Stem = Count(EBlockType::BigDripleafStem, 0, EItemType::None, EItemType::BigDripleaf);
		const int32 Leaf = Count(EBlockType::BigDripleaf, 0, EItemType::None, EItemType::BigDripleaf);
		const int32 Sapling = Count(EBlockType::BambooSapling, 0, EItemType::None, EItemType::Bamboo);
		const int32 Stalk = Count(EBlockType::Bamboo, 0, EItemType::None, EItemType::Bamboo);
		Check(Cocoa0 == 1 && Cocoa2 == 3 && VinesLit == 1 && VinesBare == 0 && PlantLit == 1 && PlantBare == 0 && SmallHand == 0 && SmallShears == 1
			&& Stem == 1 && Leaf == 1 && Sapling == 1 && Stalk == 1,
			FString::Printf(TEXT("plijen: kakao %d/%d (1/3), vrh vrijeze s bobicama %d bez %d (1/0), tijelo %d/%d (1/0), mali list rukom %d skarama %d (0/1), stabljika %d list %d (1/1), mladica %d bambus %d (1/1)"),
				Cocoa0, Cocoa2, VinesLit, VinesBare, PlantLit, PlantBare, SmallHand, SmallShears, Stem, Leaf, Sapling, Stalk));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 24));
	const auto Set = [World](const FIntVector& Pos, EBlockType Type, uint16 State = 0)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, Type, State);
	};
	const auto Steps = [World](int32 Count)
	{
		for (int32 Index = 0; Index < Count; Index++)
		{
			World->GetClock()->StepServerTick();
		}
	};

	// 4. Kakao: postavlja se samo na deblo prasume i gleda prema njemu; nasumicnim tickom u 1 od 5 tickova
	//    odraste (2000 pokusaja), brasno ga dize do 2, mac ga kopa 1.5 puta brze, bez debla otpadne s 3 zrna
	{
		const FIntVector CocoaLog = Base;
		const FIntVector Oak = Base + North * 3;
		Set(CocoaLog, EBlockType::JungleLog);
		Set(Oak, EBlockType::OakLog);
		const bool bPlaced = World->PlaceItemAt(CocoaLog + East, EItemType::CocoaBeans, East, FVector(-1.f, 0.f, 0.f));
		const FString Facing = Property(CocoaLog + East, TEXT("facing"));
		const bool bOnOak = World->PlaceItemAt(Oak + East, EItemType::CocoaBeans, East, FVector(-1.f, 0.f, 0.f));
		const bool bOnTop = World->PlaceItemAt(CocoaLog + Up, EItemType::CocoaBeans, Up, LookDown);
		Check(bPlaced && World->GetBlockTypeAt(CocoaLog + East) == EBlockType::Cocoa && Facing == TEXT("west") && !bOnOak && !bOnTop,
			FString::Printf(TEXT("kakao: na bok debla prasume %s, gleda %s (west), na hrast %s, na vrh debla %s"),
				bPlaced ? TEXT("da") : TEXT("NE"), *Facing, bOnOak ? TEXT("DA") : TEXT("ne"), bOnTop ? TEXT("DA") : TEXT("ne")));

		const FBlockDefinition* Cocoa = Def(EBlockType::Cocoa);
		const uint16 Young = Cocoa->SetValue(World->GetBlockStateAt(CocoaLog + East), BSP::Age, 0);
		World->BlockTickRandom.Initialize(606);
		int32 Grown = 0;
		for (int32 Attempt = 0; Attempt < 2000; Attempt++)
		{
			World->SetBlockStateAt(CocoaLog + East, Young);
			Cocoa->GetBehavior().RandomTick(*World, CocoaLog + East, Young, World->BlockTickRandom);
			Grown += Property(CocoaLog + East, TEXT("age")) == TEXT("1") ? 1 : 0;
		}
		World->SetBlockStateAt(CocoaLog + East, Young);
		const float HandTime = Mining->GetBreakTime(CocoaLog + East, EItemType::None);
		const float SwordTime = Mining->GetBreakTime(CocoaLog + East, EItemType::IronSword);
		const bool bMeal1 = World->ApplyBoneMeal(CocoaLog + East);
		const bool bMeal2 = World->ApplyBoneMeal(CocoaLog + East);
		const bool bMeal3 = World->ApplyBoneMeal(CocoaLog + East);
		const FString Age = Property(CocoaLog + East, TEXT("age"));
		Check(Grown >= 340 && Grown <= 460 && bMeal1 && bMeal2 && !bMeal3 && Age == TEXT("2")
			&& FMath::IsNearlyEqual(HandTime, 0.30f, 0.001f) && FMath::IsNearlyEqual(SwordTime, 0.20f, 0.001f),
			FString::Printf(TEXT("kakao raste: nasumicni tick %d od 2000 (400 +- 60), brasno %d%d%d (110) do dobi %s (2), kopanje rukom %.2f s (0.30) macem %.2f s (0.20)"),
				Grown, bMeal1, bMeal2, bMeal3, *Age, HandTime, SwordTime));

		NewDrops();
		World->DestroyBlockAt(CocoaLog, /*bDropItems=*/false);
		const TMap<EItemType, int32> Drops = NewDrops();
		const int32 Beans = Drops.FindRef(EItemType::CocoaBeans);
		Check(World->GetBlockTypeAt(CocoaLog + East) == EBlockType::Air && Beans == 3,
			FString::Printf(TEXT("kakao bez debla: %s, ispalo zrna %d (3)"), *Name(CocoaLog + East), Beans));
	}

	// 5. Spiljske vrijeze: bobice se postavljaju pod cvrstu donju stranicu i pod vrijezu (gornja tada postane tijelo);
	//    vrh raste prema dolje s 0.1 po nasumicnom ticku i bobicama u 0.11 novih; brasno daje bobice, bobice
	//    svijetle 14 i beru se desnim klikom; tijelo bez vrijeze ispod postane vrh, a vrijeze bez oslonca padaju
	//    jedna po jedna, tick po tick
	{
		const FIntVector Ceiling = Base + East * 5 + Up * 8;
		Set(Ceiling, EBlockType::Stone);
		Set(Ceiling - Up * 8, EBlockType::Stone);
		const bool bFirst = World->PlaceItemAt(Ceiling - Up, EItemType::GlowBerries, Up * -1, LookUp);
		const bool bSecond = World->PlaceItemAt(Ceiling - Up * 2, EItemType::GlowBerries, Up * -1, LookUp);
		const bool bFloor = World->PlaceItemAt(Ceiling - Up * 7, EItemType::GlowBerries, Up, LookDown);
		Check(bFirst && bSecond && !bFloor && Name(Ceiling - Up) == TEXT("CaveVinesPlant") && Name(Ceiling - Up * 2) == TEXT("CaveVines"),
			FString::Printf(TEXT("vrijeze: pod kamenom %s, ispod vrijeze %s, na podu %s; gore %s (CaveVinesPlant), dolje %s (CaveVines)"),
				bFirst ? TEXT("da") : TEXT("NE"), bSecond ? TEXT("da") : TEXT("NE"), bFloor ? TEXT("DA") : TEXT("ne"), *Name(Ceiling - Up), *Name(Ceiling - Up * 2)));

		// Rast: vrh na Ceiling - 2, starost 0; svaki pokusaj iznova
		const FIntVector Head = Ceiling - Up * 2;
		const uint16 Fresh = StateOf(EBlockType::CaveVines, { { TEXT("age"), TEXT("0") }, { TEXT("berries"), TEXT("false") } });
		World->BlockTickRandom.Initialize(707);
		int32 Grown = 0;
		int32 WithBerries = 0;
		bool bChainOk = true;
		for (int32 Attempt = 0; Attempt < 2000; Attempt++)
		{
			World->SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Fresh);
			Def(EBlockType::CaveVines)->GetBehavior().RandomTick(*World, Head, Fresh, World->BlockTickRandom);
			if (World->GetBlockTypeAt(Head - Up) == EBlockType::CaveVines)
			{
				Grown++;
				WithBerries += Property(Head - Up, TEXT("berries")) == TEXT("true") ? 1 : 0;
				bChainOk &= Property(Head - Up, TEXT("age")) == TEXT("1") && Name(Head) == TEXT("CaveVinesPlant");
				World->SetBlockType(Head.X, Head.Y, Head.Z - 1, EBlockType::Air);
			}
		}
		const uint16 Old = StateOf(EBlockType::CaveVines, { { TEXT("age"), TEXT("25") } });
		World->SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Old);
		for (int32 Attempt = 0; Attempt < 200; Attempt++)
		{
			Def(EBlockType::CaveVines)->GetBehavior().RandomTick(*World, Head, Old, World->BlockTickRandom);
		}
		const bool bOldStill = World->GetBlockTypeAt(Head - Up) == EBlockType::Air;
		Check(Grown >= 155 && Grown <= 245 && WithBerries >= 8 && WithBerries <= 40 && bChainOk && bOldStill,
			FString::Printf(TEXT("rast vrijeze: naraslo %d od 2000 (200 +- 45), s bobicama %d (22 +- 14), novi vrh dobi 1 i stari postao tijelo %s, dob 25 ne raste %s"),
				Grown, WithBerries, bChainOk ? TEXT("da") : TEXT("NE"), bOldStill ? TEXT("da") : TEXT("NE")));

		// Brasno, svjetlo i branje
		World->SetBlockType(Head.X, Head.Y, Head.Z, EBlockType::CaveVines, Fresh);
		NewDrops();
		const bool bMeal = World->ApplyBoneMeal(Head);
		const int32 Light = World->GetBlockLightAt(Head);
		const bool bMealAgain = World->ApplyBoneMeal(Head);
		const bool bPicked = World->UseBlockAt(Head, LookUp);
		const int32 Berries = NewDrops().FindRef(EItemType::GlowBerries);
		const bool bPickedAgain = World->UseBlockAt(Head, LookUp);
		const int32 LightAfter = World->GetBlockLightAt(Head);
		Check(bMeal && !bMealAgain && Light == 14 && bPicked && Berries == 1 && !bPickedAgain && Property(Head, TEXT("berries")) == TEXT("false") && LightAfter == 0,
			FString::Printf(TEXT("bobice: brasno %s, ponovno %s, svjetlo %d (14), branje %s ispalo %d (1), ponovno %s, svjetlo poslije %d (0)"),
				bMeal ? TEXT("da") : TEXT("NE"), bMealAgain ? TEXT("DA") : TEXT("ne"), Light, bPicked ? TEXT("da") : TEXT("NE"), Berries,
				bPickedAgain ? TEXT("DA") : TEXT("ne"), LightAfter));

		// Tijelo s bobicama kad vrh ispod nestane postane vrh i zadrzi bobice
		World->SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - 1, EBlockType::CaveVinesPlant, StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("true") } }));
		World->DestroyBlockAt(Head, /*bDropItems=*/false);
		const bool bBecameHead = Name(Ceiling - Up) == TEXT("CaveVines") && Property(Ceiling - Up, TEXT("berries")) == TEXT("true");

		// Lanac od cetiri ispod kamena: lom gornjeg -> ostali padaju tick po tick
		const uint16 Body = StateOf(EBlockType::CaveVinesPlant, { { TEXT("berries"), TEXT("false") } });
		for (int32 Index = 1; Index <= 3; Index++)
		{
			World->SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - Index, EBlockType::CaveVinesPlant, Body);
		}
		World->SetBlockType(Ceiling.X, Ceiling.Y, Ceiling.Z - 4, EBlockType::CaveVines, Fresh);
		World->DestroyBlockAt(Ceiling - Up, /*bDropItems=*/false);
		FString Left;
		for (int32 Step = 0; Step < 4; Step++)
		{
			int32 Count = 0;
			for (int32 Index = 2; Index <= 4; Index++)
			{
				const EBlockType Vine = World->GetBlockTypeAt(Ceiling - Up * Index);
				Count += Vine == EBlockType::CaveVines || Vine == EBlockType::CaveVinesPlant ? 1 : 0;
			}
			Left += FString::Printf(TEXT("%s%d"), Left.IsEmpty() ? TEXT("") : TEXT(" "), Count);
			Steps(1);
		}
		NewDrops();
		Check(bBecameHead && Left == TEXT("3 2 1 0"),
			FString::Printf(TEXT("vrijeze: tijelo bez vrha postalo vrh s bobicama %s; bez oslonca po ticku ostaje %s (3 2 1 0)"),
				bBecameHead ? TEXT("da") : TEXT("NE"), *Left));
	}

	// 6. Bambus: na podlozi mladica, na kamenu nista; brasno na mladici stvori bambus iznad (mladica postane bambus),
	//    brasno na bambusu raste do stage 1 (visina 12-16) s liscem odozgo veliko, veliko, malo; mac ga lomi
	//    odmah; bez podloge pada blok po blok i svaki ispusti bambus
	{
		const FIntVector Ground = Base + East * 10;
		Set(Ground, EBlockType::Grass);
		Set(Ground + North * 2, EBlockType::Stone);
		const bool bSapling = World->PlaceItemAt(Ground + Up, EItemType::Bamboo, Up, LookDown);
		const bool bOnStone = World->PlaceItemAt(Ground + North * 2 + Up, EItemType::Bamboo, Up, LookDown);
		const FString Planted = Name(Ground + Up);
		const bool bMeal = World->ApplyBoneMeal(Ground + Up);
		const FString AfterMeal = Name(Ground + Up) + TEXT("/") + Name(Ground + Up * 2) + TEXT(":") + Property(Ground + Up * 2, TEXT("leaves"));
		Check(bSapling && Planted == TEXT("BambooSapling") && !bOnStone && bMeal && AfterMeal == TEXT("Bamboo/Bamboo:small"),
			FString::Printf(TEXT("bambus: na travi %s (BambooSapling), na kamenu %s, brasno na mladici %s -> %s (Bamboo/Bamboo:small)"),
				*Planted, bOnStone ? TEXT("DA") : TEXT("ne"), bMeal ? TEXT("da") : TEXT("NE"), *AfterMeal));

		// Predmet bambusa na vrh bambusa postavi bambus, ne mladicu
		const bool bStacked = World->PlaceItemAt(Ground + Up * 3, EItemType::Bamboo, Up, LookDown);
		const FString Stacked = Name(Ground + Up * 3);
		World->DestroyBlockAt(Ground + Up * 3, /*bDropItems=*/false);

		World->BoneMealRandom.Initialize(808);
		int32 Meals = 0;
		while (Meals < 40 && World->ApplyBoneMeal(Ground + Up))
		{
			Meals++;
		}
		const int32 Height = World->GetBambooHeight(Ground + Up, 1) + 1;
		const FIntVector Top = Ground + Up * Height;
		FString Leaves;
		bool bAllOld = true;
		for (int32 Index = 0; Index < Height; Index++)
		{
			const FString Leaf = Property(Top - Up * Index, TEXT("leaves"));
			Leaves += Index < 3 ? Leaf.Left(1) : (Leaf == TEXT("none") ? TEXT("") : TEXT("?"));
			bAllOld &= Property(Top - Up * Index, TEXT("age")) == TEXT("1");
		}
		const FString TopStage = Property(Top, TEXT("stage"));
		Check(bStacked && Stacked == TEXT("Bamboo") && Height >= 12 && Height <= 16 && (TopStage == TEXT("1") || Height == 16)
			&& Leaves == TEXT("lls") && bAllOld && !World->ApplyBoneMeal(Top),
			FString::Printf(TEXT("bambus raste: na bambus %s (Bamboo), %d brasna -> visina %d (12-16), vrh stage %s, lisce odozgo %s (lls), svi stari %s"),
				*Stacked, Meals, Height, *TopStage, *Leaves, bAllOld ? TEXT("da") : TEXT("NE")));

		const float Sword = Mining->GetBreakTime(Ground + Up, EItemType::IronSword);
		const float Axe = Mining->GetBreakTime(Ground + Up, EItemType::WoodenAxe);
		const float Hand = Mining->GetBreakTime(Ground + Up, EItemType::None);
		NewDrops();
		World->DestroyBlockAt(Ground + Up, /*bDropItems=*/false);
		Steps(Height + 2);
		int32 Left = 0;
		for (int32 Index = 1; Index <= Height; Index++)
		{
			Left += World->GetBlockTypeAt(Ground + Up * Index) == EBlockType::Bamboo ? 1 : 0;
		}
		const int32 Dropped = NewDrops().FindRef(EItemType::Bamboo);
		Check(Sword == 0.f && FMath::IsNearlyEqual(Axe, 0.75f, 0.001f) && FMath::IsNearlyEqual(Hand, 1.5f, 0.001f) && Left == 0 && Dropped == Height - 1,
			FString::Printf(TEXT("bambus: mac %.2f s (0), drvena sjekira %.2f (0.75), ruka %.2f (1.50); bez podloge ostalo %d (0), ispalo %d (%d)"),
				Sword, Axe, Hand, Left, Dropped, Height - 1));
	}

	// 7. Veliki kapljicasti list: na glini gleda prema igracu, list na listu pretvori donji u stabljiku istog smjera,
	//    brasno na listu i na stabljici dize list, do stropa; lom donje stabljike srusi sve tick po tick
	{
		const FIntVector Ground = Base + East * 15;
		Set(Ground, EBlockType::Clay);
		Set(Ground + Up * 6, EBlockType::Stone);
		const bool bLeaf = World->PlaceItemAt(Ground + Up, EItemType::BigDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const bool bOnLeaf = World->PlaceItemAt(Ground + Up * 2, EItemType::BigDripleaf, Up, FVector(1.f, 0.f, -0.3f));
		const FString Lower = Name(Ground + Up) + TEXT(":") + Property(Ground + Up, TEXT("facing"));
		const FString Upper = Name(Ground + Up * 2) + TEXT(":") + Property(Ground + Up * 2, TEXT("facing"));
		const bool bLeafMeal = World->ApplyBoneMeal(Ground + Up * 2);
		const bool bStemMeal = World->ApplyBoneMeal(Ground + Up);
		const bool bLastMeal = World->ApplyBoneMeal(Ground + Up);
		const bool bBlocked = !World->ApplyBoneMeal(Ground + Up);
		FString Column;
		for (int32 Index = 1; Index <= 5; Index++)
		{
			Column += World->GetBlockTypeAt(Ground + Up * Index) == EBlockType::BigDripleafStem ? TEXT("s") : World->GetBlockTypeAt(Ground + Up * Index) == EBlockType::BigDripleaf ? TEXT("L") : TEXT(".");
		}
		Check(bLeaf && bOnLeaf && Lower == TEXT("BigDripleafStem:south") && Upper == TEXT("BigDripleaf:south") && bLeafMeal && bStemMeal && bLastMeal && bBlocked
			&& Column == TEXT("ssssL"),
			FString::Printf(TEXT("veliki list: dolje %s (BigDripleafStem:south), gore %s (BigDripleaf:south), brasno na listu %s, na stabljici %s, do stropa %s; stupac %s (ssssL)"),
				*Lower, *Upper, bLeafMeal ? TEXT("da") : TEXT("NE"), bStemMeal ? TEXT("da") : TEXT("NE"), bBlocked ? TEXT("da") : TEXT("NE"), *Column));

		NewDrops();
		World->DestroyBlockAt(Ground + Up, /*bDropItems=*/false);
		FString Left;
		for (int32 Step = 0; Step < 5; Step++)
		{
			int32 Count = 0;
			for (int32 Index = 2; Index <= 5; Index++)
			{
				const EBlockType Type = World->GetBlockTypeAt(Ground + Up * Index);
				Count += Type == EBlockType::BigDripleaf || Type == EBlockType::BigDripleafStem ? 1 : 0;
			}
			Left += FString::Printf(TEXT("%s%d"), Left.IsEmpty() ? TEXT("") : TEXT(" "), Count);
			Steps(1);
		}
		const int32 Dropped = NewDrops().FindRef(EItemType::BigDripleaf);
		Check(Left == TEXT("4 3 2 0 0") && Dropped == 4,
			FString::Printf(TEXT("veliki list bez podloge: po ticku ostaje %s (4 3 2 0 0; list pada odmah sa zadnjom stabljikom), ispalo %d (4)"), *Left, Dropped));
	}

	// 8. Mali kapljicasti list: dvije polovice na mahovini i glini, na travi ne; brasno ga pretvori u veliki
	//    visine Mth.nextInt(2, 5) koliko ima mjesta (400 pokusaja), istog smjera
	{
		const FIntVector Ground = Base + East * 20;
		Set(Ground, EBlockType::MossBlock);
		Set(Ground + North * 2, EBlockType::Grass);
		const bool bPlaced = World->PlaceItemAt(Ground + Up, EItemType::SmallDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const bool bOnGrass = World->PlaceItemAt(Ground + North * 2 + Up, EItemType::SmallDripleaf, Up, FVector(0.f, -1.f, -0.3f));
		const FString Halves = Property(Ground + Up, TEXT("half")) + TEXT("/") + Property(Ground + Up * 2, TEXT("half"))
			+ TEXT(":") + Property(Ground + Up, TEXT("facing")) + TEXT("/") + Property(Ground + Up * 2, TEXT("facing"));
		Check(bPlaced && !bOnGrass && Halves == TEXT("lower/upper:south/south"),
			FString::Printf(TEXT("mali list: na mahovini %s, na travi %s, polovice %s (lower/upper:south/south)"),
				bPlaced ? TEXT("da") : TEXT("NE"), bOnGrass ? TEXT("DA") : TEXT("ne"), *Halves));

		const FBlockDefinition* Small = Def(EBlockType::SmallDripleaf);
		const uint16 Facing = Small->SetValue(0, BSP::Facing, FIntVector(-1, 0, 0));
		World->BoneMealRandom.Initialize(909);
		int32 Heights[7] = {};
		bool bFacing = true;
		// Celije se brisu odozgo, da donja polovica ne ostane bez gornje (lom s plijenom)
		const auto Grow = [&](bool bUpper)
		{
			for (int32 Index = 6; Index >= 1; Index--)
			{
				World->SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
			}
			World->SetBlockType(Ground.X, Ground.Y, Ground.Z + 1, EBlockType::SmallDripleaf, Small->SetValue(Facing, BSP::DoubleBlockHalf, EDoubleBlockHalf::Lower));
			World->SetBlockType(Ground.X, Ground.Y, Ground.Z + 2, EBlockType::SmallDripleaf, Small->SetValue(Facing, BSP::DoubleBlockHalf, EDoubleBlockHalf::Upper));
			World->ApplyBoneMeal(bUpper ? Ground + Up * 2 : Ground + Up);
			int32 Height = 0;
			while (Height < 6 && (World->GetBlockTypeAt(Ground + Up * (Height + 1)) == EBlockType::BigDripleafStem || World->GetBlockTypeAt(Ground + Up * (Height + 1)) == EBlockType::BigDripleaf))
			{
				Height++;
			}
			bFacing &= Property(Ground + Up * Height, TEXT("facing")) == TEXT("west") && World->GetBlockTypeAt(Ground + Up * Height) == EBlockType::BigDripleaf;
			return Height;
		};
		for (int32 Attempt = 0; Attempt < 400; Attempt++)
		{
			Heights[FMath::Clamp(Grow((Attempt & 1) != 0), 0, 6)]++;
		}
		const bool bUniform = Heights[0] == 0 && Heights[1] == 0 && Heights[6] == 0
			&& Heights[2] >= 70 && Heights[2] <= 130 && Heights[3] >= 70 && Heights[3] <= 130
			&& Heights[4] >= 70 && Heights[4] <= 130 && Heights[5] >= 70 && Heights[5] <= 130;
		// Strop na visini 4: mjesta su tri celije
		Set(Ground + Up * 4, EBlockType::Stone);
		int32 MaxLow = 0;
		for (int32 Attempt = 0; Attempt < 40; Attempt++)
		{
			for (int32 Index = 3; Index >= 1; Index--)
			{
				World->SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
			}
			World->SetBlockType(Ground.X, Ground.Y, Ground.Z + 1, EBlockType::SmallDripleaf, Small->SetValue(Facing, BSP::DoubleBlockHalf, EDoubleBlockHalf::Lower));
			World->SetBlockType(Ground.X, Ground.Y, Ground.Z + 2, EBlockType::SmallDripleaf, Small->SetValue(Facing, BSP::DoubleBlockHalf, EDoubleBlockHalf::Upper));
			World->ApplyBoneMeal(Ground + Up);
			int32 Height = 0;
			while (Height < 3 && World->GetBlockTypeAt(Ground + Up * (Height + 1)) != EBlockType::Air && World->GetBlockTypeAt(Ground + Up * (Height + 1)) != EBlockType::Stone)
			{
				Height++;
			}
			MaxLow = FMath::Max(MaxLow, Height);
		}
		Check(bUniform && bFacing && MaxLow == 3,
			FString::Printf(TEXT("mali list brasnom: visine 2/3/4/5 = %d/%d/%d/%d od 400 (100 +- 30, ostalo %d), list zapad %s, pod stropom najvise %d (3)"),
				Heights[2], Heights[3], Heights[4], Heights[5], Heights[0] + Heights[1] + Heights[6], bFacing ? TEXT("da") : TEXT("NE"), MaxLow));
		for (int32 Index = 4; Index >= 1; Index--)
		{
			World->SetBlockType(Ground.X, Ground.Y, Ground.Z + Index, EBlockType::Air);
		}
	}

	// 9. Nagib: igrac spusten na list (glina, stabljika, list): unstable odmah, partial nakon 10 tickova, full nakon
	//    jos 10 (igrac propadne), none nakon 100; igrac ispod 11 / 16 lista ga vise ne nagne
	const FIntVector Clay = Base + East * 25;
	Set(Clay, EBlockType::Clay);
	Set(Clay + Up, EBlockType::BigDripleafStem, StateOf(EBlockType::BigDripleafStem, { { TEXT("facing"), TEXT("north") } }));
	Set(Clay + Up * 2, EBlockType::BigDripleaf, StateOf(EBlockType::BigDripleaf, { { TEXT("facing"), TEXT("north") } }));
	const FIntVector Leaf = Clay + Up * 2;
	const FVector LeafCenter = World->GridToWorld(Leaf.X, Leaf.Y, Leaf.Z);
	const float LeafTop = (float)LeafCenter.Z - VoxelConstants::BlockSize * 0.5f + VoxelConstants::BlockSize * 15.f / 16.f;
	const float HalfHeight = Player->GetDefaultHalfHeight();
	Player->SetActorLocation(FVector(LeafCenter.X, LeafCenter.Y, LeafTop + HalfHeight + 20.f), false, nullptr, ETeleportType::TeleportPhysics);
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
	TiltLog.Reset();
	World->StateChangeProbe = [this, World, Leaf](const FIntVector& Pos, uint16 NewState)
	{
		if (Pos == Leaf && World->GetBlockTypeAt(Pos) == EBlockType::BigDripleaf)
		{
			TiltLog.Add(MakeTuple(World->GetGameTime(), Pos, Registry->GetBlockDefinition(EBlockType::BigDripleaf)->GetValue(NewState, BSP::Tilt)));
		}
	};

	Schedule(2.5f, [this, HalfHeight]()
	{
		if (Player.IsValid())
		{
			FeetAfterFull = (float)Player->GetActorLocation().Z - HalfHeight;
		}
	});
	Schedule(8.0f, [this, World, Leaf, LeafTop]()
	{
		FString Sequence;
		int64 First = -1;
		World->StateChangeProbe = nullptr;
		for (const TTuple<int64, FIntVector, ETilt>& Entry : TiltLog)
		{
			if (Entry.Get<1>() != Leaf)
			{
				continue;
			}
			First = First < 0 ? Entry.Get<0>() : First;
			Sequence += FString::Printf(TEXT("%s%s@%lld"), Sequence.IsEmpty() ? TEXT("") : TEXT(" "), *BSP::GetValueName(BSP::Tilt, Entry.Get<2>()), Entry.Get<0>() - First);
		}
		Check(Sequence == TEXT("unstable@0 partial@10 full@20 none@120") && FeetAfterFull < LeafTop - 50.f,
			FString::Printf(TEXT("nagib: %s (unstable@0 partial@10 full@20 none@120), stopala nakon pada %.1f (ispod %.1f)"),
				*Sequence, FeetAfterFull, LeafTop - 50.f));
		Finish();
	});
	return 9.0f;
}

#endif
