// voxel.belltest: zvono (Docs/PLAN_AllBlocks.md, korak 9, dio 9e) - postavljanje, oslonac, jedan i dva zida, zvonjava
// po strani, ljuljanje i plijen ([BELL] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BellBlock.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockEntityRenderers.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FBellTest : public FVoxelTest
{
public:
	FBellTest() : FVoxelTest(TEXT("[BELL]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FBellTest> GBellTestCommand(
	TEXT("voxel.belltest"),
	TEXT("Provjeri dio 9e: zvono (postavljanje, oslonac, jedan i dva zida, zvonjava po strani, ljuljanje, plijen)."));

float FBellTest::Run(const TArray<FString>& Args)
{
	/** BellBlockEntity.DURATION: ljuljanje traje 50 tickova */
	constexpr int32 BellDuration = 50;
	constexpr float BlockSize = VoxelConstants::BlockSize;

	AVoxelWorld* World = VoxelWorld.Get();
	const FBlockDefinition* Bell = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Bell) : nullptr;
	if (!Player.IsValid() || !Bell)
	{
		Warn(TEXT("test: nema igraca ili zvona u registryju"));
		return 0.f;
	}

	const auto Describe = [World, Bell](const FIntVector& Pos)
	{
		if (World->GetBlockTypeAt(Pos) != EBlockType::Bell)
		{
			return StaticEnum<EBlockType>()->GetNameStringByValue((int64)World->GetBlockTypeAt(Pos));
		}
		const uint16 State = World->GetBlockStateAt(Pos);
		return FString::Printf(TEXT("%s %s"), *BSP::GetValueName(BSP::BellAttachment, Bell->GetValue(State, BSP::BellAttachment)),
			*BSP::GetValueName(BSP::Facing, Bell->GetValue(State, BSP::Facing)));
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [World, &Seen]()
	{
		FString Text;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Text += (Text.IsEmpty() ? TEXT("") : TEXT(",")) + StaticEnum<EItemType>()->GetNameStringByValue((int64)It->ItemType);
				It->Destroy();
			}
		}
		return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
	};

	// 1. Podaci iz dumpa: 4 nacina vjesanja x 4 smjera x powered x shaking, cvrstoca 5 (rukom 7.5 s), krampa bez obveze,
	//    zvuk nakovnja, tocka ljuljanja (8, 12, 8), modeli okvira i tijela, predmet i zvuk zvonjave
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		Expect(Bell->Behavior == EBlockBehavior::Bell && Bell->GetNumStates() == 64, TEXT("ponasanje i 64 stanja"));
		Expect(FMath::IsNearlyEqual(Bell->TimeToDestroy, 7.5f) && Registry->HasBlockTag(Bell->BlockType, TEXT("mineable/pickaxe")) && !Bell->bRequiresTool, TEXT("kopanje"));
		Expect(!Bell->bFullCube && !Bell->bBlocksLight && Bell->bHasCollision, TEXT("oblik"));
		Expect(Bell->BellPivot.Equals(FVector3f(8.f, 12.f, 8.f)), TEXT("tocka ljuljanja"));
		Expect(Bell->ModelIndexByName.Contains(TEXT("body")) && Bell->ModelIndexByName.Contains(TEXT("bell_floor"))
			&& Bell->ModelIndexByName.Contains(TEXT("bell_between_walls_y90")), TEXT("modeli"));
		Expect(Registry->GetItemDefinition(EItemType::Bell) != nullptr, TEXT("predmet"));
		Expect(Registry->GetRandomBlockSound(EBlockType::Bell, EBlockSoundEvent::Place) != nullptr, TEXT("zvuk postavljanja"));
		float Volume = 0.f, Pitch = 0.f;
		Expect(Registry->GetEventSound(TEXT("block.bell.use"), Volume, Pitch) != nullptr, TEXT("zvuk block.bell.use"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: zvono; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Obris i kolizija po stanju (BellBlock.getVoxelShape): pod je okvir 16 x 16 x 8 po osi facing, strop i zid oko tijela
	{
		const uint16 FloorNorth = Bell->SetValue(0, BSP::Facing, FIntVector(0, -1, 0));
		const uint16 FloorEast = Bell->SetValue(0, BSP::Facing, FIntVector(1, 0, 0));
		const uint16 Ceiling = Bell->SetValue(0, BSP::BellAttachment, EBellAttachType::Ceiling);
		const FBox North = World->GetBlockOutlineBox(EBlockType::Bell, FloorNorth);
		const FBox East = World->GetBlockOutlineBox(EBlockType::Bell, FloorEast);
		const FBox Top = World->GetBlockOutlineBox(EBlockType::Bell, Ceiling);
		const float Px = BlockSize / 16.f;
		const bool bNorth = North.GetSize().Equals(FVector(16.f * Px, 8.f * Px, 16.f * Px), 0.01f);
		const bool bEast = East.GetSize().Equals(FVector(8.f * Px, 16.f * Px, 16.f * Px), 0.01f);
		const bool bTop = Top.Min.Equals(FVector(-4.f * Px, -4.f * Px, -50.f + 4.f * Px), 0.01f) && Top.Max.Equals(FVector(4.f * Px, 4.f * Px, 50.f), 0.01f);
		Check(bNorth && bEast && bTop, FString::Printf(TEXT("obris: pod sjever %s (100 50 100), pod istok %s (50 100 100), strop Z %.2f..%.2f (-25..50)"),
			*North.GetSize().ToCompactString(), *East.GetSize().ToCompactString(), Top.Min.Z, Top.Max.Z));
	}

	// Poligon visoko iznad igraca
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, -1, 0);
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
			for (int32 DZ = -2; DZ <= 2; DZ++)
			{
				Cells.Add(Pos + FIntVector(0, 0, DZ));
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
	const FVector LookEast(0.95f, 0.f, -0.3f), LookNorth(0.f, -0.95f, 0.3f), LookWest(-0.95f, 0.f, -0.2f);

	// 3. Postavljanje (BellBlock.getStateForPlacement): pod i strop s facing po pogledu, zid prema kliknutom bloku, dva zida
	//    kad drze oba susjeda; bok ploce (nije cvrst) daje pod jer je ispod kamen; bez oslonca se ne postavlja
	{
		const FIntVector Floor = Base;
		Set(Floor, EBlockType::Stone);
		World->PlaceItemAt(Floor + Up, EItemType::Bell, Up, LookEast);
		Built.Add(Floor + Up);
		const FString OnFloor = Describe(Floor + Up);

		const FIntVector Ceiling = Base + North * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		World->PlaceItemAt(Ceiling - Up, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(Ceiling - Up);
		const FString UnderCeiling = Describe(Ceiling - Up);

		const FIntVector Wall = Base + North * 6 + Up * 2;
		Set(Wall, EBlockType::Stone);
		World->PlaceItemAt(Wall + East, EItemType::Bell, East, LookWest);
		Built.Add(Wall + East);
		const FString OnWall = Describe(Wall + East);

		const FIntVector Double = Base + North * 9 + Up * 2;
		Set(Double, EBlockType::Stone);
		Set(Double + East * 2, EBlockType::Stone);
		World->PlaceItemAt(Double + East, EItemType::Bell, East, LookWest);
		Built.Add(Double + East);
		const FString BetweenWalls = Describe(Double + East);

		const FBlockDefinition* Slab = Registry->GetBlockDefinition(EBlockType::OakSlab);
		const FIntVector SlabPos = Base + North * 12 + Up * 2;
		Set(SlabPos, EBlockType::OakSlab, Slab->SetValue(0, BSP::SlabType, ESlabType::Bottom));
		Set(SlabPos + East - Up, EBlockType::Stone);
		World->PlaceItemAt(SlabPos + East, EItemType::Bell, East, LookWest);
		Built.Add(SlabPos + East);
		const FString BySlab = Describe(SlabPos + East);

		const FIntVector Lone = Base + North * 15 + Up * 2;
		Set(Lone, EBlockType::OakSlab, Slab->SetValue(0, BSP::SlabType, ESlabType::Bottom));
		const bool bLone = World->PlaceItemAt(Lone + East, EItemType::Bell, East, LookWest);
		const FString LoneCell = Describe(Lone + East);
		Check(OnFloor == TEXT("floor east") && UnderCeiling == TEXT("ceiling north") && OnWall == TEXT("single_wall west")
			&& BetweenWalls == TEXT("double_wall west") && BySlab == TEXT("floor west") && !bLone && LoneCell == TEXT("Air"),
			FString::Printf(TEXT("postavljanje: pod %s (floor east), strop %s (ceiling north), zid %s (single_wall west), dva zida %s (double_wall west), bok ploce nad kamenom %s (floor west), bez oslonca %s (Air)"),
				*OnFloor, *UnderCeiling, *OnWall, *BetweenWalls, *BySlab, *LoneCell));
		ClearAll();
		NewDrops();
	}

	// 4. Zidovi (BellBlock.updateShape): bez zida prema kojem gleda zvono visi o drugom; novi zid nasuprot daje dva zida;
	//    bez oba zvono padne i ispusti sebe. Bez poda i bez stropa isto
	{
		const FIntVector A = Base + North * 18 + Up * 2;
		const FIntVector Cell = A + East;
		const FIntVector B = A + East * 2;
		Set(A, EBlockType::Stone);
		Set(B, EBlockType::Stone);
		World->PlaceItemAt(Cell, EItemType::Bell, East, LookWest);
		Built.Add(Cell);
		World->DestroyBlockAt(A, /*bDropItems=*/false);
		const FString WithoutWest = Describe(Cell);
		World->PlaceBlockAt(A, EBlockType::Stone);
		const FString WestBack = Describe(Cell);
		World->DestroyBlockAt(B, /*bDropItems=*/false);
		const FString WithoutEast = Describe(Cell);
		NewDrops();
		World->DestroyBlockAt(A, /*bDropItems=*/false);
		const FString WithoutBoth = Describe(Cell);
		const FString WallDrops = NewDrops();

		const FIntVector Floor = A + North * 3;
		Set(Floor, EBlockType::Stone);
		World->PlaceItemAt(Floor + Up, EItemType::Bell, Up, LookEast);
		Built.Add(Floor + Up);
		const FIntVector Ceiling = Floor + East * 3 + Up * 3;
		Set(Ceiling, EBlockType::Stone);
		World->PlaceItemAt(Ceiling - Up, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(Ceiling - Up);
		NewDrops();
		World->DestroyBlockAt(Floor, /*bDropItems=*/false);
		const FString WithoutFloor = Describe(Floor + Up);
		const FString FloorDrops = NewDrops();
		World->DestroyBlockAt(Ceiling, /*bDropItems=*/false);
		const FString WithoutCeiling = Describe(Ceiling - Up);
		const FString CeilingDrops = NewDrops();
		Check(WithoutWest == TEXT("single_wall east") && WestBack == TEXT("double_wall east") && WithoutEast == TEXT("single_wall west")
			&& WithoutBoth == TEXT("Air") && WallDrops == TEXT("Bell") && WithoutFloor == TEXT("Air") && FloorDrops == TEXT("Bell")
			&& WithoutCeiling == TEXT("Air") && CeilingDrops == TEXT("Bell"),
			FString::Printf(TEXT("zidovi: bez zapadnog %s (single_wall east), zapadni natrag %s (double_wall east), bez istocnog %s (single_wall west), bez oba %s uz drop %s; bez poda %s uz %s, bez stropa %s uz %s (Air, Bell)"),
				*WithoutWest, *WestBack, *WithoutEast, *WithoutBoth, *WallDrops, *WithoutFloor, *FloorDrops, *WithoutCeiling, *CeilingDrops));
		ClearAll();
		NewDrops();
	}

	// 5. Zvonjava po strani (BellBlock.isProperHit): pod facing=east zvoni s istoka i zapada, ne sa sjevera, odozgo ni s
	//    istoka iznad 0.8124 bloka; strop sa svake strane, ne odozdo; zid facing=west sa sjevera, ne sa zapada
	const auto Hit = [World](const FIntVector& Pos, const FIntVector& Face, double Height)
	{
		const FVector Center = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		return Center + FVector(Face) * (BlockSize * 0.5f) + FVector(0., 0., (Height - 0.5) * BlockSize);
	};
	const FIntVector FloorBell = Base + North * 24 + Up;
	Set(FloorBell - Up, EBlockType::Stone);
	World->PlaceItemAt(FloorBell, EItemType::Bell, Up, LookEast);
	Built.Add(FloorBell);
	{
		const FIntVector CeilingBell = FloorBell + East * 3 + Up * 2;
		Set(CeilingBell + Up, EBlockType::Stone);
		World->PlaceItemAt(CeilingBell, EItemType::Bell, Up * -1, LookNorth);
		Built.Add(CeilingBell);
		const FIntVector WallBell = FloorBell + East * 6 + Up * 2;
		Set(WallBell - East, EBlockType::Stone);
		World->PlaceItemAt(WallBell, EItemType::Bell, East, LookWest);
		Built.Add(WallBell);

		const auto Ring = [World, &Hit](const FIntVector& Pos, const FIntVector& Face, double Height)
		{
			const int32 Before = World->EventSoundsPlayed;
			const bool bRang = World->UseBlockAt(Pos, FVector::ForwardVector, Hit(Pos, Face, Height), FVector(Face));
			return bRang && World->EventSoundsPlayed == Before + 1 && World->LastEventSound == FName(TEXT("block.bell.use")) ? TEXT("da") : TEXT("ne");
		};
		const FIntVector South(0, 1, 0), West(-1, 0, 0);
		const FString Floor = FString::Printf(TEXT("%s %s %s %s %s"), Ring(FloorBell, East, 0.5), Ring(FloorBell, West, 0.3),
			Ring(FloorBell, North, 0.5), Ring(FloorBell, Up, 1.0), Ring(FloorBell, East, 0.9));
		const FString Top = FString::Printf(TEXT("%s %s %s"), Ring(CeilingBell, North, 0.5), Ring(CeilingBell, East, 0.5), Ring(CeilingBell, Up * -1, 0.0));
		const FString Side = FString::Printf(TEXT("%s %s %s"), Ring(WallBell, North, 0.5), Ring(WallBell, South, 0.5), Ring(WallBell, West, 0.5));
		Check(Floor == TEXT("da da ne ne ne") && Top == TEXT("da da ne") && Side == TEXT("da da ne"),
			FString::Printf(TEXT("strana: pod istok, zapad, sjever, vrh, istok na 0.9 = %s (da da ne ne ne); strop sjever, istok, dno = %s (da da ne); zid sjever, jug, zapad = %s (da da ne)"),
				*Floor, *Top, *Side));
	}

	// 6. Ljuljanje (BellBlockEntity, BellModel.setupAnim): udarac s istoka zaljulja rub tijela prema zapadu, sin(t/pi)/(4+t/3);
	//    novi udarac sa sjevera krene od nule prema jugu; nakon 50 tickova zvono miruje, okvir opet nosi tijelo
	{
		const auto Shaking = [World, Bell](const FIntVector& Pos) { return BSP::GetValueName(BSP::Shaking, Bell->GetValue(World->GetBlockStateAt(Pos), BSP::Shaking)); };
		const auto Lip = [World](const FIntVector& Pos)
		{
			World->BlockEntityRenderers->GetBells().Animate(0.f);
			const ABlockPartActor* Actor = World->BlockEntityRenderers->GetBells().GetActor(Pos);
			return Actor ? Actor->GetActorQuat().RotateVector(FVector(0., 0., -1.)) : FVector::ZeroVector;
		};
		const auto Expected = [](float Ticks) { return FMath::Sin(Ticks / UE_PI) / (4.f + Ticks / 3.f); };
		// Jedan tick sadrzaja zvona (BellBlockEntity.tick) i prikaz tijela koji ga prati
		const auto TickBell = [World](const FIntVector& Pos)
		{
			if (FBellBlockEntity* Bell = CastBlockEntity<FBellBlockEntity>(World->GetBlockEntity(Pos, false)))
			{
				Bell->Tick(*World, Pos);
			}
			World->UpdateBlockEntityDisplays();
		};
		const auto SwingOf = [World](const FIntVector& Pos)
		{
			const FBellBlockEntity* Bell = CastBlockEntity<FBellBlockEntity>(World->GetBlockEntity(Pos, false));
			return Bell && Bell->bShaking ? Bell : nullptr;
		};
		const auto Ring = [World](const FIntVector& Pos, const FVector& HitLocation, const FIntVector& Face)
		{
			World->UseBlockAt(Pos, FVector::ForwardVector, HitLocation, FVector(Face));
			World->UpdateBlockEntityDisplays();
		};

		Ring(FloorBell, Hit(FloorBell, East, 0.5), East);
		const ABlockPartActor* Body = World->BlockEntityRenderers->GetBells().GetActor(FloorBell);
		const bool bBody = Body && Body->GetPartComponent()->GetStaticMesh() != nullptr;
		const FString StateAtHit = Shaking(FloorBell);
		const FVector BodyOffset = Body ? Body->GetActorLocation() - World->GridToWorld(FloorBell.X, FloorBell.Y, FloorBell.Z) : FVector::ZeroVector;
		for (int32 Tick = 0; Tick < 5; Tick++)
		{
			TickBell(FloorBell);
		}
		const FVector EastLip = Lip(FloorBell);
		const bool bEastSwing = FMath::IsNearlyEqual(EastLip.X, -FMath::Sin(Expected(5.f)), 1e-3) && FMath::Abs(EastLip.Y) < 1e-3;

		Ring(FloorBell, Hit(FloorBell, East * -1, 0.5), East * -1);
		const int32 TicksAfterRing = SwingOf(FloorBell) ? SwingOf(FloorBell)->Ticks : -1;
		FBellBlock::AttemptToRing(*World, FloorBell, North);
		for (int32 Tick = 0; Tick < 3; Tick++)
		{
			TickBell(FloorBell);
		}
		const FVector NorthLip = Lip(FloorBell);
		const bool bNorthSwing = FMath::IsNearlyEqual(NorthLip.Y, FMath::Sin(Expected(3.f)), 1e-3) && FMath::Abs(NorthLip.X) < 1e-3;
		for (int32 Tick = 3; Tick < BellDuration - 1; Tick++)
		{
			TickBell(FloorBell);
		}
		const FString At49 = Shaking(FloorBell);
		TickBell(FloorBell);
		const FString At50 = Shaking(FloorBell);
		const bool bGone = World->BlockEntityRenderers->GetBells().GetActor(FloorBell) == nullptr && !SwingOf(FloorBell);
		Check(bBody && StateAtHit == TEXT("true") && BodyOffset.Equals(FVector(0., 0., 25.), 0.01) && bEastSwing && TicksAfterRing == 0
			&& bNorthSwing && At49 == TEXT("true") && At50 == TEXT("false") && bGone,
			FString::Printf(TEXT("ljuljanje: tijelo %s, shaking %s (true), tocka %s (0 0 25), rub s istoka t=5 %s (X %.4f), novi udarac ticks %d (0), rub sa sjevera t=3 %s (Y %.4f), t=49 %s, t=50 %s, actor %s"),
				bBody ? TEXT("ima mesh") : TEXT("NEMA"), *StateAtHit, *BodyOffset.ToCompactString(), *EastLip.ToCompactString(), -FMath::Sin(Expected(5.f)),
				TicksAfterRing, *NorthLip.ToCompactString(), FMath::Sin(Expected(3.f)), *At49, *At50, bGone ? TEXT("uklonjen") : TEXT("OSTAO")));

		// Lom dok se ljulja: actor nestane u sljedecem ticku, ispadne zvono
		Ring(FloorBell, Hit(FloorBell, East, 0.5), East);
		NewDrops();
		World->DestroyBlockAt(FloorBell, /*bDropItems=*/true);
		TickBell(FloorBell);
		const FString Drops = NewDrops();
		Check(World->BlockEntityRenderers->GetBells().GetActor(FloorBell) == nullptr && !SwingOf(FloorBell) && Drops == TEXT("Bell"),
			FString::Printf(TEXT("lom dok se ljulja: actor %s, drop %s (Bell)"), World->BlockEntityRenderers->GetBells().GetActor(FloorBell) ? TEXT("OSTAO") : TEXT("uklonjen"), *Drops));
	}
	ClearAll();
	NewDrops();

	// 7. Plijen (blocks/bell): zvono rukom i krampom
	{
		FRandomStream Random(9);
		const auto DropText = [World, &Random](EItemType Tool)
		{
			TArray<FLootDrop> Out;
			World->GetBlockDrops(EBlockType::Bell, 0, Tool, Out, &Random);
			FString Text;
			for (const FLootDrop& Drop : Out)
			{
				Text += FString::Printf(TEXT("%s%s x%d"), Text.IsEmpty() ? TEXT("") : TEXT(","),
					*StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item), Drop.Count);
			}
			return Text.IsEmpty() ? FString(TEXT("nista")) : Text;
		};
		const FString Hand = DropText(EItemType::None);
		const FString Pick = DropText(EItemType::WoodenPickaxe);
		Check(Hand == TEXT("Bell x1") && Pick == TEXT("Bell x1"), FString::Printf(TEXT("plijen: rukom %s, krampom %s (Bell x1)"), *Hand, *Pick));
	}

	Finish();
	return 0.f;
}

#endif
