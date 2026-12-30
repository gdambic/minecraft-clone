// voxel.shelftest: polica, gramofon i ukrasna posuda (Docs/PLAN_AllBlocks.md, korak 7, dio 7e) - polja police, zamjena,
// prikaz, ploce, pjesma, note, punjenje posude, ljuljanje i krhotine ([SHELF] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Block.h"
#include "BlockRegistry.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "ShelfItemsActor.h"
#include "ContainerBlock.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "BlockEntityRenderers.h"
#include "VoxelChunkRenderer.h"
#include "BlockParticleComponent.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

namespace
{
	FInventorySlot MakeSlot(EItemType Item, int32 Quantity)
	{
		FInventorySlot Slot;
		Slot.ItemType = Item;
		Slot.Quantity = Quantity;
		return Slot;
	}
}

class FShelfTest : public FVoxelTest
{
public:
	FShelfTest() : FVoxelTest(TEXT("[SHELF]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FShelfTest> GShelfTestCommand(
	TEXT("voxel.shelftest"),
	TEXT("Provjeri dio 7e: policu (polja, zamjena, prikaz), gramofon (ploce, pjesma, note) i ukrasnu posudu (punjenje, ljuljanje, krhotine)."));

float FShelfTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	const FBlockDefinition* Shelf = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::OakShelf) : nullptr;
	const FBlockDefinition* Jukebox = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Jukebox) : nullptr;
	const FBlockDefinition* Pot = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::DecoratedPot) : nullptr;
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes || !Shelf || !Jukebox || !Pot)
	{
		Warn(TEXT("test: nema igraca, registryja, recepata ili definicija"));
		return 0.f;
	}

	const auto ItemName = [](EItemType Item) { return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item); };
	const auto SlotText = [&ItemName](const FInventorySlot& Slot)
	{
		return Slot.IsEmpty() ? FString(TEXT("prazno")) : FString::Printf(TEXT("%s x%d"), *ItemName(Slot.ItemType), Slot.Quantity);
	};
	const auto DropsText = [&ItemName](const TArray<AItemDrop*>& Drops)
	{
		TMap<EItemType, int32> Counts;
		for (const AItemDrop* Drop : Drops)
		{
			Counts.FindOrAdd(Drop->ItemType)++;
		}
		Counts.KeySort([](EItemType A, EItemType B) { return (uint16)A < (uint16)B; });
		TArray<FString> Out;
		for (const TPair<EItemType, int32>& Pair : Counts)
		{
			Out.Add(FString::Printf(TEXT("%s x%d"), *ItemName(Pair.Key), Pair.Value));
		}
		return Out.Num() ? FString::Join(Out, TEXT(", ")) : FString(TEXT("nista"));
	};
	TSet<AItemDrop*> Seen;
	const auto MarkDrops = [World, &Seen]()
	{
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
	};
	const auto NewDrops = [World, &Seen]()
	{
		TArray<AItemDrop*> Result;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.Add(*It);
			}
		}
		return Result;
	};
	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetValueName(World->GetBlockStateAt(Pos), Name) : FString();
	};
	MarkDrops();

	// 1. Podaci iz jara: polica (cetiri smjera, struja, lanac; tri polja, sjekira 3 s), gramofon (has_record, jedno polje),
	//    posuda (smjer i razbijenost; jedno polje, odmah puca, alati koji je razbiju), ploce i recepti
	{
		Check(Shelf->Behavior == EBlockBehavior::Shelf && Shelf->GetNumStates() == 32 && Shelf->ContainerSize == 3
			&& FMath::IsNearlyEqual(Shelf->TimeToDestroy, 3.f) && Registry->HasBlockTag(Shelf->BlockType, TEXT("mineable/axe")) && Shelf->SoundGroup == EBlockSoundGroup::Shelf,
			FString::Printf(TEXT("polica: stanja %d (32), polja %d (3), kopanje %.2f s (3.00), sjekira, zvuk Shelf"),
				Shelf->GetNumStates(), Shelf->ContainerSize, Shelf->TimeToDestroy));
		Check(Jukebox->Behavior == EBlockBehavior::Jukebox && Jukebox->GetNumStates() == 2 && Jukebox->ContainerSize == 1 && Jukebox->bFullCube
			&& FMath::IsNearlyEqual(Jukebox->TimeToDestroy, 3.f),
			FString::Printf(TEXT("gramofon: stanja %d (2), polja %d (1), puna kocka, kopanje %.2f s (3.00)"),
				Jukebox->GetNumStates(), Jukebox->ContainerSize, Jukebox->TimeToDestroy));
		const FBox PotOutline = World->GetBlockOutlineBox(EBlockType::DecoratedPot, 0);
		const float PotPixels = PotOutline.GetSize().X / VoxelConstants::BlockSize * 16.f;
		Check(Pot->Behavior == EBlockBehavior::DecoratedPot && Pot->GetNumStates() == 8 && Pot->ContainerSize == 1 && Pot->TimeToDestroy == 0.f
			&& Pot->ShatterTools.Contains(EItemType::WoodenPickaxe) && Pot->ShatterTools.Contains(EItemType::Mace) && Pot->ShatterTools.Contains(EItemType::DiamondSword)
			&& !Pot->ShatterTools.Contains(EItemType::Shears) && Pot->SoundGroup == EBlockSoundGroup::DecoratedPot
			&& Pot->CrackedSoundGroup == EBlockSoundGroup::DecoratedPotCracked && FMath::IsNearlyEqual(PotPixels, 14.f, 0.01f),
			FString::Printf(TEXT("posuda: stanja %d (8), polja %d (1), kopanje %.2f s (0), razbija je %d alata (krampa, mac, buzdovan; skare ne), obris %.1f piksela (14)"),
				Pot->GetNumStates(), Pot->ContainerSize, Pot->TimeToDestroy, Pot->ShatterTools.Num(), PotPixels));

		int32 Discs = 0;
		for (int32 Index = 0; Index < StaticEnum<EItemType>()->NumEnums() - 1; Index++)
		{
			const FItemDefinition* Def = Registry->GetItemDefinition((EItemType)StaticEnum<EItemType>()->GetValueByIndex(Index));
			Discs += Def && Def->JukeboxSong.IsValid() ? 1 : 0;
		}
		const FItemDefinition* Thirteen = Registry->GetItemDefinition(EItemType::MusicDisc13);
		Check(Discs == 21 && Thirteen && Thirteen->MaxStackSize == 1 && Thirteen->JukeboxSong.LengthInTicks() == 3560
			&& Thirteen->JukeboxSong.Description == TEXT("C418 - 13") && Thirteen->JukeboxSong.SoundEvent == FName(TEXT("music_disc.13")),
			FString::Printf(TEXT("ploce: %d (21); 13: hrpa %d (1), %d tickova (3560), opis \"%s\", zvuk %s"), Discs,
				Thirteen ? Thirteen->MaxStackSize : 0, Thirteen ? Thirteen->JukeboxSong.LengthInTicks() : 0,
				Thirteen ? *Thirteen->JukeboxSong.Description : TEXT(""), Thirteen ? *Thirteen->JukeboxSong.SoundEvent.ToString() : TEXT("")));

		const EItemType S = EItemType::StrippedOakLog, P = EItemType::OakPlanks, D = EItemType::Diamond, B = EItemType::Brick, N = EItemType::None;
		const FCraftingRecipe* ShelfRecipe = Recipes->FindMatchingRecipe({ S, S, S, N, N, N, S, S, S }, 3);
		const FCraftingRecipe* JukeboxRecipe = Recipes->FindMatchingRecipe({ P, P, P, P, D, P, P, P, P }, 3);
		const FCraftingRecipe* PotRecipe = Recipes->FindMatchingRecipe({ N, B, N, B, N, B, N, B, N }, 3);
		Check(ShelfRecipe && ShelfRecipe->Result.ItemType == EItemType::OakShelf && ShelfRecipe->Result.Count == 6
			&& JukeboxRecipe && JukeboxRecipe->Result.ItemType == EItemType::Jukebox && PotRecipe && PotRecipe->Result.ItemType == EItemType::DecoratedPot,
			FString::Printf(TEXT("recepti: oguljeno deblo -> %s x%d (OakShelf x6), daske i dijamant -> %s, cetiri cigle -> %s"),
				ShelfRecipe ? *ItemName(ShelfRecipe->Result.ItemType) : TEXT("nista"), ShelfRecipe ? ShelfRecipe->Result.Count : 0,
				JukeboxRecipe ? *ItemName(JukeboxRecipe->Result.ItemType) : TEXT("nista"), PotRecipe ? *ItemName(PotRecipe->Result.ItemType) : TEXT("nista")));
	}

	// SelectableSlotContainer.getHitSlot police na At za tocku pogotka u svijetu
	const auto ShelfHitSlot = [World, Shelf](const FIntVector& At, const FVector& HitLocation, const FVector& HitNormal)
	{
		const FShelfBlock& Behavior = static_cast<const FShelfBlock&>(Shelf->GetBehavior());
		return Behavior.GetHitSlot(At, World->GetBlockStateAt(At), (HitLocation - World->GetActorLocation()) / VoxelConstants::BlockSize, HitNormal);
	};

	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FVector North(0., -1., 0.);

	// 2. Polica: igrac koji gleda na sjever postavi policu licem na jug; polje po tocki pogotka na prednjoj stranici
	{
		const FIntVector Pos = Base;
		World->PlaceItemAt(Pos, EItemType::OakShelf, FIntVector(0, 0, 1), North);
		const FVector Center = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Front(0., 1., 0.);
		const auto Hit = [&Center, World](double LocalX, double LocalZ)
		{
			return Center + FVector((LocalX - 0.5) * VoxelConstants::BlockSize, 0.5 * VoxelConstants::BlockSize, (LocalZ - 0.5) * VoxelConstants::BlockSize);
		};
		const int32 Left = ShelfHitSlot(Pos, Hit(0.1, 0.5), Front);
		const int32 Middle = ShelfHitSlot(Pos, Hit(0.5, 0.9), Front);
		const int32 Right = ShelfHitSlot(Pos, Hit(0.9, 0.1), Front);
		const int32 Top = ShelfHitSlot(Pos, Center + FVector(0., 0., 0.5 * VoxelConstants::BlockSize), FVector(0., 0., 1.));
		Check(World->GetBlockTypeAt(Pos) == EBlockType::OakShelf && Property(Pos, TEXT("facing")) == TEXT("south") && Property(Pos, TEXT("powered")) == TEXT("false")
			&& Left == 0 && Middle == 1 && Right == 2 && Top == INDEX_NONE,
			FString::Printf(TEXT("postavljena gleda %s (south), struja %s; polja po pogotku x=0.1/0.5/0.9: %d/%d/%d (0/1/2), gornja stranica %d (-1)"),
				*Property(Pos, TEXT("facing")), *Property(Pos, TEXT("powered")), Left, Middle, Right, Top));

		// Polica na sjever: polje 0 je na istoku (SelectableSlotContainer: NORTH 1 - x)
		const FIntVector Other = Pos + FIntVector(3, 0, 0);
		World->PlaceItemAt(Other, EItemType::OakShelf, FIntVector(0, 0, 1), FVector(0., 1., 0.));
		const FVector OtherCenter = World->GridToWorld(Other.X, Other.Y, Other.Z);
		const int32 WestEnd = ShelfHitSlot(Other, OtherCenter + FVector(-0.4 * VoxelConstants::BlockSize, -0.5 * VoxelConstants::BlockSize, 0.), FVector(0., -1., 0.));
		const int32 WrongFace = ShelfHitSlot(Other, OtherCenter + FVector(0., 0.5 * VoxelConstants::BlockSize, 0.), FVector(0., 1., 0.));
		Check(Property(Other, TEXT("facing")) == TEXT("north") && WestEnd == 2 && WrongFace == INDEX_NONE,
			FString::Printf(TEXT("polica na sjever: zapadni kraj prednje stranice je polje %d (2), straznja stranica %d (-1)"), WestEnd, WrongFace));
		World->SetBlockType(Other.X, Other.Y, Other.Z, EBlockType::Air);

		// ShelfBlock.swapSingleItem: cijela hrpa ide na policu, a u ruku ono sto je bilo u polju
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 10);
		const bool bPlaced = World->UseItemOn(Pos, Hit(0.1, 0.5), Front, Held);
		const FName PlaceSound = World->LastEventSound;
		FContainerBlockEntity* Entity = CastBlockEntity<FContainerBlockEntity>(World->GetBlockEntity(Pos, false));
		Check(bPlaced && Held.IsEmpty() && Entity && SlotText(Entity->Slots[0]) == TEXT("Dirt x10") && PlaceSound == FName(TEXT("block.shelf.place_item")),
			FString::Printf(TEXT("zemlja x10 u polje 0: klik %s, u ruci %s, polje 0 %s, zvuk %s (place_item)"), bPlaced ? TEXT("da") : TEXT("ne"),
				*SlotText(Held), Entity ? *SlotText(Entity->Slots[0]) : TEXT("-"), *PlaceSound.ToString()));
		if (!Entity)
		{
			Finish();
			return 0.f;
		}

		Held = MakeSlot(EItemType::Torch, 3);
		World->UseItemOn(Pos, Hit(0.5, 0.5), Front, Held);
		Held = MakeSlot(EItemType::Stone, 5);
		const bool bSwapped = World->UseItemOn(Pos, Hit(0.5, 0.5), Front, Held);
		const FName SwapSound = World->LastEventSound;
		Check(bSwapped && SlotText(Held) == TEXT("Torch x3") && SlotText(Entity->Slots[1]) == TEXT("Stone x5") && SwapSound == FName(TEXT("block.shelf.single_swap")),
			FString::Printf(TEXT("kamen x5 na baklje x3 u polju 1: u ruci %s (Torch x3), polje %s (Stone x5), zvuk %s (single_swap)"),
				*SlotText(Held), *SlotText(Entity->Slots[1]), *SwapSound.ToString()));

		Held = FInventorySlot();
		const bool bTaken = World->UseItemOn(Pos, Hit(0.1, 0.5), Front, Held);
		const FName TakeSound = World->LastEventSound;
		FInventorySlot Empty;
		const int32 SoundsBefore = World->EventSoundsPlayed;
		const bool bNothing = World->UseItemOn(Pos, Hit(0.9, 0.5), Front, Empty);
		Check(bTaken && SlotText(Held) == TEXT("Dirt x10") && Entity->Slots[0].IsEmpty() && TakeSound == FName(TEXT("block.shelf.take_item"))
			&& !bNothing && World->EventSoundsPlayed == SoundsBefore,
			FString::Printf(TEXT("prazna ruka na polje 0: u ruci %s (Dirt x10), zvuk %s (take_item); prazna ruka na prazno polje: klik %s (ne)"),
				*SlotText(Held), *TakeSound.ToString(), bNothing ? TEXT("da") : TEXT("ne")));

		// ShelfRenderer: predmet u polju 1 je na sredini, 0.25 bloka prema straznjoj ploci; polje 0 na zapadu
		Held = MakeSlot(EItemType::Torch, 3);
		World->UseItemOn(Pos, Hit(0.1, 0.5), Front, Held);
		World->UpdateBlockEntityDisplays();
		AShelfItemsActor* Actor = World->BlockEntityRenderers->GetShelves().GetActor(Pos);
		FVector StoneCenter = FVector::ZeroVector, TorchCenter = FVector::ZeroVector;
		const bool bStone = Actor && Actor->GetSlotWorldCenter(1, StoneCenter);
		const bool bTorch = Actor && Actor->GetSlotWorldCenter(0, TorchCenter);
		const FVector StoneOffset = (StoneCenter - Center) / VoxelConstants::BlockSize;
		const FVector TorchOffset = (TorchCenter - Center) / VoxelConstants::BlockSize;
		Check(bStone && bTorch && Actor->GetSlotItem(2) == EItemType::None && StoneOffset.Equals(FVector(0., -0.25, 0.), 0.02)
			&& FMath::IsNearlyEqual(TorchOffset.X, -0.3125, 0.02) && FMath::IsNearlyEqual(TorchOffset.Y, -0.25, 0.02),
			FString::Printf(TEXT("prikaz: kamen u polju 1 na (%.3f, %.3f, %.3f) od sredine (0, -0.25, 0), baklja u polju 0 na (%.3f, %.3f) (-0.3125, -0.25), polje 2 prazno"),
				StoneOffset.X, StoneOffset.Y, StoneOffset.Z, TorchOffset.X, TorchOffset.Y));

		// Lom: polica ispusti sebe i sve iz polja (Containers.dropContents), prikaz nestane
		MarkDrops();
		World->DestroyBlockAt(Pos, true, EItemType::None, true);
		World->UpdateBlockEntityDisplays();
		const FString Dropped = DropsText(NewDrops());
		Check(Dropped == TEXT("Stone x5, Torch x3, OakShelf x1") && !World->BlockEntityRenderers->GetShelves().GetActor(Pos),
			FString::Printf(TEXT("lom police: ispalo %s (Stone x5, Torch x3, OakShelf x1), prikaz %s"), *Dropped,
				World->BlockEntityRenderers->GetShelves().GetActor(Pos) ? TEXT("ostao") : TEXT("nestao")));
	}

	// 3. Gramofon: ploca ulazi i svira (has_record, "Now Playing"), nota svakih 20 tickova, kraj nakon trajanja + 20 tickova
	{
		const FIntVector Pos = Base + FIntVector(0, 4, 0);
		World->PlaceItemAt(Pos, EItemType::Jukebox, FIntVector(0, 0, 1), North);
		const FVector Center = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Up(0., 0., 1.);
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 4);
		const bool bDirt = World->UseItemOn(Pos, Center, Up, Held);
		Held = MakeSlot(EItemType::MusicDisc13, 1);
		const int32 Started = World->JukeboxSongsStarted;
		const bool bInserted = World->UseItemOn(Pos, Center, Up, Held);
		FJukeboxBlockEntity* Entity = CastBlockEntity<FJukeboxBlockEntity>(World->GetBlockEntity(Pos, false));
		Check(!bDirt && bInserted && Held.IsEmpty() && Property(Pos, TEXT("has_record")) == TEXT("true") && Entity && Entity->bSongPlaying
			&& World->JukeboxSongsStarted == Started + 1 && World->NowPlayingText == TEXT("Now Playing: C418 - 13") && World->NowPlayingTicks == 60,
			FString::Printf(TEXT("zemlja: klik %s (ne); ploca 13: u ruci %s, has_record %s, svira %s, natpis \"%s\" %d tickova (60)"),
				bDirt ? TEXT("da") : TEXT("ne"), *SlotText(Held), *Property(Pos, TEXT("has_record")),
				Entity && Entity->bSongPlaying ? TEXT("da") : TEXT("ne"), *World->NowPlayingText, World->NowPlayingTicks));
		if (!Entity)
		{
			Finish();
			return 0.f;
		}

		// JukeboxSongPlayer.tick: nota u tickovima 0, 20, ... 3560 (179), 1.2 bloka iznad dna; 3580 tickova jos svira, 3581. stane
		World->Particles->GetParticles(NoteParticleKind).Reset();
		for (int32 Tick = 0; Tick < 3580; Tick++)
		{
			World->TickBlockEntities();
		}
		const bool bStillPlaying = Entity->bSongPlaying;
		const int32 Notes = World->Particles->GetParticles(NoteParticleKind).Num();
		const FBlockParticle FirstNote = Notes > 0 ? World->Particles->GetParticles(NoteParticleKind)[0] : FBlockParticle();
		World->TickBlockEntities();
		Check(bStillPlaying && !Entity->bSongPlaying && Notes == 179 && Property(Pos, TEXT("has_record")) == TEXT("true")
			&& FMath::IsNearlyEqual(FirstNote.Position.Z, Pos.Z + 0.7, 0.01) && FirstNote.Lifetime == 6 && FMath::IsNearlyEqual(FirstNote.Friction, 0.66f),
			FString::Printf(TEXT("nakon 3580 tickova svira %s, nakon 3581 %s; nota %d (179), prva %.2f iznad sredine (0.70), traje %d (6); ploca ostaje (has_record %s)"),
				bStillPlaying ? TEXT("da") : TEXT("ne"), Entity->bSongPlaying ? TEXT("da") : TEXT("ne"), Notes, FirstNote.Position.Z - Pos.Z,
				FirstNote.Lifetime, *Property(Pos, TEXT("has_record"))));
		World->Particles->GetParticles(NoteParticleKind).Reset();

		// useWithoutItem: klik s plocom unutra je izbaci iznad bloka, i kad igrac drzi drugu plocu
		Held = MakeSlot(EItemType::MusicDiscCat, 1);
		MarkDrops();
		const bool bPopped = World->UseItemOn(Pos, Center, Up, Held);
		TArray<AItemDrop*> Popped = NewDrops();
		const float PopHeight = Popped.Num() == 1 ? (Popped[0]->GetActorLocation().Z - Center.Z) / VoxelConstants::BlockSize : -1.f;
		Check(bPopped && SlotText(Held) == TEXT("MusicDiscCat x1") && Popped.Num() == 1 && Popped[0]->ItemType == EItemType::MusicDisc13
			&& PopHeight > 0.45f && Property(Pos, TEXT("has_record")) == TEXT("false") && Entity->Slots[0].IsEmpty(),
			FString::Printf(TEXT("klik s plocom unutra: izbaceno %s, %.2f bloka iznad sredine (0.51), u ruci ostaje %s, has_record %s (false)"),
				*DropsText(Popped), PopHeight, *SlotText(Held), *Property(Pos, TEXT("has_record"))));

		// Lom gramofona koji svira: ploca iskoci (popOutTheItem), gramofon ispadne po tablici
		World->UseItemOn(Pos, Center, Up, Held);
		MarkDrops();
		World->DestroyBlockAt(Pos, true, EItemType::None, true);
		const FString Dropped = DropsText(NewDrops());
		Check(Dropped == TEXT("Jukebox x1, MusicDiscCat x1") && !World->JukeboxAudio.Contains(Pos),
			FString::Printf(TEXT("lom gramofona koji svira: ispalo %s (Jukebox x1, MusicDiscCat x1), zvuk %s"), *Dropped,
				World->JukeboxAudio.Contains(Pos) ? TEXT("svira") : TEXT("ugasen")));
	}

	// 4. Ukrasna posuda: hrpa ulazi komad po komad (zvuk visi s punocom, oblak prasine, ljuljanje), druga hrpa ne ulazi
	{
		const FIntVector Pos = Base + FIntVector(0, 8, 0);
		World->PlaceItemAt(Pos, EItemType::DecoratedPot, FIntVector(0, 0, 1), North);
		const FVector Center = World->GridToWorld(Pos.X, Pos.Y, Pos.Z);
		const FVector Side(0., 1., 0.);
		FInventorySlot Held = MakeSlot(EItemType::Dirt, 64);
		const int32 DustBefore = World->Particles->GetParticles(SmokeParticleKind).Num();
		const bool bFirst = World->UseItemOn(Pos, Center, Side, Held);
		FDecoratedPotBlockEntity* Entity = CastBlockEntity<FDecoratedPotBlockEntity>(World->GetBlockEntity(Pos, false));
		const int32 Dust = World->Particles->GetParticles(SmokeParticleKind).Num() - DustBefore;
		const FBlockParticle Plume = Dust > 0 ? World->Particles->GetParticles(SmokeParticleKind).Last() : FBlockParticle();
		Check(Property(Pos, TEXT("facing")) == TEXT("north") && bFirst && SlotText(Held) == TEXT("Dirt x63") && Entity && SlotText(Entity->Slots[0]) == TEXT("Dirt x1")
			&& World->LastEventSound == FName(TEXT("block.decorated_pot.insert")) && FMath::IsNearlyEqual(World->LastEventSoundPitch, 0.7f + 0.5f / 64.f, 0.0001f)
			&& Dust == 7 && FMath::IsNearlyEqual(Plume.Position.Z, Pos.Z + 0.7, 0.01) && !Plume.bCollides && Plume.Lifetime >= 7 && Plume.Lifetime <= 35
			&& Entity->WobbleStyle == 0,
			FString::Printf(TEXT("gleda %s (north); zemlja: u ruci %s, u posudi %s, zvuk %s visine %.4f (0.7078), oblaka %d (7) na %.2f (0.70) bez sudara, traje %d (7-35), ljuljanje %d (0)"),
				*Property(Pos, TEXT("facing")), *SlotText(Held), Entity ? *SlotText(Entity->Slots[0]) : TEXT("-"), *World->LastEventSound.ToString(),
				World->LastEventSoundPitch, Dust, Plume.Position.Z - Pos.Z, Plume.Lifetime, Entity ? Entity->WobbleStyle : -1));
		if (!Entity)
		{
			Finish();
			return 0.f;
		}

		// DecoratedPotRenderer: POSITIVE se nagne (oko x i z), nakon 7 tickova posuda je opet uspravna
		const auto VisualTransform = [World, &Pos]()
		{
			if (const ABlock* Actor = World->Blocks.FindRef(Pos))
			{
				return Actor->GetActorTransform();
			}
			FTransform Result;
			if (FChunkRenderData* Chunk = World->Renderer->FindChunkData(GridToChunk(Pos)))
			{
				for (TPair<FBlockVisualKey, FChunkInstanceSet>& Pair : Chunk->InstanceSets)
				{
					if (const int32* Index = Pair.Value.GridToInstance.Find(Pos))
					{
						Pair.Value.Component->GetInstanceTransform(*Index, Result, /*bWorldSpace=*/true);
					}
				}
			}
			return Result;
		};
		const FTransform Upright = World->GetBlockInstanceTransform(Pos, EBlockType::DecoratedPot, World->GetBlockStateAt(Pos));
		World->UpdateBlockEntityDisplays();
		World->BlockEntityRenderers->GetPots().Animate(0.75f);
		const float Tilted = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		for (int32 Tick = 0; Tick < 8; Tick++)
		{
			World->GetClock()->StepServerTick();
		}
		World->BlockEntityRenderers->GetPots().Animate(0.f);
		const float After = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		Check(Tilted > 0.3f && Tilted < 3.f && After < 0.001f && !World->BlockEntityRenderers->GetPots().IsWobbling(Pos),
			FString::Printf(TEXT("ljuljanje POSITIVE u 0.75 ticka: nagib %.2f stupnja (0.3-3), nakon 8 tickova %.3f (0)"), Tilted, After));

		// Druga vrsta i prazna ruka: useWithoutItem, zvuk neuspjeha i ljuljanje NEGATIVE (oko okomite osi)
		FInventorySlot Stone = MakeSlot(EItemType::Stone, 5);
		const bool bStone = World->UseItemOn(Pos, Center, Side, Stone);
		const FName FailSound = World->LastEventSound;
		const int32 Style = Entity->WobbleStyle;
		World->UpdateBlockEntityDisplays();
		World->BlockEntityRenderers->GetPots().Animate(0.5f);
		const float Twisted = FMath::RadiansToDegrees(VisualTransform().GetRotation().AngularDistance(Upright.GetRotation()));
		FInventorySlot Hand;
		const bool bHand = World->UseItemOn(Pos, Center, Side, Hand);
		Check(bStone && SlotText(Stone) == TEXT("Stone x5") && SlotText(Entity->Slots[0]) == TEXT("Dirt x1") && FailSound == FName(TEXT("block.decorated_pot.insert_fail"))
			&& Style == 1 && Twisted > 1.f && Twisted < 8.f && bHand && World->LastEventSound == FName(TEXT("block.decorated_pot.insert_fail")),
			FString::Printf(TEXT("kamen: u ruci %s (Stone x5), zvuk %s, ljuljanje %d (1), zakret %.2f stupnja (1-8); prazna ruka: klik %s, zvuk %s"),
				*SlotText(Stone), *FailSound.ToString(), Style, Twisted, bHand ? TEXT("da") : TEXT("ne"), *World->LastEventSound.ToString()));

		// Do pune hrpe: 64. komad ulazi (visina tona 1.2), 65. ne
		for (int32 Index = 0; Index < 63; Index++)
		{
			World->UseItemOn(Pos, Center, Side, Held);
		}
		const float FullPitch = World->LastEventSoundPitch;
		const FString Full = SlotText(Entity->Slots[0]);
		FInventorySlot More = MakeSlot(EItemType::Dirt, 3);
		World->UseItemOn(Pos, Center, Side, More);
		Check(Full == TEXT("Dirt x64") && Held.IsEmpty() && SlotText(More) == TEXT("Dirt x3") && FMath::IsNearlyEqual(FullPitch, 1.2f, 0.0001f)
			&& World->LastEventSound == FName(TEXT("block.decorated_pot.insert_fail")),
			FString::Printf(TEXT("puna posuda: %s (Dirt x64), zadnja visina %.3f (1.2), jos zemlje ostaje u ruci: %s"), *Full, FullPitch, *SlotText(More)));

		// Lom rukom: posuda ispadne cijela i s njom sadrzaj
		MarkDrops();
		World->DestroyBlockAt(Pos, true, EItemType::None, true);
		const FString ByHand = DropsText(NewDrops());
		Check(ByHand == TEXT("Dirt x64, DecoratedPot x1"),
			FString::Printf(TEXT("lom rukom: ispalo %s (Dirt x64, DecoratedPot x1)"), *ByHand));

		// Lom krampom (playerWillDestroy): cracked, zvuk DecoratedPotCracked, krhotine = cetiri cigle; skare je ne razbiju
		World->PlaceItemAt(Pos, EItemType::DecoratedPot, FIntVector(0, 0, 1), North);
		Held = MakeSlot(EItemType::Torch, 2);
		World->UseItemOn(Pos, Center, Side, Held);
		World->ShatterDecoratedPot(Pos, EItemType::Shears);
		const FString AfterShears = Property(Pos, TEXT("cracked"));
		World->ShatterDecoratedPot(Pos, EItemType::WoodenPickaxe);
		const FString AfterPickaxe = Property(Pos, TEXT("cracked"));
		const EBlockSoundGroup Group = World->GetStateSoundGroup(Pos, EBlockType::DecoratedPot);
		MarkDrops();
		World->DestroyBlockAt(Pos, true, EItemType::WoodenPickaxe, true);
		const FString Shattered = DropsText(NewDrops());
		Check(AfterShears == TEXT("false") && AfterPickaxe == TEXT("true") && Group == EBlockSoundGroup::DecoratedPotCracked
			&& Shattered == TEXT("Torch x1, Brick x4"),
			FString::Printf(TEXT("skare: cracked %s (false), krampa: %s (true), zvuk %s; ispalo %s (Torch x1, Brick x4)"), *AfterShears, *AfterPickaxe,
				*StaticEnum<EBlockSoundGroup>()->GetNameStringByValue((int64)Group), *Shattered));
	}

	MarkDrops();
	Finish();
	return 0.f;
}

#endif
