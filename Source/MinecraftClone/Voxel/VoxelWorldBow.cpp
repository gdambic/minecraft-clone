// Luk i strijele, kositar i bronca (Docs/PLAN_Bow.md). Luk je UBowComponent na liku, strijela AArrowProjectile;
// ovdje je voxel.bowtest. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "ArrowProjectile.h"
#include "BlockRegistry.h"
#include "BowComponent.h"
#include "CraftingRecipeRegistry.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

/**
 * voxel.bowtest - provjeri luk, strijelu, kositar i broncu ([BOW] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelBowTestCmd(
	TEXT("voxel.bowtest"),
	TEXT("Provjeri luk i strijele (napinjanje, jacina, let, pogodak bloka i stvorenja, pokupljanje) te kositar i broncu."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunBowTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunBowTest()
{
	// Pricekaj da igrac stane na tlo i da se chunkovi oko njega izgrade
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &AVoxelWorld::StartBowTest), 4.0f, false);
	return 4.0f + 4.0f;
}

void AVoxelWorld::StartBowTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	UBowComponent* Bow = Player ? Player->GetBowComponent() : nullptr;
	UInventoryComponent* Inventory = Player ? Player->GetInventoryComponent() : nullptr;
	const TSubclassOf<ACreatureBase> ZombieCreature = GetCreatureClass(TEXT("zombie"));
	if (!Player || !Registry || !Recipes || !Bow || !Inventory || !ZombieCreature)
	{
		UE_LOG(LogVoxelPlayer, Warning, TEXT("[BOW] test: nema igraca, registryja, recepata, luka, inventara ili zombija"));
		UE_LOG(LogVoxelPlayer, Log, TEXT("[BOW] test GOTOVO: neuspjelih provjera 1 -> FAIL"));
		return;
	}

	struct FResult
	{
		int32 Failures = 0;
	};
	TSharedRef<FResult> R = MakeShared<FResult>();
	const auto Check = [R](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelPlayer, Log, TEXT("[BOW] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		R->Failures += bOk ? 0 : 1;
	};
	const auto Name = [](EItemType Item) { return StaticEnum<EItemType>()->GetNameStringByValue((int64)Item); };
	for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	// 1. Podaci: tri luka (brzina hica 3, 3.5, 4; hrpa 1), strijela (osnovna steta 2), pero, kositar i bronca, rude
	const EItemType Bows[3] = { EItemType::TinBow, EItemType::BronzeBow, EItemType::GoldenBow };
	const float Powers[3] = { 3.f, 3.5f, 4.f };
	{
		TArray<FString> Wrong;
		for (int32 i = 0; i < 3; i++)
		{
			const FItemDefinition* Def = Registry->GetItemDefinition(Bows[i]);
			if (!Def || Def->BowPower != Powers[i] || Def->MaxStackSize != 1 || !Def->bShowcase)
			{
				Wrong.Add(Name(Bows[i]));
			}
		}
		const FItemDefinition* Arrow = Registry->GetItemDefinition(EItemType::Arrow);
		if (!Arrow || Arrow->ArrowDamage != 2.f || Arrow->ProjectileTexture != TEXT("Arrow"))
		{
			Wrong.Add(TEXT("Arrow"));
		}
		for (const EItemType Item : { EItemType::Feather, EItemType::RawTin, EItemType::TinIngot, EItemType::BronzeIngot })
		{
			if (!Registry->GetItemDefinition(Item))
			{
				Wrong.Add(Name(Item));
			}
		}
		for (const EBlockType Ore : { EBlockType::TinOre, EBlockType::DeepslateTinOre })
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(Ore);
			if (!Def || !Def->bRequiresTool || Def->RequiredToolTier != EToolTier::Stone || Def->DropItemType != EItemType::RawTin)
			{
				Wrong.Add(StaticEnum<EBlockType>()->GetNameStringByValue((int64)Ore));
			}
		}
		float Volume = 0.f;
		float Pitch = 0.f;
		if (!Registry->GetEventSound(TEXT("entity.arrow.shoot"), Volume, Pitch) || !Registry->GetEventSound(TEXT("entity.arrow.hit"), Volume, Pitch))
		{
			Wrong.Add(TEXT("zvukovi entity.arrow.shoot/hit (Import Block Sounds)"));
		}
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: lukovi 3/3.5/4, strijela 2, pero, kositar, bronca, rude, zvukovi; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti: lukovi (Minecraftov uzorak s polugama), strijela iz jara, bronca, taljenje sirovog kositra; plijen rude
	{
		const EItemType N = EItemType::None, S = EItemType::String;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const auto BowGrid = [N, S](EItemType I) { return TArray<EItemType>{ N, I, S, I, N, S, N, I, S }; };
		const FString TinBow = Made(BowGrid(EItemType::TinIngot), 3);
		const FString BronzeBow = Made(BowGrid(EItemType::BronzeIngot), 3);
		const FString GoldenBow = Made(BowGrid(EItemType::GoldIngot), 3);
		const FString Arrow = Made({ EItemType::Flint, N, N, EItemType::Stick, N, N, EItemType::Feather, N, N }, 3);
		const FString Bronze = Made({ EItemType::CopperIngot, EItemType::CopperIngot, EItemType::TinIngot, EItemType::CopperIngot }, 2);
		Check(TinBow == TEXT("TinBow x1") && BronzeBow == TEXT("BronzeBow x1") && GoldenBow == TEXT("GoldenBow x1")
			&& Arrow == TEXT("Arrow x4") && Bronze == TEXT("BronzeIngot x4"),
			FString::Printf(TEXT("recepti: %s, %s, %s (lukovi x1), strijela %s (Arrow x4), bronca %s (BronzeIngot x4)"),
				*TinBow, *BronzeBow, *GoldenBow, *Arrow, *Bronze));

		const FSmeltingRecipe* Smelt = Recipes->FindSmeltingRecipe(EItemType::RawTin, ECookingRecipeType::Smelting);
		const FSmeltingRecipe* Blast = Recipes->FindSmeltingRecipe(EItemType::RawTin, ECookingRecipeType::Blasting);
		Check(Smelt && Smelt->Result.ItemType == EItemType::TinIngot && Smelt->CookingTime == 200
			&& Blast && Blast->Result.ItemType == EItemType::TinIngot && Blast->CookingTime == 100,
			TEXT("taljenje: sirovi kositar u kositrenu polugu (pec 200 tickova, visoka pec 100)"));

		TArray<FLootDrop> Drops;
		GetBlockDrops(EBlockType::TinOre, 0, EItemType::StonePickaxe, Drops);
		Check(Drops.Num() == 1 && Drops[0].Item == EItemType::RawTin && Drops[0].Count == 1,
			FString::Printf(TEXT("plijen kositrene rude kamenom krampom: %d stavki (1 sirovi kositar)"), Drops.Num()));
	}

	// 3. Jacina iz tickova (BowItem.getPowerForTime) i steta iz brzine
	{
		const float P1 = UBowComponent::GetPowerForTime(1);
		const float P2 = UBowComponent::GetPowerForTime(2);
		const float P3 = UBowComponent::GetPowerForTime(3);
		const float P10 = UBowComponent::GetPowerForTime(10);
		const float P20 = UBowComponent::GetPowerForTime(20);
		const float P40 = UBowComponent::GetPowerForTime(40);
		Check(FMath::IsNearlyEqual(P1, 0.034167f, 1e-5f) && P2 < 0.1f && FMath::IsNearlyEqual(P3, 0.1075f, 1e-5f) && FMath::IsNearlyEqual(P10, 0.416667f, 1e-5f)
			&& P20 == 1.f && P40 == 1.f,
			FString::Printf(TEXT("jacina: 1 tick %.4f, 2 %.4f, 3 %.4f, 10 %.4f, 20 %.3f, 40 %.3f (0.0342, ispod 0.1, 0.1075, 0.4167, 1, 1)"),
				P1, P2, P3, P10, P20, P40));
		Check(AArrowProjectile::BaseHitDamage(3.0, 2.0) == 6 && AArrowProjectile::BaseHitDamage(3.5, 2.0) == 7
			&& AArrowProjectile::BaseHitDamage(4.0, 2.0) == 8 && AArrowProjectile::BaseHitDamage(1.01, 2.0) == 3,
			TEXT("steta: brzina 3, 3.5, 4 i 1.01 daju 6, 7, 8 i 3 (ceil(brzina * 2))"));
	}

	// 4. Luk u ruci: bez strijele se ne napinje; kratki hitac se ne ispali; pun luk svakog materijala
	for (int32 Index = 0; Index < UInventoryComponent::HotbarStartIndex + UInventoryComponent::HotbarSize; Index++)
	{
		Inventory->SetSlot(Index, EItemType::None, 0);
	}
	const int32 HandSlot = UInventoryComponent::HotbarStartIndex + Player->SelectedItemIndex;
	const int32 HotbarArrows = UInventoryComponent::HotbarStartIndex + (Player->SelectedItemIndex + 4) % UInventoryComponent::HotbarSize;
	Inventory->SetSlot(HandSlot, EItemType::TinBow, 1);
	if (UCharacterMovementComponent* Move = Player->GetCharacterMovement())
	{
		Move->Velocity = FVector::ZeroVector;
	}
	Bow->bInaccuracy = false;
	{
		const bool bStarted = Bow->StartUsing(EItemType::TinBow);
		Check(!bStarted && !Bow->IsUsing(), TEXT("bez strijele luk se ne napinje"));
	}
	Inventory->SetSlot(0, EItemType::Arrow, 5);
	Inventory->SetSlot(HotbarArrows, EItemType::Arrow, 3);
	{
		Player->SetUseInputForTest(true);
		const bool bStarted = Bow->IsUsing();
		Bow->TickBow(0.05f, EItemType::TinBow);
		Bow->TickBow(0.05f, EItemType::TinBow);
		const float Move = Bow->GetMoveInputMultiplier();
		const int32 Before = Inventory->GetItemCount(EItemType::Arrow);
		AArrowProjectile* Arrow = Bow->ReleaseUsing();
		Check(bStarted && Move == 0.2f && !Arrow && Inventory->GetItemCount(EItemType::Arrow) == Before && !Bow->IsUsing(),
			FString::Printf(TEXT("desni klik napinje (kretanje x%.1f); pusten nakon 2 ticka ne puca i ne trosi strijelu (%d -> %d)"),
				Move, Before, Inventory->GetItemCount(EItemType::Arrow)));
	}
	for (int32 i = 0; i < 3; i++)
	{
		Inventory->SetSlot(HandSlot, Bows[i], 1);
		Bow->StartUsing(Bows[i]);
		float Fov = 1.f;
		for (int32 Tick = 0; Tick < 20; Tick++)
		{
			if (Tick == 10)
			{
				Fov = Bow->GetFieldOfViewModifier();
			}
			Bow->TickBow(0.05f, Bows[i]);
		}
		const float FullFov = Bow->GetFieldOfViewModifier();
		const int32 HotbarBefore = Inventory->GetSlot(HotbarArrows).Quantity;
		AArrowProjectile* Arrow = Bow->ReleaseUsing();
		const double Speed = Bow->LastShotVelocity.Size();
		Check(Arrow && Bow->LastShotPower == 1.f && FMath::IsNearlyEqual(Speed, (double)Powers[i], 1e-3) && Arrow->bCrit
			&& FMath::IsNearlyEqual(Fov, 1.f - 0.25f * 0.15f, 1e-4f) && FMath::IsNearlyEqual(FullFov, 0.85f, 1e-4f)
			&& Inventory->GetSlot(HotbarArrows).Quantity == HotbarBefore - 1,
			FString::Printf(TEXT("%s: 20 tickova, jacina %.3f, brzina %.4f (%.1f), kriticna %s, vidno polje x%.4f nakon 10 tickova (0.9625) i x%.2f (0.85), strijela iz trake %d -> %d"),
				*Name(Bows[i]), Bow->LastShotPower, Speed, Powers[i], Arrow && Arrow->bCrit ? TEXT("da") : TEXT("ne"), Fov, FullFov,
				HotbarBefore, Inventory->GetSlot(HotbarArrows).Quantity));
		if (Arrow)
		{
			Arrow->Destroy();
		}
	}
	{
		// Promjena predmeta u ruci prekida napinjanje bez hica
		Bow->StartUsing(EItemType::GoldenBow);
		Bow->TickBow(0.05f, EItemType::Stick);
		Check(!Bow->IsUsing(), TEXT("drugi predmet u ruci prekida napinjanje"));
	}
	Bow->bInaccuracy = true;

	// Poligon visoko iznad igraca, za strijele koje se racunaju tick po tick (bez Ticka actora)
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base = PlayerGrid + FIntVector(0, 0, 40);
	const auto Launch = [this, Player](const FVector& Position, const FVector& Velocity, bool bCrit = false)
	{
		AArrowProjectile* Arrow = AArrowProjectile::Launch(this, Player, EItemType::Arrow, Position, Velocity, bCrit);
		if (Arrow)
		{
			Arrow->SetActorTickEnabled(false);
		}
		return Arrow;
	};

	// 5. Let: gravitacija 0.05 i otpor 0.99 po ticku (AbstractArrow.tick)
	{
		const FVector Start = FVector(Base) + FVector(0.0, 0.0, 0.3);
		AArrowProjectile* Arrow = Launch(Start, FVector(1.0, 0.0, 0.0));
		FVector Position = Start;
		FVector Velocity(1.0, 0.0, 0.0);
		for (int32 Tick = 0; Tick < 10; Tick++)
		{
			Position += Velocity;
			Velocity *= 0.99;
			Velocity.Z -= 0.05;
			Arrow->SimulateTick();
		}
		Check(Arrow->Position.Equals(Position, 1e-6) && Arrow->Velocity.Equals(Velocity, 1e-6) && !Arrow->bInGround,
			FString::Printf(TEXT("let 10 tickova: polozaj (%.4f, %.4f), ocekivano (%.4f, %.4f)"),
				Arrow->Position.X - Start.X, Arrow->Position.Z - Start.Z, Position.X - Start.X, Position.Z - Start.Z));
		Arrow->Destroy();
	}

	// 6. Pogodak bloka: zabije se 0.05 ispred stranice, brzina 0, tresenje 7, zvuk; stoji; padne kad blok nestane
	{
		const FIntVector Wall = Base + FIntVector(5, 2, 0);
		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Stone);
		const FVector Start = FVector(Base + FIntVector(0, 2, 0));
		const int32 SoundsBefore = EventSoundsPlayed;
		AArrowProjectile* Arrow = Launch(Start, FVector(3.0, 0.0, 0.0));
		Arrow->SimulateTick();
		Arrow->SimulateTick();
		const bool bStuck = Arrow->bInGround && Arrow->ShakeTime == AArrowProjectile::ShakeTicks && Arrow->Velocity.IsZero()
			&& FMath::IsNearlyEqual(Arrow->Position.X, Wall.X - 0.5 - 0.05, 1e-6);
		const bool bSound = EventSoundsPlayed == SoundsBefore + 1 && LastEventSound == FName(TEXT("entity.arrow.hit"));
		const FVector StuckAt = Arrow->Position;
		for (int32 Tick = 0; Tick < 20; Tick++)
		{
			Arrow->SimulateTick();
		}
		const bool bStays = Arrow->Position == StuckAt && Arrow->bInGround && Arrow->ShakeTime == 0;
		Check(bStuck && bSound && bStays, FString::Printf(TEXT("pogodak bloka: x %.3f (%.3f), tresenje 7, zvuk %s, stoji 20 tickova %s"),
			StuckAt.X, Wall.X - 0.55, bSound ? TEXT("da") : TEXT("ne"), bStays ? TEXT("da") : TEXT("ne")));

		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Air);
		Arrow->SimulateTick();
		const bool bFalling = !Arrow->bInGround;
		for (int32 Tick = 0; Tick < 5; Tick++)
		{
			Arrow->SimulateTick();
		}
		Check(bFalling && Arrow->Position.Z < StuckAt.Z - 0.2, FString::Printf(TEXT("blok nestao: strijela pada (%s), za 6 tickova %.3f bloka nize"),
			bFalling ? TEXT("da") : TEXT("ne"), StuckAt.Z - Arrow->Position.Z));
		Arrow->Destroy();
	}

	// 7. Zabijena strijela nestane nakon 1200 tickova
	{
		const FIntVector Wall = Base + FIntVector(5, 4, 0);
		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Stone);
		AArrowProjectile* Arrow = Launch(FVector(Base + FIntVector(0, 4, 0)), FVector(3.0, 0.0, 0.0));
		Arrow->SimulateTick();
		Arrow->SimulateTick();
		int32 Ticks = 0;
		while (IsValid(Arrow) && !Arrow->IsActorBeingDestroyed() && Ticks < 1300)
		{
			Arrow->SimulateTick();
			Ticks++;
		}
		Check(Ticks == AArrowProjectile::DespawnTicks, FString::Printf(TEXT("zabijena strijela nestaje nakon %d tickova (1200)"), Ticks));
		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Air);
	}

	// 8. Voda: brzina * 0.6 prije pomaka, bez otpora zraka
	{
		FIntPoint Sea;
		if (FindNearestSeaColumn(FIntPoint(PlayerGrid.X, PlayerGrid.Y), 8, Sea))
		{
			const FVector Start(Sea.X, Sea.Y, SeaLevel - 3.0);
			AArrowProjectile* Arrow = Launch(Start, FVector(1.0, 0.0, 0.0));
			Arrow->SimulateTick();
			const FVector Expected(0.6, 0.0, -0.05);
			Check(Arrow->Velocity.Equals(Expected, 1e-6) && FMath::IsNearlyEqual(Arrow->Position.X - Start.X, 0.6, 1e-6),
				FString::Printf(TEXT("u moru (%d, %d): brzina nakon ticka (%.3f, %.3f), ocekivano (0.600, -0.050), pomak %.3f (0.6)"),
					Sea.X, Sea.Y, Arrow->Velocity.X, Arrow->Velocity.Z, Arrow->Position.X - Start.X));
			Arrow->Destroy();
		}
		else
		{
			Check(false, TEXT("u moru: nema mora dubljeg od 8 blokova"));
		}
	}

	// 9. Stvorenje: steta iz brzine u trenutku pogotka, odbacaj, nepovredivo stvorenje odbije strijelu
	{
		const FIntVector Floor = Base + FIntVector(0, 8, -1);
		for (int32 X = -2; X <= 8; X++)
		{
			for (int32 Y = -1; Y <= 1; Y++)
			{
				SetBlockType(Floor.X + X, Floor.Y + Y, Floor.Z, EBlockType::Stone);
			}
		}
		ACreatureBase* Zombie = SpawnCreatureAtFeet(ZombieCreature, FVector(Floor.X + 6, Floor.Y, Floor.Z + 0.5), 90.f);
		if (Zombie)
		{
			const FBox Box = GetCharacterBox(Zombie);
			const FVector Center = Box.GetCenter();
			const float HealthBefore = Zombie->CurrentHealth;
			AArrowProjectile* Arrow = Launch(Center - FVector(4.0, 0.0, 0.0), FVector(3.0, 0.0, 0.0));
			int32 Ticks = 0;
			FVector VelocityAtHit = FVector::ZeroVector;
			while (IsValid(Arrow) && !Arrow->IsActorBeingDestroyed() && Ticks < 5)
			{
				VelocityAtHit = Arrow->Velocity;
				Arrow->SimulateTick();
				Ticks++;
			}
			// Brzina u trenutku pogotka: u ticku pogotka otpor 0.99 i gravitacija jos nisu primijenjeni
			const int32 Expected = AArrowProjectile::BaseHitDamage(VelocityAtHit.Size(), 2.0);
			const bool bGone = !IsValid(Arrow) || Arrow->IsActorBeingDestroyed();
			const int32 Damage = AArrowProjectile::LastDamageDealt;
			Check(bGone && Damage == Expected && FMath::IsNearlyEqual(HealthBefore - Zombie->CurrentHealth, (float)Expected),
				FString::Printf(TEXT("zombi pogoden u ticku %d brzinom %.4f: steta %d (%d), zdravlje %.0f -> %.0f, strijela nestala %s"),
					Ticks, VelocityAtHit.Size(), Damage, Expected, HealthBefore, Zombie->CurrentHealth, bGone ? TEXT("da") : TEXT("ne")));

			AArrowProjectile* Second = Launch(Center - FVector(4.0, 0.0, 0.0), FVector(3.0, 0.0, 0.0));
			const FBox Box2 = GetCharacterBox(Zombie);
			Second->Position = Box2.GetCenter() - FVector(1.0, 0.0, 0.0);
			Second->SimulateTick();
			const bool bDeflected = IsValid(Second) && !Second->IsActorBeingDestroyed() && !Second->bLastHitHurt && Second->Velocity.X < 0.0
				&& FMath::IsNearlyEqual(Second->Velocity.X, -0.3 * 0.99, 1e-6);
			Check(bDeflected && FMath::IsNearlyEqual(HealthBefore - Zombie->CurrentHealth, (float)Expected),
				FString::Printf(TEXT("drugi pogodak unutar pola sekunde: strijela odbijena brzinom x %.4f (-0.2970), zdravlje se ne mijenja (%.0f)"),
					IsValid(Second) ? Second->Velocity.X : 0.0, Zombie->CurrentHealth));
			if (IsValid(Second))
			{
				Second->Destroy();
			}
			Zombie->Destroy();
		}
		else
		{
			Check(false, TEXT("stvorenje: zombi nije stvoren"));
		}
		for (int32 X = -2; X <= 8; X++)
		{
			for (int32 Y = -1; Y <= 1; Y++)
			{
				SetBlockType(Floor.X + X, Floor.Y + Y, Floor.Z, EBlockType::Air);
			}
		}
	}

	// 10. Pokupljanje: strijela zabijena kraj igraca, pokupi se kad se prestane tresti (7 tickova)
	{
		const FVector Feet = Player->GetActorLocation();
		const FIntVector Cell = WorldToGrid(Feet);
		Player->SetActorLocation(FVector(GridToWorld(Cell.X, Cell.Y, 0).X, GridToWorld(Cell.X, Cell.Y, 0).Y, Feet.Z));
		const FBox PlayerBox = GetCharacterBox(Player);
		const FVector Center = PlayerBox.GetCenter();
		const FIntVector Wall(Cell.X + 2, Cell.Y, FMath::FloorToInt(Center.Z + 0.5));
		const EBlockType WallBefore = GetBlockTypeAt(Wall);
		SetBlockType(Wall.X, Wall.Y, Wall.Z, EBlockType::Stone);
		const int32 CountBefore = Inventory->GetItemCount(EItemType::Arrow);
		const int32 PickedBefore = AArrowProjectile::PickedUpCount;
		AArrowProjectile* Arrow = Launch(FVector(Center.X, Center.Y, Center.Z), FVector(1.0, 0.0, 0.0));
		int32 Ticks = 0;
		int32 StuckTick = -1;
		while (IsValid(Arrow) && !Arrow->IsActorBeingDestroyed() && Ticks < 20)
		{
			Arrow->SimulateTick();
			Ticks++;
			if (StuckTick < 0 && Arrow->bInGround)
			{
				StuckTick = Ticks;
			}
		}
		const bool bPicked = AArrowProjectile::PickedUpCount == PickedBefore + 1 && Inventory->GetItemCount(EItemType::Arrow) == CountBefore + 1;
		Check(bPicked && StuckTick > 0 && Ticks - StuckTick == AArrowProjectile::ShakeTicks,
			FString::Printf(TEXT("pokupljanje: zabijena u ticku %d, pokupljena u ticku %d (7 kasnije), strijela u inventaru %d -> %d"),
				StuckTick, Ticks, CountBefore, Inventory->GetItemCount(EItemType::Arrow)));
		if (IsValid(Arrow))
		{
			Arrow->Destroy();
		}
		SetBlockType(Wall.X, Wall.Y, Wall.Z, WallBefore);
	}

	// 11. Pravi hitac iz ruke prema tlu, s Tickom actora: strijela se zabije u teren
	Inventory->SetSlot(HandSlot, EItemType::TinBow, 1);
	if (APlayerController* Controller = Cast<APlayerController>(Player->GetController()))
	{
		Controller->SetControlRotation(FRotator(-35.f, 0.f, 0.f));
	}
	Bow->StartUsing(EItemType::TinBow);
	for (int32 Tick = 0; Tick < 20; Tick++)
	{
		Bow->TickBow(0.05f, EItemType::TinBow);
	}
	TWeakObjectPtr<AArrowProjectile> Live = Bow->ReleaseUsing();
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateLambda([R, Check, Live]()
		{
			const bool bStuck = Live.IsValid() && Live->bInGround;
			Check(bStuck, FString::Printf(TEXT("hitac iz ruke prema tlu: nakon 2 s zabijena u teren %s (%d tickova)"),
				bStuck ? TEXT("da") : TEXT("ne"), Live.IsValid() ? Live->TicksAlive : -1));
			UE_LOG(LogVoxelPlayer, Log, TEXT("[BOW] test GOTOVO: neuspjelih provjera %d -> %s"), R->Failures, R->Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
		}), 2.0f, false);
}
