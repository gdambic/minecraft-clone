// voxel.spawnertest: stvaratelj i jaja za stvaranje (Docs/PLAN_AllBlocks.md, korak 7, dio 7f) - podaci, kasnjenje, domet,
// pravila svjetla, granica stvorenja, vrtnja, cestice, prikaz u kavezu, jaje na tlo i lom ([SPAWNER] u logu). Headless
// run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "ItemBehavior.h"
#include "CreatureBase.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/Character.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "SpawnerDisplayActor.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "LootTable.h"
#include "BlockEntityRenderers.h"
#include "BlockParticleComponent.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

class FSpawnerTest : public FVoxelTest
{
public:
	FSpawnerTest() : FVoxelTest(TEXT("[SPAWNER]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FSpawnerTest> GSpawnerTestCommand(
	TEXT("voxel.spawnertest"),
	TEXT("Provjeri dio 7f: stvaratelj (kasnjenje, domet, pravila svjetla, granica stvorenja, vrtnja, cestice) i jaja za stvaranje."));

float FSpawnerTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const FBlockDefinition* SpawnerDef = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Spawner) : nullptr;
	const FItemDefinition* SheepEgg = Registry.IsValid() ? Registry->GetItemDefinition(EItemType::SheepSpawnEgg) : nullptr;
	const FItemDefinition* ZombieEgg = Registry.IsValid() ? Registry->GetItemDefinition(EItemType::ZombieSpawnEgg) : nullptr;
	const TSubclassOf<ACreatureBase> SheepClass = World->GetCreatureClass(TEXT("sheep"));
	const TSubclassOf<ACreatureBase> ZombieCreature = World->GetCreatureClass(TEXT("zombie"));
	if (!Player.IsValid() || !Registry.IsValid() || !SpawnerDef || !SheepEgg || !ZombieEgg || !SheepClass || !ZombieCreature)
	{
		Warn(TEXT("test: nema igraca, registryja, definicija ili klasa ovce i zombija"));
		Log(TEXT("test GOTOVO: neuspjelih provjera 1 -> FAIL"));
		return 0.f;
	}

	const auto Creatures = [World](TSubclassOf<ACreatureBase> Class)
	{
		TArray<ACreatureBase*> Out;
		for (TActorIterator<ACreatureBase> It(World->GetWorld()); It; ++It)
		{
			if (It->GetClass() == Class.Get() && IsValid(*It))
			{
				Out.Add(*It);
			}
		}
		return Out;
	};
	const auto FeetOf = [World](const ACharacter* Character)
	{
		const FBox Box = World->GetCharacterBox(Character);
		return FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	};
	const auto Particles = [World](int32 Kind) { return World->Particles->GetParticles(Kind).Num(); };
	// Ovce i zombi koje svijet stvori na startu nisu dio testa
	for (const TSubclassOf<ACreatureBase>& Class : { SheepClass, ZombieCreature })
	{
		for (ACreatureBase* Creature : Creatures(Class))
		{
			Creature->Destroy();
		}
	}
	World->SpawnerRandom.Initialize(7);
	World->Particles->GetRandom().Initialize(11);

	// 1. Podaci iz jara: cvrstoca 5 (kopanje 7.5 s), krampa, ne sakriva susjede, svjetlo prolazi, bez plijena; jaja
	{
		TArray<FLootDrop> Drops;
		World->GetBlockDrops(EBlockType::Spawner, 0, EItemType::DiamondPickaxe, Drops);
		Check(SpawnerDef->Behavior == EBlockBehavior::Spawner && FMath::IsNearlyEqual(SpawnerDef->TimeToDestroy, 7.5f) && SpawnerDef->bRequiresTool
			&& Registry->HasBlockTag(SpawnerDef->BlockType, TEXT("mineable/pickaxe")) && !SpawnerDef->bFullCube && !SpawnerDef->bBlocksLight && Drops.Num() == 0,
			FString::Printf(TEXT("stvaratelj: kopanje %.2f s (7.50), krampa %s, puna kocka %s (ne), zaustavlja svjetlo %s (ne), plijen dijamantnom krampom %d (0)"),
				SpawnerDef->TimeToDestroy, Registry->HasBlockTag(SpawnerDef->BlockType, TEXT("mineable/pickaxe")) && SpawnerDef->bRequiresTool ? TEXT("da") : TEXT("ne"),
				SpawnerDef->bFullCube ? TEXT("da") : TEXT("ne"), SpawnerDef->bBlocksLight ? TEXT("da") : TEXT("ne"), Drops.Num()));
		// Jaje nosi samo vrstu; dimenzije i kategorija su u vrsti stvorenja (EntityType)
		const FName SheepId = SheepEgg->SpawnEgg.Entity;
		const FName ZombieId = ZombieEgg->SpawnEgg.Entity;
		const FEntityTypeDefinition Missing;
		const FEntityTypeDefinition& S = Registry->GetEntityType(SheepId) ? *Registry->GetEntityType(SheepId) : Missing;
		const FEntityTypeDefinition& Z = Registry->GetEntityType(ZombieId) ? *Registry->GetEntityType(ZombieId) : Missing;
		Check(SheepId == FName(TEXT("sheep")) && FMath::IsNearlyEqual(S.Width, 0.9f) && FMath::IsNearlyEqual(S.Height, 1.3f) && S.bFriendly
			&& ZombieId == FName(TEXT("zombie")) && FMath::IsNearlyEqual(Z.Width, 0.6f) && FMath::IsNearlyEqual(Z.Height, 1.95f) && !Z.bFriendly,
			FString::Printf(TEXT("jaja: %s %.2f x %.2f %s (sheep 0.90 x 1.30 creature), %s %.2f x %.2f %s (zombie 0.60 x 1.95 monster)"),
				*SheepId.ToString(), S.Width, S.Height, S.bFriendly ? TEXT("prijateljsko") : TEXT("cudoviste"),
				*ZombieId.ToString(), Z.Width, Z.Height, Z.bFriendly ? TEXT("prijateljsko") : TEXT("cudoviste")));
	}

	// Poligon: zatvorena kamena soba nad igracem (unutra 9 x 9 x 3, bez svjetla), stvaratelj na sredini poda
	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector S(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 8, WorldMaxZ - 6));
	const auto Fill = [World](const FIntVector& Min, const FIntVector& Max, EBlockType Type)
	{
		for (int32 X = Min.X; X <= Max.X; X++)
		{
			for (int32 Y = Min.Y; Y <= Max.Y; Y++)
			{
				for (int32 Z = Min.Z; Z <= Max.Z; Z++)
				{
					World->SetBlockType(X, Y, Z, Type);
				}
			}
		}
	};
	Fill(S - FIntVector(5, 5, 1), S + FIntVector(5, 5, 3), EBlockType::Stone);
	Fill(S - FIntVector(4, 4, 0), S + FIntVector(4, 4, 2), EBlockType::Air);
	World->PlaceBlockAt(S, EBlockType::Spawner);
	int32 InteriorLight = 0;
	for (int32 X = -4; X <= 4; X++)
	{
		for (int32 Y = -4; Y <= 4; Y++)
		{
			InteriorLight = FMath::Max(InteriorLight, World->GetBlockLightAt(S + FIntVector(X, Y, 0)));
		}
	}
	FSpawnerBlockEntity* Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
	Check(World->GetBlockTypeAt(S) == EBlockType::Spawner && Entity && Entity->Spawner.Entity.IsNone() && Entity->Spawner.SpawnDelay == 20 && InteriorLight == 0,
		FString::Printf(TEXT("postavljen stvaratelj ima sadrzaj: vrsta %s (nema), kasnjenje %d (20); najjace svjetlo u sobi %d (0); udaljenost do igraca %.1f"),
			Entity ? *Entity->Spawner.Entity.ToString() : TEXT("-"), Entity ? Entity->Spawner.SpawnDelay : -1, InteriorLight,
			FVector::Dist(FeetOf(Player.Get()), FVector(S))));
	if (!Entity)
	{
		Finish();
		return 0.f;
	}

	// 2. Prazan stvaratelj: 20 tickova odbrojava, u 21. dobije novo kasnjenje 200-799; nista ne nastane, nema cestica
	{
		const int32 SpawnedBefore = World->SpawnerSpawnedCount;
		const int32 SmokeBefore = Particles(SmokeParticleKind);
		for (int32 Tick = 0; Tick < 21; Tick++)
		{
			CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false))->Tick(*World, S);
		}
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		World->UpdateBlockEntityDisplays();
		Check(World->SpawnerSpawnedCount == SpawnedBefore && Entity->Spawner.SpawnDelay >= 200 && Entity->Spawner.SpawnDelay < 800
			&& Particles(SmokeParticleKind) == SmokeBefore && !World->BlockEntityRenderers->GetSpawners().GetActor(S),
			FString::Printf(TEXT("prazan nakon 21 ticka: stvoreno %d (0), kasnjenje %d (200-799), novih cestica %d (0), prikaz %s (nema)"),
				World->SpawnerSpawnedCount - SpawnedBefore, Entity->Spawner.SpawnDelay, Particles(SmokeParticleKind) - SmokeBefore,
				World->BlockEntityRenderers->GetSpawners().GetActor(S) ? TEXT("ima") : TEXT("nema")));
	}

	// 3. Jaje zombija na stvaratelju zada vrstu i potrosi se; kasnjenje se ne mijenja. Kamen nije jaje.
	{
		const int32 DelayBefore = Entity->Spawner.SpawnDelay;
		FInventorySlot Held;
		const bool bUsed = ItemUseOn(S, EItemType::ZombieSpawnEgg, FIntVector(0, 0, 1), FVector::ForwardVector, &Held);
		const bool bConsume = Held.IsEmpty();
		// Ponasanje jajeta s kamenom u ruci (kamen sam postavlja blok, pa se pita jaje)
		FItemUseOnContext StoneContext;
		StoneContext.ClickedPos = S;
		StoneContext.ClickedFace = FIntVector(0, 0, 1);
		FInventorySlot Stone;
		Stone.ItemType = EItemType::Stone;
		Stone.Quantity = 1;
		const bool bStone = Registry->GetItemDefinition(EItemType::ZombieSpawnEgg)->GetBehavior().UseOn(*World, StoneContext, Stone) != EBlockUseResult::Pass;
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		Check(bUsed && bConsume && Entity->Spawner.Entity == FName(TEXT("zombie")) && Entity->Spawner.SpawnDelay == DelayBefore && !bStone,
			FString::Printf(TEXT("jaje zombija: klik %s, potroseno %s, vrsta %s (zombie), kasnjenje %d (%d); kamen kao jaje %s (ne)"),
				bUsed ? TEXT("da") : TEXT("ne"), bConsume ? TEXT("da") : TEXT("ne"), *Entity->Spawner.Entity.ToString(),
				Entity->Spawner.SpawnDelay, DelayBefore, bStone ? TEXT("da") : TEXT("ne")));
	}

	// 4. BaseSpawner.delay: 200 + nextInt(600), klijentu najmanje (200)
	{
		FSpawnerData Probe;
		int32 Min = INT32_MAX, Max = INT32_MIN;
		double Sum = 0.0;
		const int32 Trials = 20000;
		for (int32 Index = 0; Index < Trials; Index++)
		{
			Probe.ClientSpawnDelay = 0;
			Probe.Delay(World->SpawnerRandom);
			Min = FMath::Min(Min, Probe.SpawnDelay);
			Max = FMath::Max(Max, Probe.SpawnDelay);
			Sum += Probe.SpawnDelay;
		}
		const double Mean = Sum / Trials;
		Check(Min == 200 && Max == 799 && FMath::Abs(Mean - 499.5) < 4.0 && Probe.ClientSpawnDelay == 200,
			FString::Printf(TEXT("kasnjenje u %d izvlacenja: %d-%d (200-799), prosjek %.1f (499.5), klijentu %d (200)"), Trials, Min, Max, Mean, Probe.ClientSpawnDelay));
	}

	// 5. Stvaranje u mraku: do 4 zombija po ciklusu, u sobi, na podu ili blok iznad, svaki s 20 oblaka; uz stvaratelj
	//    20 dima i plamena po stvorenju. Ciklusi dok ih ne bude 6 (MaxNearbyEntities), pa ciklus bez stvaranja.
	{
		TArray<FVector> SpawnFeet;
		int32 Cycles = 0;
		int32 FirstCycle = -1;
		bool bPlacementOk = true;
		bool bParticlesOk = true;
		bool bDelayOk = true;
		FString Where;
		while (Creatures(ZombieCreature).Num() < 6 && Cycles < 30)
		{
			Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
			Entity->Spawner.SpawnDelay = 0;
			const int32 Before = Creatures(ZombieCreature).Num();
			const int32 SpawnedBefore = World->SpawnerSpawnedCount;
			const int32 Smoke = Particles(SmokeParticleKind);
			const int32 Flame = Particles(0);
			Entity->Tick(*World, S);
			Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
			const int32 New = Creatures(ZombieCreature).Num() - Before;
			if (World->SpawnerSpawnedCount > SpawnedBefore)
			{
				SpawnFeet.Add(World->LastCreatureSpawnFeet);
			}
			FirstCycle = FirstCycle < 0 ? New : FirstCycle;
			// Klijentski tick doda po jedan dim i plamen; stvaranje 20 + 20 po stvorenju i 20 oblaka (u nizu dima)
			bParticlesOk &= Particles(0) - Flame == 1 + 20 * New && Particles(SmokeParticleKind) - Smoke == 1 + 40 * New;
			bDelayOk &= New == 0 ? Entity->Spawner.SpawnDelay == 0 : Entity->Spawner.SpawnDelay >= 200 && Entity->Spawner.SpawnDelay < 800;
			Cycles++;
		}
		// Zadnje stvoreno u svakom ciklusu (zadana stopala, prije nego ga UE spusti na pod)
		for (const FVector& Feet : SpawnFeet)
		{
			const double Above = Feet.Z - (S.Z - 0.5);
			const bool bInRoom = FMath::Abs(Feet.X - S.X) <= 4.5 - 0.3 + 1e-3 && FMath::Abs(Feet.Y - S.Y) <= 4.5 - 0.3 + 1e-3;
			const bool bHeight = FMath::IsNearlyEqual(Above, 0.0, 1e-3) || FMath::IsNearlyEqual(Above, 1.0, 1e-3);
			bPlacementOk &= bInRoom && bHeight;
			Where += FString::Printf(TEXT(" (%.2f, %.2f, +%.0f)"), Feet.X - S.X, Feet.Y - S.Y, Above);
		}
		Check(FirstCycle >= 1 && FirstCycle <= 4 && Creatures(ZombieCreature).Num() == 6 && SpawnFeet.Num() > 0 && bPlacementOk && bParticlesOk && bDelayOk,
			FString::Printf(TEXT("mrak: prvi ciklus %d zombija (1-4), %d ciklusa do %d (6); polozaji od stvaratelja%s; cestice %s, kasnjenje %s"),
				FirstCycle, Cycles, Creatures(ZombieCreature).Num(), *Where, bParticlesOk ? TEXT("OK") : TEXT("krivo"), bDelayOk ? TEXT("OK") : TEXT("krivo")));

		Entity->Spawner.SpawnDelay = 0;
		Entity->Tick(*World, S);
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		Check(Creatures(ZombieCreature).Num() == 6 && Entity->Spawner.SpawnDelay >= 200,
			FString::Printf(TEXT("granica: uz 6 zombija ciklus stvori %d (0) i postavi kasnjenje %d (200-799)"),
				Creatures(ZombieCreature).Num() - 6, Entity->Spawner.SpawnDelay));
	}

	// 6. Igrac dalje od 16 blokova: stvaratelj miruje (kasnjenje stoji, nema vrtnje)
	{
		const FVector Home = Player->GetActorLocation();
		Player->SetActorLocation(Home + FVector(20.f * VoxelConstants::BlockSize, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		Entity->Spawner.SpawnDelay = 5;
		Entity->Spawner.Spin = 10.0;
		Entity->Spawner.OSpin = 3.0;
		Entity->Tick(*World, S);
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		const bool bIdle = Entity->Spawner.SpawnDelay == 5 && Entity->Spawner.OSpin == 10.0 && Entity->Spawner.Spin == 10.0;
		Player->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
		Check(bIdle, FString::Printf(TEXT("igrac 20 blokova dalje: kasnjenje %d (5), vrtnja %.1f -> %.1f (10 -> 10)"),
			Entity->Spawner.SpawnDelay, Entity->Spawner.OSpin, Entity->Spawner.Spin));
	}

	// 7. Vrtnja: po ticku 1000 / (kasnjenje klijenta + 200) stupnjeva / 10; prikaz zombija u mjerilu 0.53125 / 1.95
	{
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		Entity->Spawner.SpawnDelay = 1000;
		Entity->Spawner.ClientSpawnDelay = 300;
		Entity->Spawner.Spin = 0.0;
		double Expected = 0.0;
		int32 ClientDelay = 300;
		const int32 Smoke = Particles(SmokeParticleKind);
		const int32 Flame = Particles(0);
		for (int32 Tick = 0; Tick < 10; Tick++)
		{
			CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false))->Tick(*World, S);
			ClientDelay--;
			Expected = FMath::Fmod(Expected + 1000.0 / (ClientDelay + 200.0), 360.0);
		}
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		World->UpdateBlockEntityDisplays();
		const ASpawnerDisplayActor* Display = World->BlockEntityRenderers->GetSpawners().GetActor(S);
		const float Partial = World->GetClock()->GetPartialTick();
		const float ExpectedDegrees = (float)(FMath::Lerp(Entity->Spawner.OSpin, Entity->Spawner.Spin, (double)Partial) * 10.0);
		Check(FMath::IsNearlyEqual(Entity->Spawner.Spin, Expected, 1e-3) && Entity->Spawner.ClientSpawnDelay == 290
			&& Particles(SmokeParticleKind) - Smoke == 10 && Particles(0) - Flame == 10,
			FString::Printf(TEXT("vrtnja nakon 10 tickova: %.3f (%.3f), kasnjenje klijenta %d (290), dim %d i plamen %d (10 i 10)"),
				Entity->Spawner.Spin, Expected, Entity->Spawner.ClientSpawnDelay, Particles(SmokeParticleKind) - Smoke, Particles(0) - Flame));
		Check(Display && Display->GetEntity() == FName(TEXT("zombie")) && Display->GetMeshName() == TEXT("SK_Zombie")
			&& FMath::IsNearlyEqual(Display->GetDisplayScale(), 0.53125f / 1.95f, 1e-4f) && FMath::IsNearlyEqual(Display->GetSpinDegrees(), ExpectedDegrees, 1e-2f),
			FString::Printf(TEXT("prikaz: %s, mesh %s (SK_Zombie), mjerilo %.4f (%.4f), kut %.2f (%.2f)"),
				Display ? *Display->GetEntity().ToString() : TEXT("nema"), Display ? *Display->GetMeshName() : TEXT("-"),
				Display ? Display->GetDisplayScale() : 0.f, 0.53125f / 1.95f, Display ? Display->GetSpinDegrees() : 0.f, ExpectedDegrees));
	}

	// 8. Baklja u sobi: svjetlo blokova vece od 0 svuda u dometu, zombi ne nastaje, a kasnjenje ostaje 0 (pokusava svaki tick)
	for (ACreatureBase* Zombie : Creatures(ZombieCreature))
	{
		Zombie->Destroy();
	}
	const FIntVector Torch = S + FIntVector(2, 0, 0);
	World->PlaceItemAt(Torch, EItemType::Torch, FIntVector(0, 0, 1), FVector(1., 0., 0.));
	{
		int32 Spawned = 0;
		for (int32 Tick = 0; Tick < 20; Tick++)
		{
			Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
			Entity->Spawner.SpawnDelay = 0;
			Entity->Tick(*World, S);
		}
		Spawned = Creatures(ZombieCreature).Num();
		Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
		Check(World->GetBlockTypeAt(Torch) == EBlockType::Torch && Spawned == 0 && Entity->Spawner.SpawnDelay == 0,
			FString::Printf(TEXT("baklja u sobi (svjetlo %d do %d): u 20 tickova zombija %d (0), kasnjenje %d (0)"),
				World->GetBlockLightAt(Torch), World->GetBlockLightAt(S + FIntVector(-4, 4, 0)), Spawned, Entity->Spawner.SpawnDelay));
	}

	// 9. Ovca: pod od trave; uz baklju nastaje samo gdje je svjetlo vece od 8, a bez baklje nigdje
	Fill(S - FIntVector(4, 4, 1), S + FIntVector(4, 4, -1), EBlockType::Grass);
	World->SetBlockType(S.X, S.Y, S.Z - 1, EBlockType::Stone);
	{
		FInventorySlot Held;
		ItemUseOn(S, EItemType::SheepSpawnEgg, FIntVector(0, 0, 1), FVector::ForwardVector, &Held);
		const bool bConsume = Held.IsEmpty();
		int32 Ticks = 0;
		while (Creatures(SheepClass).Num() == 0 && Ticks < 40)
		{
			Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
			Entity->Spawner.SpawnDelay = 0;
			Entity->Tick(*World, S);
			Ticks++;
		}
		bool bRulesOk = Creatures(SheepClass).Num() > 0;
		FString Where;
		for (const ACreatureBase* Sheep : Creatures(SheepClass))
		{
			const FVector Feet = FeetOf(Sheep);
			const FIntVector Cell(FMath::FloorToInt(Feet.X + 0.5), FMath::FloorToInt(Feet.Y + 0.5), FMath::FloorToInt(Feet.Z + 0.5 + 1e-3));
			const int32 Light = World->GetBlockLightAt(Cell);
			bRulesOk &= World->GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) == EBlockType::Grass && Light > 8;
			Where += FString::Printf(TEXT(" (%d, %d) svjetlo %d"), Cell.X - S.X, Cell.Y - S.Y, Light);
		}
		World->UpdateBlockEntityDisplays();
		const ASpawnerDisplayActor* Display = World->BlockEntityRenderers->GetSpawners().GetActor(S);
		Check(bConsume && bRulesOk,
			FString::Printf(TEXT("ovca uz baklju: nakon %d tickova %d ovaca, sve na travi i uz svjetlo > 8:%s"), Ticks, Creatures(SheepClass).Num(), *Where));
		Check(Display && Display->GetEntity() == FName(TEXT("sheep")) && Display->GetMeshName() == TEXT("SKM_Sheep")
			&& FMath::IsNearlyEqual(Display->GetDisplayScale(), 0.53125f / 1.3f, 1e-4f),
			FString::Printf(TEXT("prikaz nakon jajeta ovce: %s, mesh %s (SKM_Sheep), mjerilo %.4f (%.4f)"),
				Display ? *Display->GetEntity().ToString() : TEXT("nema"), Display ? *Display->GetMeshName() : TEXT("-"),
				Display ? Display->GetDisplayScale() : 0.f, 0.53125f / 1.3f));

		for (ACreatureBase* Sheep : Creatures(SheepClass))
		{
			Sheep->Destroy();
		}
		World->SetBlockType(Torch.X, Torch.Y, Torch.Z, EBlockType::Air);
		for (int32 Tick = 0; Tick < 40; Tick++)
		{
			Entity = CastBlockEntity<FSpawnerBlockEntity>(World->GetBlockEntity(S, false));
			Entity->Spawner.SpawnDelay = 0;
			Entity->Tick(*World, S);
		}
		Check(Creatures(SheepClass).Num() == 0 && World->GetBlockLightAt(Torch) == 0,
			FString::Printf(TEXT("ovca u mraku (svjetlo %d): u 40 tickova %d ovaca (0)"), World->GetBlockLightAt(Torch), Creatures(SheepClass).Num()));
	}

	// 10. Jaje na tlu (EntityType.spawn): gornja stranica trave -> stopala na travi; gornja stranica donje ploce -> na
	//     ploci; bocna stranica zida -> na dnu susjedne celije
	{
		const auto EggAt = [&](const FIntVector& Clicked, const FIntVector& Face, double ExpectedFeetZ, const TCHAR* What)
		{
			const TArray<ACreatureBase*> Before = Creatures(SheepClass);
			FInventorySlot Held;
			const bool bUsed = ItemUseOn(Clicked, EItemType::SheepSpawnEgg, Face, FVector::ForwardVector, &Held);
			const bool bConsume = Held.IsEmpty();
			ACreatureBase* Spawned = nullptr;
			for (ACreatureBase* Sheep : Creatures(SheepClass))
			{
				Spawned = Before.Contains(Sheep) ? Spawned : Sheep;
			}
			const FVector Feet = Spawned ? World->LastCreatureSpawnFeet : FVector::ZeroVector;
			const FIntVector Target = Clicked + Face;
			Check(bUsed && bConsume && Spawned && FMath::IsNearlyEqual(Feet.Z, ExpectedFeetZ, 1e-3)
				&& FMath::IsNearlyEqual(Feet.X, (double)Target.X, 1e-3) && FMath::IsNearlyEqual(Feet.Y, (double)Target.Y, 1e-3),
				FString::Printf(TEXT("jaje ovce %s: potroseno %s, stopala %.3f iznad dna celije (%.3f)"), What, bConsume ? TEXT("da") : TEXT("ne"),
					Spawned ? Feet.Z - (Target.Z - 0.5) : -1.0, ExpectedFeetZ - (Target.Z - 0.5)));
			if (Spawned)
			{
				Spawned->Destroy();
			}
		};
		const FIntVector Floor = S + FIntVector(-3, -3, -1);
		EggAt(Floor, FIntVector(0, 0, 1), Floor.Z + 0.5, TEXT("na travu"));
		const FIntVector Slab = S + FIntVector(3, -3, 0);
		World->PlaceBlockAt(Slab, EBlockType::SmoothStoneSlab);
		EggAt(Slab, FIntVector(0, 0, 1), Slab.Z, TEXT("na donju plocu"));
		const FIntVector Wall = S + FIntVector(-5, 0, 1);
		EggAt(Wall, FIntVector(1, 0, 0), Wall.Z - 0.5, TEXT("na bocnu stranicu zida"));
	}

	// 11. Lom dijamantnom krampom: nista ne ispadne, sadrzaj i prikaz nestanu
	{
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		World->DestroyBlockAt(S, true, EItemType::DiamondPickaxe);
		int32 NewDrops = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			NewDrops += Seen.Contains(*It) ? 0 : 1;
		}
		World->UpdateBlockEntityDisplays();
		Check(World->GetBlockTypeAt(S) == EBlockType::Air && NewDrops == 0 && !World->GetBlockEntity(S, false) && !World->BlockEntityRenderers->GetSpawners().GetActor(S),
			FString::Printf(TEXT("lom: ispalo %d (0), sadrzaj %s, prikaz %s"), NewDrops, World->GetBlockEntity(S, false) ? TEXT("ostao") : TEXT("nestao"),
				World->BlockEntityRenderers->GetSpawners().GetActor(S) ? TEXT("ostao") : TEXT("nestao")));
	}

	Finish();
	return 1.f;
}

#endif
