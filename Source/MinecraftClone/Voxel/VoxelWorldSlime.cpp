// Blok sluzi i paucina (Docs/PLAN_AllBlocks.md, korak 9, dio 9d). Pravila kretanja su u UVoxelCharacterMovement
// (SlimeBlock.bounceUp i stepOn, WebBlock.entityInside), kopanje paucine macem i skarama u UBlockMiningComponent.
// Ovdje je voxel.slimetest. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "Components/CapsuleComponent.h"
#include "Containers/Ticker.h"
#include "CraftingRecipeRegistry.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "TimerManager.h"
#include "VoxelCharacterMovement.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.slimetest - provjeri blok sluzi i paucinu ([SLIME] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSlimeTestCmd(
	TEXT("voxel.slimetest"),
	TEXT("Provjeri dio 9d: odbijanje i hod po sluzi, klizanje po ledu, kretanje kroz paucinu (igrac i zombi), kopanje i plijen paucine."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunSlimeTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunSlimeTest()
{
	// Pricekaj da igrac stane na tlo i da se chunkovi oko njega izgrade
	FTimerHandle Handle;
	GetWorldTimerManager().SetTimer(Handle, FTimerDelegate::CreateUObject(this, &AVoxelWorld::StartSlimeTest), 4.0f, false);
	return 4.0f + 19.0f;
}

void AVoxelWorld::StartSlimeTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const UBlockMiningComponent* Mining = Player ? Player->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	UVoxelCharacterMovement* PlayerMove = Player ? Cast<UVoxelCharacterMovement>(Player->GetCharacterMovement()) : nullptr;
	const FBlockDefinition* Slime = Registry ? Registry->GetBlockDefinition(EBlockType::SlimeBlock) : nullptr;
	const FBlockDefinition* Web = Registry ? Registry->GetBlockDefinition(EBlockType::Cobweb) : nullptr;
	const TSubclassOf<ACreatureBase> ZombieCreature = GetCreatureClass(TEXT("zombie"));
	if (!Player || !Registry || !Recipes || !Mining || !PlayerMove || !Slime || !Web || !ZombieCreature)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SLIME] test: nema igraca, registryja, recepata, kopanja, definicija ili zombija"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SLIME] test GOTOVO: neuspjelih provjera 1 -> FAIL"));
		return;
	}

	struct FResult
	{
		int32 Failures = 0;
	};
	TSharedRef<FResult> R = MakeShared<FResult>();
	const auto Check = [R](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SLIME] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		R->Failures += bOk ? 0 : 1;
	};
	// Stvorenja koja svijet stvori na startu ne smiju gurati igraca ni stati na poligon
	for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
	{
		It->Destroy();
	}

	// 1. Podaci iz dumpa: sluz puca odmah, trenje 0.8, puna kolizija, ne sakriva susjede, propusta svjetlo, model od dvije
	//    kocke; paucina bez kolizije, cvrstoca 4 (rukom 6 s bez plijena), trazi alat, obris puna kocka; predmeti i zvukovi
	{
		TArray<FString> Wrong;
		const auto Expect = [&Wrong](bool bOk, const TCHAR* What) { if (!bOk) { Wrong.Add(What); } };
		Expect(Slime->Behavior == EBlockBehavior::Slime && FMath::IsNearlyEqual(Slime->Friction, 0.8f) && Slime->TimeToDestroy == 0.f
			&& Slime->bHasCollision && !Slime->bFullCube && !Slime->bBlocksLight && Slime->Model.IsValid() && Slime->Model->Elements.Num() == 2,
			TEXT("SlimeBlock"));
		const FBox WebShape = GetBlockOutlineBox(EBlockType::Cobweb);
		Expect(Web->Behavior == EBlockBehavior::Cobweb && !Web->bHasCollision && FMath::IsNearlyEqual(Web->TimeToDestroy, 6.f) && Web->bRequiresTool
			&& !Web->bBlocksLight && FMath::IsNearlyEqual(WebShape.GetSize().X, BlockSize) && FMath::IsNearlyEqual(WebShape.GetSize().Z, BlockSize),
			TEXT("Cobweb"));
		const FBlockDefinition* Ice = Registry->GetBlockDefinition(EBlockType::PackedIce);
		Expect(Ice && FMath::IsNearlyEqual(Ice->Friction, 0.98f), TEXT("PackedIce trenje 0.98"));
		const FItemDefinition* SlimeBall = Registry->GetItemDefinition(EItemType::SlimeBall);
		Expect(SlimeBall && SlimeBall->bShowcase && Registry->GetItemDefinition(EItemType::String), TEXT("SlimeBall u izlozbi, String"));
		Expect(Registry->GetRandomBlockSound(EBlockType::SlimeBlock, EBlockSoundEvent::Place) != nullptr
			&& Registry->GetRandomBlockSound(EBlockType::Cobweb, EBlockSoundEvent::Break) != nullptr, TEXT("zvukovi sluzi i paucine"));
		Check(Wrong.Num() == 0, FString::Printf(TEXT("podaci: blok sluzi, paucina, trenje leda, sluzava kuglica, konac; krivih %d%s%s"),
			Wrong.Num(), Wrong.Num() ? TEXT(": ") : TEXT(""), *FString::Join(Wrong, TEXT(", "))));
	}

	// 2. Recepti iz jara: blok od 9 kuglica i natrag, bijela vuna od 4 konca, skela od 6 bambusa i konca
	{
		const EItemType N = EItemType::None, B = EItemType::SlimeBall, S = EItemType::String, M = EItemType::Bamboo;
		const auto Made = [Recipes](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const FString Block = Made({ B, B, B, B, B, B, B, B, B }, 3);
		const FString Balls = Made({ EItemType::SlimeBlock, N, N, N }, 2);
		const FString Wool = Made({ S, S, S, S }, 2);
		const FString Scaffold = Made({ M, S, M, M, N, M, M, N, M }, 3);
		Check(Block == TEXT("SlimeBlock x1") && Balls == TEXT("SlimeBall x9") && Wool == TEXT("WhiteWool x1") && Scaffold == TEXT("Scaffolding x6"),
			FString::Printf(TEXT("recepti: blok sluzi %s (SlimeBlock x1), kuglice %s (SlimeBall x9), vuna od konca %s (WhiteWool x1), skela %s (Scaffolding x6)"),
				*Block, *Balls, *Wool, *Scaffold));
	}

	// Poligon visoko iznad igraca: dno svakog dijela je na Base.Z
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 20));
	const FIntVector Up(0, 0, 1), East(1, 0, 0), North(0, 1, 0);
	TArray<FIntVector> Built;
	const auto Put = [this, &Built](const FIntVector& Pos, EBlockType Type)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Type);
		Built.Add(Pos);
	};
	// Sluz za igraca (3 x 3), traka sluzi i traka leda za hod prema +Y, kamena traka s paucinom u visini lika,
	// stup paucine nad kamenom za pad, sluz za zombija i stup paucine za zombija
	const FIntVector PadA = Base, StripB = Base + East * 6, StripC = Base + East * 10, StripD = Base + East * 14;
	const FIntVector ColumnE = Base + East * 18, PadF = Base + East * 22, ColumnG = Base + East * 26;
	for (int32 X = -1; X <= 1; X++)
	{
		for (int32 Y = -1; Y <= 1; Y++)
		{
			Put(PadA + FIntVector(X, Y, 0), EBlockType::SlimeBlock);
			Put(PadF + FIntVector(X, Y, 0), EBlockType::SlimeBlock);
		}
	}
	for (int32 Y = 0; Y < 30; Y++)
	{
		Put(StripB + North * Y, Y < 12 ? EBlockType::SlimeBlock : EBlockType::Air);
		Put(StripC + North * Y, EBlockType::PackedIce);
		Put(StripD + North * Y, Y < 12 ? EBlockType::Stone : EBlockType::Air);
		if (Y < 12)
		{
			Put(StripD + North * Y + Up, EBlockType::Cobweb);
			Put(StripD + North * Y + Up * 2, EBlockType::Cobweb);
		}
	}
	for (const FIntVector& Column : { ColumnE, ColumnG })
	{
		Put(Column, EBlockType::Stone);
		for (int32 Z = 1; Z <= 8; Z++)
		{
			Put(Column + Up * Z, EBlockType::Cobweb);
		}
	}

	// 3. Kopanje i plijen: paucina rukom 20 s bez plijena, macem i skarama 0.40 s s plijenom (minesAndDrops 15),
	//    krampom 20 s; skare daju paucinu, mac konac; sluz puca odmah i ispusta sebe
	{
		const FIntVector WebPos = StripD + Up;
		bool bHandHarvest = true, bSwordHarvest = false, bShearsHarvest = false, bPickHarvest = true;
		const float Hand = Mining->GetBreakTime(WebPos, EItemType::None, &bHandHarvest);
		const float Sword = Mining->GetBreakTime(WebPos, EItemType::IronSword, &bSwordHarvest);
		const float Shears = Mining->GetBreakTime(WebPos, EItemType::Shears, &bShearsHarvest);
		const float Pick = Mining->GetBreakTime(WebPos, EItemType::DiamondPickaxe, &bPickHarvest);
		const float SlimeTime = Mining->GetBreakTime(PadA, EItemType::None);
		const auto Drop = [this](EBlockType Type, EItemType Tool)
		{
			TArray<FLootDrop> Drops;
			GetBlockDrops(Type, 0, Tool, Drops);
			return Drops.Num() == 1 ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Drops[0].Item), Drops[0].Count)
				: FString::Printf(TEXT("%d plijena"), Drops.Num());
		};
		const FString ShearsDrop = Drop(EBlockType::Cobweb, EItemType::Shears);
		const FString SwordDrop = Drop(EBlockType::Cobweb, EItemType::IronSword);
		const FString SlimeDrop = Drop(EBlockType::SlimeBlock, EItemType::None);
		Check(FMath::IsNearlyEqual(Hand, 20.f) && !bHandHarvest && FMath::IsNearlyEqual(Sword, 0.4f) && bSwordHarvest && FMath::IsNearlyEqual(Shears, 0.4f)
			&& bShearsHarvest && FMath::IsNearlyEqual(Pick, 20.f) && !bPickHarvest && SlimeTime == 0.f
			&& ShearsDrop == TEXT("Cobweb x1") && SwordDrop == TEXT("String x1") && SlimeDrop == TEXT("SlimeBlock x1"),
			FString::Printf(TEXT("kopanje paucine: rukom %.2f s plijen %s (20.00, ne), macem %.2f %s (0.40, da), skarama %.2f %s (0.40, da), krampom %.2f %s (20.00, ne); sluz %.2f s (0); plijen skare %s, mac %s, sluz %s"),
				Hand, bHandHarvest ? TEXT("da") : TEXT("ne"), Sword, bSwordHarvest ? TEXT("da") : TEXT("ne"), Shears, bShearsHarvest ? TEXT("da") : TEXT("ne"),
				Pick, bPickHarvest ? TEXT("da") : TEXT("ne"), SlimeTime, *ShearsDrop, *SwordDrop, *SlimeDrop));
	}

	// Formule kretanja iz jara (za usporedbu s izmjerenim)
	const float SlimeRatio = UVoxelCharacterMovement::MinecraftGroundSpeedRatio(0.8f, true);
	float IceRetention = 0.f;
	const float IceRatio = UVoxelCharacterMovement::MinecraftGroundSpeedRatio(0.98f, false, &IceRetention);
	UE_LOG(LogVoxelBlocks, Log, TEXT("[SLIME] formule: odskok s 1/2/5/8 blokova %.3f/%.3f/%.3f/%.3f, hod po sluzi x%.4f (stepOn %.4f), po ledu x%.4f (zadrzava %.4f po ticku)"),
		UVoxelCharacterMovement::MinecraftSlimeBounceHeight(1.f), UVoxelCharacterMovement::MinecraftSlimeBounceHeight(2.f),
		UVoxelCharacterMovement::MinecraftSlimeBounceHeight(5.f), UVoxelCharacterMovement::MinecraftSlimeBounceHeight(8.f),
		SlimeRatio, UVoxelCharacterMovement::SlimeStepFactor(), IceRatio, IceRetention);

	// Mjerenja u svijetu idu po fazama; svaka faza postavi igraca ili zombija i nakon nekog vremena procita stanje
	TWeakObjectPtr<AFirstPersonCharacter> WeakPlayer = Player;
	TWeakObjectPtr<AVoxelWorld> WeakThis = this;
	const auto Schedule = [this](float Delay, TFunction<void()> Fn)
	{
		FTimerHandle TimerHandle;
		GetWorldTimerManager().SetTimer(TimerHandle, FTimerDelegate::CreateLambda(MoveTemp(Fn)), Delay, false);
	};
	const float HalfHeight = Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	const auto TopOf = [this](const FIntVector& Pos) { return (float)GridToWorld(Pos.X, Pos.Y, Pos.Z).Z + BlockSize * 0.5f; };
	// Igrac stopalima na Feet, miruje, gleda prema +Y
	const auto PlacePlayer = [WeakPlayer, HalfHeight](const FVector& Feet)
	{
		if (AFirstPersonCharacter* P = WeakPlayer.Get())
		{
			P->SetMoveInputForTest(FVector2D::ZeroVector);
			P->SetActorLocation(Feet + FVector(0.f, 0.f, HalfHeight), false, nullptr, ETeleportType::TeleportPhysics);
			P->GetCharacterMovement()->Velocity = FVector::ZeroVector;
			P->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
			if (AController* Controller = P->GetController())
			{
				Controller->SetControlRotation(FRotator(0.f, 90.f, 0.f));
			}
		}
	};
	// Prvi odskok: dok lik pada, ceka obrat brzine, pa biljezi najvisu tocku stopala dok brzina ne postane negativna.
	// Visina se mjeri od stopala pri doskoku: UE drzi lika ~2 UU iznad poda (MIN_FLOOR_DIST)
	struct FBounce
	{
		bool bLaunched = false;
		bool bDone = false;
		bool bLanded = false;
		float LandFeet = 0.f;
		float MaxFeet = -MAX_flt;
		float Rise() const { return bLanded ? MaxFeet - LandFeet : -1.f; }
	};
	const auto TrackBounce = [](TWeakObjectPtr<ACharacter> Who, TSharedRef<FBounce> B, float Seconds)
	{
		const double End = FPlatformTime::Seconds() + Seconds;
		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([Who, B, End](float)
		{
			ACharacter* C = Who.Get();
			if (!C || FPlatformTime::Seconds() > End)
			{
				return false;
			}
			const float Feet = (float)C->GetActorLocation().Z - C->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
			const float VZ = (float)C->GetVelocity().Z;
			if (!B->bLanded && C->GetCharacterMovement()->IsMovingOnGround())
			{
				B->bLanded = true;
				B->LandFeet = Feet;
			}
			if (!B->bLaunched && B->bLanded && VZ > 1.f)
			{
				B->bLaunched = true;
			}
			if (B->bLaunched && !B->bDone)
			{
				B->MaxFeet = FMath::Max(B->MaxFeet, Feet);
				B->bDone = VZ < -1.f;
			}
			if (B->bLanded && !B->bLaunched)
			{
				B->MaxFeet = FMath::Max(B->MaxFeet, Feet);
			}
			return true;
		}));
	};

	// 4. Igrac pada 8 blokova na sluz: odskoci do visine Minecraftove simulacije (5.16 bloka)
	const float PadTop = TopOf(PadA);
	TSharedRef<FBounce> PlayerBounce = MakeShared<FBounce>();
	Schedule(1.0f, [PlacePlayer, PadA, PadTop, WeakPlayer, PlayerBounce, TrackBounce, this]()
	{
		const FVector Center = GridToWorld(PadA.X, PadA.Y, PadA.Z);
		PlacePlayer(FVector(Center.X, Center.Y, PadTop + 8.f * BlockSize));
		TrackBounce(WeakPlayer, PlayerBounce, 3.5f);
	});
	Schedule(4.6f, [PlayerBounce, Check]()
	{
		const float Expected = UVoxelCharacterMovement::MinecraftSlimeBounceHeight(8.f) * 100.f;
		const float Rise = PlayerBounce->Rise();
		Check(PlayerBounce->bLaunched && FMath::Abs(Rise / Expected - 1.f) < 0.03f,
			FString::Printf(TEXT("igrac pada 8 blokova na sluz: odskok %s, visina %.1f UU (%.1f)"), PlayerBounce->bLaunched ? TEXT("da") : TEXT("NE"), Rise, Expected));
	});

	// 5. Isto uz Shift (isSuppressingBounce): lik ostane na sluzi
	TSharedRef<FBounce> SneakBounce = MakeShared<FBounce>();
	Schedule(4.7f, [PlacePlayer, PadA, PadTop, WeakPlayer, SneakBounce, TrackBounce, this]()
	{
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetDescendInputForTest(true);
		}
		const FVector Center = GridToWorld(PadA.X, PadA.Y, PadA.Z);
		PlacePlayer(FVector(Center.X, Center.Y, PadTop + 8.f * BlockSize));
		TrackBounce(WeakPlayer, SneakBounce, 2.5f);
	});
	Schedule(7.3f, [WeakPlayer, SneakBounce, Check]()
	{
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetDescendInputForTest(false);
		}
		const float Rise = SneakBounce->Rise();
		Check(SneakBounce->bLanded && !SneakBounce->bLaunched && Rise >= 0.f && Rise < 0.5f,
			FString::Printf(TEXT("uz Shift: sletio %s, odskok %s, visina %.1f UU (0)"), SneakBounce->bLanded ? TEXT("da") : TEXT("NE"),
				SneakBounce->bLaunched ? TEXT("DA") : TEXT("ne"), Rise));
	});

	// 6. Hod po sluzi: stalna brzina je udio brzine hoda iz LivingEntity.travel s trenjem 0.8 i stepOn (0.272)
	TSharedRef<FVector> SlimeSpeed = MakeShared<FVector>();
	Schedule(7.4f, [PlacePlayer, StripB, TopOf, WeakPlayer, this]()
	{
		const FVector Start = GridToWorld(StripB.X, StripB.Y, StripB.Z);
		PlacePlayer(FVector(Start.X, Start.Y, TopOf(StripB) + 2.f));
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetMoveInputForTest(FVector2D(0.f, 1.f));
		}
	});
	Schedule(8.9f, [WeakPlayer, SlimeSpeed]() { if (WeakPlayer.IsValid()) { *SlimeSpeed = WeakPlayer->GetVelocity(); WeakPlayer->SetMoveInputForTest(FVector2D::ZeroVector); } });
	Schedule(9.0f, [WeakPlayer, SlimeSpeed, SlimeRatio, Check]()
	{
		const float MaxSpeed = WeakPlayer.IsValid() ? WeakPlayer->GetCharacterMovement()->GetMaxSpeed() : 0.f;
		const float Speed = (float)SlimeSpeed->Size2D();
		Check(MaxSpeed > 0.f && FMath::Abs(Speed / (MaxSpeed * SlimeRatio) - 1.f) < 0.03f && FMath::Abs(SlimeSpeed->Z) < 1.f,
			FString::Printf(TEXT("hod po sluzi: %.1f UU/s (%.1f = %.0f x %.4f), okomito %.1f (0)"), Speed, MaxSpeed * SlimeRatio, MaxSpeed, SlimeRatio, SlimeSpeed->Z));
	});

	// 7. Led (trenje 0.98): brzina raste s K = 0.8918 po ticku, nakon pustanja klizi istim K
	TSharedRef<FVector2D> IceSpeeds = MakeShared<FVector2D>();
	Schedule(9.1f, [PlacePlayer, StripC, TopOf, WeakPlayer, this]()
	{
		const FVector Start = GridToWorld(StripC.X, StripC.Y, StripC.Z);
		PlacePlayer(FVector(Start.X, Start.Y, TopOf(StripC) + 2.f));
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetMoveInputForTest(FVector2D(0.f, 1.f));
		}
	});
	Schedule(10.6f, [WeakPlayer, IceSpeeds]() { if (WeakPlayer.IsValid()) { IceSpeeds->X = WeakPlayer->GetVelocity().Size2D(); WeakPlayer->SetMoveInputForTest(FVector2D::ZeroVector); } });
	Schedule(11.1f, [WeakPlayer, IceSpeeds, IceRatio, IceRetention, Check]()
	{
		IceSpeeds->Y = WeakPlayer.IsValid() ? WeakPlayer->GetVelocity().Size2D() : 0.f;
		const float MaxSpeed = WeakPlayer.IsValid() ? WeakPlayer->GetCharacterMovement()->GetMaxSpeed() : 0.f;
		// Od mirovanja nakon 1.5 s (30 tickova): T * (1 - K^30); nakon pustanja 0.5 s (10 tickova) ostane K^10
		const float Walking = MaxSpeed * IceRatio * (1.f - FMath::Pow(IceRetention, 30.f));
		const float Glide = FMath::Pow(IceRetention, 10.f);
		const float Kept = IceSpeeds->X > 0.f ? IceSpeeds->Y / IceSpeeds->X : 0.f;
		Check(FMath::Abs(IceSpeeds->X / Walking - 1.f) < 0.05f && FMath::Abs(Kept - Glide) < 0.03f,
			FString::Printf(TEXT("led: nakon 1.5 s hoda %.1f UU/s (%.1f), nakon 0.5 s klizanja ostane %.3f (%.3f)"), IceSpeeds->X, Walking, Kept, Glide));
	});

	// 8. Hod kroz paucinu po tlu: pomak jednog ticka puta 0.25 = 0.1135 brzine hoda
	TSharedRef<FVector> WebWalk = MakeShared<FVector>();
	Schedule(11.2f, [PlacePlayer, StripD, TopOf, WeakPlayer, this]()
	{
		const FVector Start = GridToWorld(StripD.X, StripD.Y, StripD.Z);
		PlacePlayer(FVector(Start.X, Start.Y, TopOf(StripD) + 2.f));
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetMoveInputForTest(FVector2D(0.f, 1.f));
		}
	});
	Schedule(12.2f, [WeakPlayer, WebWalk]() { if (WeakPlayer.IsValid()) { *WebWalk = WeakPlayer->GetVelocity(); WeakPlayer->SetMoveInputForTest(FVector2D::ZeroVector); } });
	Schedule(12.3f, [WeakPlayer, WebWalk, Check]()
	{
		const UVoxelCharacterMovement* Move = WeakPlayer.IsValid() ? Cast<UVoxelCharacterMovement>(WeakPlayer->GetCharacterMovement()) : nullptr;
		const float Expected = Move ? Move->GetMaxSpeed() * 0.454f * 0.25f : 0.f;
		const float Speed = (float)WebWalk->Size2D();
		Check(Move && Move->IsInCobweb() && FMath::Abs(Speed / Expected - 1.f) < 0.03f,
			FString::Printf(TEXT("hod kroz paucinu: u paucini %s, %.1f UU/s (%.1f)"), Move && Move->IsInCobweb() ? TEXT("da") : TEXT("NE"), Speed, Expected));
	});

	// 9. Pad kroz paucinu: stalno 0.0784 * 0.05 bloka/tick = 7.84 UU/s
	TSharedRef<float> WebFall = MakeShared<float>(0.f);
	TSharedRef<float> WebFallStart = MakeShared<float>(0.f);
	Schedule(12.4f, [PlacePlayer, ColumnE, TopOf, WeakPlayer, WebFallStart, this]()
	{
		const FVector Center = GridToWorld(ColumnE.X, ColumnE.Y, ColumnE.Z);
		*WebFallStart = TopOf(ColumnE) + 5.f * BlockSize;
		PlacePlayer(FVector(Center.X, Center.Y, *WebFallStart));
	});
	Schedule(13.4f, [WeakPlayer, WebFall, WebFallStart, HalfHeight, Check]()
	{
		const float Feet = WeakPlayer.IsValid() ? (float)WeakPlayer->GetActorLocation().Z - HalfHeight : 0.f;
		*WebFall = WeakPlayer.IsValid() ? (float)WeakPlayer->GetVelocity().Z : 0.f;
		// U 1 s (20 tickova) pomak 20 * 0.392 = 7.84 UU; prvi frame jos nije u paucini
		const float Fallen = *WebFallStart - Feet;
		Check(FMath::IsNearlyEqual(*WebFall, -7.84f, 0.2f) && Fallen > 5.f && Fallen < 12.f,
			FString::Printf(TEXT("pad kroz paucinu: brzina %.2f UU/s (-7.84), u 1 s pao %.1f UU (7.8)"), *WebFall, Fallen));
	});

	// 10. Zombi pada 5.2 bloka na sluz: odskoci do iste Minecraftove visine (3.53 bloka); 11. zombi u paucini pada 7.84 UU/s
	TSharedRef<FBounce> ZombieBounce = MakeShared<FBounce>();
	TSharedRef<TWeakObjectPtr<ACharacter>> Zombie = MakeShared<TWeakObjectPtr<ACharacter>>();
	TSharedRef<TWeakObjectPtr<ACharacter>> WebZombie = MakeShared<TWeakObjectPtr<ACharacter>>();
	Schedule(13.5f, [this, ZombieCreature, PadF, ColumnG, Zombie, WebZombie, ZombieBounce, TrackBounce, PlacePlayer, PadA, PadTop]()
	{
		// Igrac stoji daleko od zombija na sluzi igraca
		const FVector Center = GridToWorld(PadA.X, PadA.Y, PadA.Z);
		PlacePlayer(FVector(Center.X, Center.Y, PadTop + 2.f));
		*Zombie = SpawnCreatureAtFeet(ZombieCreature, FVector(PadF.X, PadF.Y, PadF.Z + 0.5f + 5.2f), 0.f);
		*WebZombie = SpawnCreatureAtFeet(ZombieCreature, FVector(ColumnG.X, ColumnG.Y, ColumnG.Z + 0.5f + 5.f), 0.f);
		if (Zombie->IsValid())
		{
			TrackBounce(*Zombie, ZombieBounce, 3.f);
		}
	});
	Schedule(16.6f, [Zombie, WebZombie, ZombieBounce, Check]()
	{
		const float Expected = UVoxelCharacterMovement::MinecraftSlimeBounceHeight(5.2f) * 100.f;
		const float Rise = ZombieBounce->Rise();
		const bool bVoxelMove = Zombie->IsValid() && Cast<UVoxelCharacterMovement>((*Zombie)->GetCharacterMovement()) != nullptr;
		Check(bVoxelMove && ZombieBounce->bLaunched && FMath::Abs(Rise / Expected - 1.f) < 0.04f,
			FString::Printf(TEXT("zombi pada 5.2 bloka na sluz: kretanje igre %s, odskok %s, visina %.1f UU (%.1f)"), bVoxelMove ? TEXT("da") : TEXT("NE"),
				ZombieBounce->bLaunched ? TEXT("da") : TEXT("NE"), Rise, Expected));
		const float WebZ = WebZombie->IsValid() ? (float)(*WebZombie)->GetVelocity().Z : 0.f;
		Check(WebZombie->IsValid() && FMath::IsNearlyEqual(WebZ, -7.84f, 0.2f),
			FString::Printf(TEXT("zombi u paucini: brzina %.2f UU/s (-7.84)"), WebZ));
		for (const TWeakObjectPtr<ACharacter>& Z : { *Zombie, *WebZombie })
		{
			if (Z.IsValid())
			{
				Z->Destroy();
			}
		}
	});

	// Pospremi poligon, igrac na tlo
	const FVector PlayerStart = Player->GetActorLocation();
	Schedule(16.8f, [WeakThis, WeakPlayer, Built, PlayerStart, R]()
	{
		if (AVoxelWorld* Self = WeakThis.Get())
		{
			for (const FIntVector& Pos : Built)
			{
				Self->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
			}
		}
		if (WeakPlayer.IsValid())
		{
			WeakPlayer->SetActorLocation(PlayerStart, false, nullptr, ETeleportType::TeleportPhysics);
			WeakPlayer->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		}
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SLIME] test GOTOVO: neuspjelih provjera %d -> %s"), R->Failures, R->Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	});
}
