// Stvaratelj i jaja za stvaranje (Docs/PLAN_AllBlocks.md, korak 7, dio 7f): SpawnerBlock, SpawnerBlockEntity,
// BaseSpawner, SpawnerRenderer i SpawnEggItem. Pravila stvaranja ovce i svinje su Animal.checkAnimalSpawnRules, a
// zombija Monster.checkMonsterSpawnRules uz dimenziju Overworld (monster_spawn_block_light_limit 0, svjetlo 0-7).
// Svjetla neba nema (odluka 5), pa vrijedi samo svjetlo blokova. Procitano iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CreatureBase.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Pig.h"
#include "Sheep.h"
#include "SpawnerDisplayActor.h"
#include "Zombie.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** Dimenzija Overworld (dimension_type/overworld.json): monster_spawn_block_light_limit i monster_spawn_light_level 0-7 */
	constexpr int32 GMonsterBlockLightLimit = 0;
	constexpr int32 GMonsterLightTestMax = 7;

	/** Animal.isBrightEnoughToSpawn: getRawBrightness > 8 */
	constexpr int32 GAnimalMinBrightness = 8;

	/** Level.noCollision i AABB.intersects: dodir ploha nije sudar */
	constexpr double GTouchEpsilon = 1e-7;

	/** Minecraftov LevelEvent.PARTICLES_MOBBLOCK_SPAWN: 20 dima i plamena oko stvaratelja */
	constexpr int32 GSpawnerSpawnParticles = 20;

	/** LivingEntity.makePoofParticles: 20 oblaka */
	constexpr int32 GPoofParticles = 20;

	bool StrictlyIntersects(const FBox& A, const FBox& B)
	{
		return A.Min.X < B.Max.X - GTouchEpsilon && A.Max.X > B.Min.X + GTouchEpsilon
			&& A.Min.Y < B.Max.Y - GTouchEpsilon && A.Max.Y > B.Min.Y + GTouchEpsilon
			&& A.Min.Z < B.Max.Z - GTouchEpsilon && A.Max.Z > B.Min.Z + GTouchEpsilon;
	}

	/** Kutija stvorenja iz EntityType.getSpawnAABB: sredina dna na Feet, sirina i visina u blokovima */
	FBox EntityBox(const FVector& Feet, float Width, float Height)
	{
		return FBox(FVector(Feet.X - Width * 0.5, Feet.Y - Width * 0.5, Feet.Z), FVector(Feet.X + Width * 0.5, Feet.Y + Width * 0.5, Feet.Z + Height));
	}

	/** LevelReader.getLightLevelDependentMagicValue uz ambient_light 0: f / (4 - 3f), f = svjetlo / 15 */
	float LightMagicValue(int32 Light)
	{
		const float F = (float)Light / 15.f;
		return F / (4.f - 3.f * F);
	}

	/** RandomSource.nextGaussian (Marsaglia polar, kao java.util.Random) */
	double NextGaussian(FRandomStream& Random)
	{
		double V1, V2, S;
		do
		{
			V1 = 2.0 * Random.GetFraction() - 1.0;
			V2 = 2.0 * Random.GetFraction() - 1.0;
			S = V1 * V1 + V2 * V2;
		}
		while (S >= 1.0 || S == 0.0);
		return V1 * FMath::Sqrt(-2.0 * FMath::Loge(S) / S);
	}

	AVoxelWorld* FindVoxelWorldForSpawner(UWorld* World)
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

// === JAJE I VRSTE ===

const FSpawnEggDefinition* AVoxelWorld::FindSpawnEgg(FName Entity) const
{
	if (!bSpawnEggCacheBuilt)
	{
		if (const UBlockRegistry* Registry = UBlockRegistry::Get(this))
		{
			bSpawnEggCacheBuilt = true;
			for (const FItemDefinition& Def : Registry->GetAllItemDefinitions())
			{
				if (Def.SpawnEgg.IsValid())
				{
					SpawnEggCache.Add(Def.SpawnEgg.Entity, Def.SpawnEgg);
				}
			}
		}
	}
	return SpawnEggCache.Find(Entity);
}

TSubclassOf<ACreatureBase> AVoxelWorld::GetCreatureClass(FName Entity) const
{
	if (Entity == FName(TEXT("zombie")))
	{
		return ZombieClass;
	}
	// Pasivna stvorenja iz MobSpawns (Blueprint s modelom); svinja jos nema BP_Pig
	const UClass* Base = Entity == FName(TEXT("sheep")) ? ASheep::StaticClass() : Entity == FName(TEXT("pig")) ? APig::StaticClass() : nullptr;
	for (const FMobSpawnEntry& Entry : MobSpawns)
	{
		if (Base && Entry.MobClass && Entry.MobClass->IsChildOf(Base))
		{
			return Entry.MobClass;
		}
	}
	return nullptr;
}

bool AVoxelWorld::UseSpawnEgg(const FIntVector& Clicked, EItemType Item, const FIntVector& ClickedFace, bool& bOutConsume)
{
	bOutConsume = false;
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FItemDefinition* ItemDef = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	if (!ItemDef || !ItemDef->SpawnEgg.IsValid())
	{
		return false;
	}
	const FSpawnEggDefinition& Egg = ItemDef->SpawnEgg;

	// SpawnEggItem.useOn: stvaratelj (Spawner) dobije vrstu iz jajeta (setEntityId), jaje se potrosi
	if (BehaviorByType[(uint16)GetBlockTypeAt(Clicked)] == EBlockBehavior::Spawner)
	{
		FBlockEntity* Entity = GetBlockEntity(Clicked);
		if (!Entity)
		{
			return true;
		}
		Entity->Spawner.Entity = Egg.Entity;
		bOutConsume = true;
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] stvaratelj (%d, %d, %d) stvara %s"), Clicked.X, Clicked.Y, Clicked.Z, *Egg.Entity.ToString());
		return true;
	}

	// Inace stvorenje na kliknutom bloku ako mu je kolizija prazna, a na susjedu do kliknute stranice ako nije
	TArray<FBox> ClickedBoxes;
	GetCellCollisionBoxes(Clicked, ClickedBoxes);
	const FIntVector Target = ClickedBoxes.Num() == 0 ? Clicked : Clicked + ClickedFace;
	const bool bOffsetYMore = Target != Clicked && ClickedFace == FIntVector(0, 0, 1);
	const TSubclassOf<ACreatureBase> Class = GetCreatureClass(Egg.Entity);
	if (!Class)
	{
		return true;
	}

	// EntityType.create + getYOffset: kutija stvorenja od vrha celije spusti se do kolizije u celiji (i onoj ispod
	// kad je kliknuta gornja stranica), najvise 1 (2) bloka; stopala su na dnu celije + 1 + pomak
	const FBox Start = EntityBox(FVector(Target.X, Target.Y, Target.Z + 0.5), Egg.Width, Egg.Height);
	double Move = bOffsetYMore ? -2.0 : -1.0;
	TArray<FBox> Boxes;
	GetCellCollisionBoxes(Target, Boxes);
	if (bOffsetYMore)
	{
		GetCellCollisionBoxes(Target - FIntVector(0, 0, 1), Boxes);
	}
	for (const FBox& Box : Boxes)
	{
		const bool bOverlapsXY = Box.Min.X < Start.Max.X - GTouchEpsilon && Box.Max.X > Start.Min.X + GTouchEpsilon
			&& Box.Min.Y < Start.Max.Y - GTouchEpsilon && Box.Max.Y > Start.Min.Y + GTouchEpsilon;
		if (bOverlapsXY && Box.Max.Z <= Start.Min.Z + GTouchEpsilon)
		{
			Move = FMath::Max(Move, Box.Max.Z - Start.Min.Z);
		}
	}
	const double YOffset = 1.0 + Move;
	// snapTo s nasumicnim kutom (Mth.wrapDegrees(random.nextFloat() * 360))
	const float McYaw = FRotator::NormalizeAxis(SpawnerRandom.FRand() * 360.f);
	if (SpawnCreatureAtFeet(Class, FVector(Target.X, Target.Y, Target.Z - 0.5 + YOffset), McYaw))
	{
		bOutConsume = true;
	}
	return true;
}

ACreatureBase* AVoxelWorld::SpawnCreatureAtFeet(TSubclassOf<ACreatureBase> Class, const FVector& Feet, float McYaw)
{
	const ACreatureBase* Defaults = Class ? Class->GetDefaultObject<ACreatureBase>() : nullptr;
	if (!Defaults)
	{
		return nullptr;
	}
	const float HalfHeight = Defaults->GetCapsuleComponent() ? Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	// Minecraftov yRot t gleda u (-sin t, cos t) po (x, z), sto je nas zakret t + 90
	const FVector Location = GetActorLocation() + Feet * BlockSize + FVector(0.f, 0.f, HalfHeight);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	LastCreatureSpawnFeet = Feet;
	return GetWorld()->SpawnActor<ACreatureBase>(Class, Location, FRotator(0.f, McYaw + 90.f, 0.f), Params);
}

// === KOLIZIJA ===

void AVoxelWorld::GetCellCollisionBoxes(const FIntVector& Pos, TArray<FBox>& Out)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->bHasCollision)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);
	TArray<FBox> Local;
	if (Def->StateCollision.IsValidIndex(State))
	{
		for (const FBox& Box : Def->StateCollision[State])
		{
			Local.Add(FBox(Box.Min * BlockSize, Box.Max * BlockSize));
		}
	}
	else
	{
		Local.Add(GetModelShape(*Def, Def->GetStateModel(State)));
	}
	// Isti zakret i pomak kao instanca bloka (stanje), pa natrag u blokove mreze
	const FTransform Transform = GetBlockInstanceTransform(Pos, Type, State);
	const FVector Origin = GetActorLocation();
	for (const FBox& Box : Local)
	{
		const FBox World = Box.TransformBy(Transform);
		Out.Add(FBox((World.Min - Origin) / BlockSize, (World.Max - Origin) / BlockSize));
	}
}

bool AVoxelWorld::IsBoxFreeOfBlocks(const FBox& Box)
{
	TArray<FBox> Boxes;
	for (int32 X = FMath::FloorToInt(Box.Min.X + 0.5); X <= FMath::FloorToInt(Box.Max.X + 0.5); X++)
	{
		for (int32 Y = FMath::FloorToInt(Box.Min.Y + 0.5); Y <= FMath::FloorToInt(Box.Max.Y + 0.5); Y++)
		{
			for (int32 Z = FMath::FloorToInt(Box.Min.Z + 0.5); Z <= FMath::FloorToInt(Box.Max.Z + 0.5); Z++)
			{
				Boxes.Reset();
				GetCellCollisionBoxes(FIntVector(X, Y, Z), Boxes);
				for (const FBox& Other : Boxes)
				{
					if (StrictlyIntersects(Box, Other))
					{
						return false;
					}
				}
			}
		}
	}
	return true;
}

FBox AVoxelWorld::GetCharacterBox(const ACharacter* Character) const
{
	const UCapsuleComponent* Capsule = Character ? Character->GetCapsuleComponent() : nullptr;
	if (!Capsule)
	{
		return FBox(ForceInit);
	}
	const FVector Center = (Character->GetActorLocation() - GetActorLocation()) / BlockSize;
	const FVector Extent(Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleRadius(), Capsule->GetScaledCapsuleHalfHeight());
	return FBox(Center - Extent / BlockSize, Center + Extent / BlockSize);
}

// === TICK STVARATELJA ===

bool AVoxelWorld::IsPlayerNearSpawner(const FIntVector& Pos, int32 Range) const
{
	// Level.hasNearbyAlivePlayer(x + 0.5, y + 0.5, z + 0.5, range): udaljenost do stopala igraca manja od dometa
	const ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!Player)
	{
		return false;
	}
	const FBox Box = GetCharacterBox(Player);
	const FVector Feet(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	return FVector::DistSquared(Feet, FVector(Pos)) < (double)Range * Range;
}

void AVoxelWorld::StepSpawner(const FIntVector& Pos, FBlockEntity& Entity)
{
	// SpawnerBlock.getTicker: Minecraft tickuje stvaratelj na posluzitelju i na klijentu; ovdje oboje jedno za drugim
	const bool bNear = IsPlayerNearSpawner(Pos, Entity.Spawner.RequiredPlayerRange);
	ServerTickSpawner(Pos, Entity.Spawner, bNear);
	ClientTickSpawner(Pos, Entity.Spawner, bNear);
}

void AVoxelWorld::DelaySpawner(FSpawnerData& Spawner)
{
	// BaseSpawner.delay: nextInt(max - min) dodan najmanjem; popis vrsta (spawnPotentials) je prazan, pa vrsta ostaje
	Spawner.SpawnDelay = Spawner.MaxSpawnDelay <= Spawner.MinSpawnDelay
		? Spawner.MinSpawnDelay : Spawner.MinSpawnDelay + SpawnerRandom.RandHelper(Spawner.MaxSpawnDelay - Spawner.MinSpawnDelay);
	// broadcastEvent(1) -> onEventTriggered na klijentu: kasnjenje za vrtnju se vrati na najmanje
	Spawner.ClientSpawnDelay = Spawner.MinSpawnDelay;
}

void AVoxelWorld::ServerTickSpawner(const FIntVector& Pos, FSpawnerData& Spawner, bool bNearPlayer)
{
	if (!bNearPlayer)
	{
		return;
	}
	if (Spawner.SpawnDelay == -1)
	{
		DelaySpawner(Spawner);
	}
	if (Spawner.SpawnDelay > 0)
	{
		Spawner.SpawnDelay--;
		return;
	}

	bool bSpawned = false;
	const FSpawnEggDefinition* Egg = Spawner.Entity.IsNone() ? nullptr : FindSpawnEgg(Spawner.Entity);
	const TSubclassOf<ACreatureBase> Class = Egg ? GetCreatureClass(Spawner.Entity) : nullptr;
	for (int32 Attempt = 0; Attempt < Spawner.SpawnCount; Attempt++)
	{
		// EntityType.by: prazan stvaratelj (ili vrsta koju igra nema) samo dobije novo kasnjenje
		if (!Class)
		{
			DelaySpawner(Spawner);
			return;
		}

		// Polozaj: x + (r - r) * domet + 0.5, y + nextInt(3) - 1, z + (r - r) * domet + 0.5; nasa sredina celije je cijeli broj
		const double DX = (SpawnerRandom.GetFraction() - SpawnerRandom.GetFraction()) * Spawner.SpawnRange;
		const int32 DY = SpawnerRandom.RandHelper(3) - 1;
		const double DZ = (SpawnerRandom.GetFraction() - SpawnerRandom.GetFraction()) * Spawner.SpawnRange;
		const FVector Feet(Pos.X + DX, Pos.Y + DZ, Pos.Z - 0.5 + DY);
		const FBox Box = EntityBox(Feet, Egg->Width, Egg->Height);
		if (!IsBoxFreeOfBlocks(Box))
		{
			continue;
		}
		// BlockPos.containing(polozaj)
		const FIntVector Cell(FMath::FloorToInt(Feet.X + 0.5), FMath::FloorToInt(Feet.Y + 0.5), Pos.Z + DY);
		const int32 Light = GetBlockLightAt(Cell);

		// SpawnPlacements.checkSpawnRules (razlog SPAWNER ne preskace pravila svjetla)
		if (Egg->bFriendly)
		{
			// Animal.checkAnimalSpawnRules: ispod je oznaka animals_spawnable_on (travnati blok) i svjetlo vece od 8
			if (GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) != EBlockType::Grass || Light <= GAnimalMinBrightness)
			{
				continue;
			}
		}
		else
		{
			// Monster.isDarkEnoughToSpawn: svjetlo neba (ovdje 0) > nextInt(32); svjetlo blokova iznad granice 0; pa
			// najvece svjetlo <= monster_spawn_light_level (0-7)
			SpawnerRandom.RandHelper(32);
			if (Light > GMonsterBlockLightLimit)
			{
				continue;
			}
			if (Light > SpawnerRandom.RandHelper(GMonsterLightTestMax + 1))
			{
				continue;
			}
		}

		// Stvorenja iste klase u kocki stvaratelja prosirenoj za domet: na granici se stane do sljedeceg kasnjenja
		const FBox Around(FVector(Pos) - FVector(0.5 + Spawner.SpawnRange), FVector(Pos) + FVector(0.5 + Spawner.SpawnRange));
		int32 Nearby = 0;
		for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
		{
			if (It->GetClass() == Class.Get() && IsValid(*It) && StrictlyIntersects(GetCharacterBox(*It), Around))
			{
				Nearby++;
			}
		}
		if (Nearby >= Spawner.MaxNearbyEntities)
		{
			DelaySpawner(Spawner);
			return;
		}
		const float McYaw = SpawnerRandom.FRand() * 360.f;

		// Mob.checkSpawnRules (PathfinderMob: getWalkTargetValue >= 0): ovca na travi 10, inace svjetlo - 0.5;
		// zombi (Monster) 0.5 - svjetlo
		const float Walk = Egg->bFriendly
			? (GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) == EBlockType::Grass ? 10.f : LightMagicValue(Light) - 0.5f)
			: 0.5f - LightMagicValue(Light);
		if (Walk < 0.f)
		{
			continue;
		}
		// Mob.checkSpawnObstruction: bez tekucine (mora) u kutiji i bez zivog bica koje je sijece
		float SeaSurfaceZ = 0.f;
		const FVector WorldCenter = GetActorLocation() + FVector(Feet.X, Feet.Y, Feet.Z) * BlockSize;
		if (GetSeaSurfaceAt(WorldCenter, SeaSurfaceZ) && WorldCenter.Z < SeaSurfaceZ)
		{
			continue;
		}
		bool bObstructed = false;
		for (TActorIterator<ACharacter> It(GetWorld()); It && !bObstructed; ++It)
		{
			bObstructed = IsValid(*It) && StrictlyIntersects(GetCharacterBox(*It), Box);
		}
		if (bObstructed)
		{
			continue;
		}

		if (!SpawnCreatureAtFeet(Class, Feet, McYaw))
		{
			DelaySpawner(Spawner);
			return;
		}
		SpawnerSpawnedCount++;
		// levelEvent 2004: 20 dima i plamena u kocki 2 x 2 x 2 oko sredine stvaratelja
		for (int32 Index = 0; Index < GSpawnerSpawnParticles; Index++)
		{
			const FVector Position(Pos.X + (ParticleRandom.GetFraction() - 0.5) * 2.0, Pos.Y + (ParticleRandom.GetFraction() - 0.5) * 2.0,
				Pos.Z + (ParticleRandom.GetFraction() - 0.5) * 2.0);
			SpawnBlockParticle(SmokeParticleKind, Position);
			SpawnBlockParticle(0, Position);
		}
		// Mob.spawnAnim
		SpawnPoofParticles(Feet, *Egg);
		bSpawned = true;
	}
	if (bSpawned)
	{
		DelaySpawner(Spawner);
	}
}

void AVoxelWorld::ClientTickSpawner(const FIntVector& Pos, FSpawnerData& Spawner, bool bNearPlayer)
{
	if (!bNearPlayer)
	{
		Spawner.OSpin = Spawner.Spin;
		return;
	}
	// Bez stvorenja za prikaz (prazan stvaratelj) nema ni cestica ni vrtnje
	if (Spawner.Entity.IsNone() || !FindSpawnEgg(Spawner.Entity) || !GetCreatureClass(Spawner.Entity))
	{
		return;
	}
	// Dim i plamen na nasumicnom mjestu unutar celije
	const FVector Position(Pos.X - 0.5 + ParticleRandom.GetFraction(), Pos.Y - 0.5 + ParticleRandom.GetFraction(),
		Pos.Z - 0.5 + ParticleRandom.GetFraction());
	SpawnBlockParticle(SmokeParticleKind, Position);
	SpawnBlockParticle(0, Position);
	if (Spawner.ClientSpawnDelay > 0)
	{
		Spawner.ClientSpawnDelay--;
	}
	Spawner.OSpin = Spawner.Spin;
	Spawner.Spin = FMath::Fmod(Spawner.Spin + (double)(1000.f / ((float)Spawner.ClientSpawnDelay + 200.f)), 360.0);
}

// === CESTICE I PRIKAZ ===

void AVoxelWorld::SpawnPoofParticles(const FVector& Feet, const FSpawnEggDefinition& Egg)
{
	// LivingEntity.makePoofParticles: brzina nextGaussian * 0.02, mjesto getRandomX(1), getRandomY, getRandomZ(1)
	// umanjeno za brzinu * 10
	for (int32 Index = 0; Index < GPoofParticles; Index++)
	{
		const FVector Velocity(NextGaussian(ParticleRandom) * 0.02, NextGaussian(ParticleRandom) * 0.02, NextGaussian(ParticleRandom) * 0.02);
		const double X = Feet.X + Egg.Width * (2.0 * ParticleRandom.GetFraction() - 1.0);
		const double Z = Feet.Z + Egg.Height * ParticleRandom.GetFraction();
		const double Y = Feet.Y + Egg.Width * (2.0 * ParticleRandom.GetFraction() - 1.0);
		// Minecraftov y (visina) je nasa os Z, a z nasa os Y
		SpawnPoofParticle(FVector(X, Y, Z) - FVector(Velocity.X, Velocity.Z, Velocity.Y) * 10.0, FVector(Velocity.X, Velocity.Z, Velocity.Y));
	}
}

void AVoxelWorld::SpawnPoofParticle(const FVector& Position, const FVector& Velocity)
{
	// ExplodeParticle: gravitacija -0.1, trenje 0.9, brzina + (r * 2 - 1) * 0.05, siva r * 0.3 + 0.7, velicina
	// 0.1 * (r * r * 6 + 1), trajanje 16 / (r * 0.8 + 0.2) + 2, slicice dima po starosti (poof.json = smoke.json)
	FBlockParticle Particle;
	Particle.Velocity = FVector(Velocity.X + (ParticleRandom.FRand() * 2.f - 1.f) * 0.05f, Velocity.Y + (ParticleRandom.FRand() * 2.f - 1.f) * 0.05f,
		Velocity.Z + (ParticleRandom.FRand() * 2.f - 1.f) * 0.05f);
	const float Grey = FMath::Pow(ParticleRandom.FRand() * 0.3f + 0.7f, 2.2f);
	Particle.Color = FLinearColor(Grey, Grey, Grey);
	Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * ParticleRandom.FRand() * 6.f + 1.f);
	Particle.Lifetime = (int32)(16.0 / (ParticleRandom.FRand() * 0.8 + 0.2)) + 2;
	Particle.Gravity = -0.1f;
	Particle.Friction = 0.9f;
	Particle.bCollides = true;
	Particle.bGrowIn = false;
	Particle.Position = Position;
	Particle.PreviousPosition = Position;
	BlockParticles[SmokeParticleKind].Add(Particle);
}

void AVoxelWorld::SyncSpawnerDisplays()
{
	const auto Wanted = [this](const FIntVector& Pos, const FBlockEntity* Entity)
	{
		const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
		const EBlockType Type = GetBlockTypeAt(Pos);
		return Chunk && Chunk->bVisualsBuilt && Entity && Entity->Type == Type && BehaviorByType[(uint16)Type] == EBlockBehavior::Spawner
			&& !Entity->Spawner.Entity.IsNone() && FindSpawnEgg(Entity->Spawner.Entity) && GetCreatureClass(Entity->Spawner.Entity);
	};
	const auto Setup = [this](ASpawnerDisplayActor* Actor, const FSpawnerData& Spawner)
	{
		const FSpawnEggDefinition* Egg = FindSpawnEgg(Spawner.Entity);
		Actor->SetCreature(Spawner.Entity, GetCreatureClass(Spawner.Entity), Egg->Width, Egg->Height, BlockSize);
	};
	// SpawnerRenderState.spin = lerp(partial, oSpin, spin) * 10
	const double Partial = FMath::Clamp(FurnaceTickAccumulator / VoxelConstants::TickSeconds, 0.f, 1.f);
	const auto Spin = [Partial](const FSpawnerData& Spawner) { return (float)(FMath::Lerp(Spawner.OSpin, Spawner.Spin, Partial) * 10.0); };

	for (auto It = SpawnerDisplays.CreateIterator(); It; ++It)
	{
		const FBlockEntity* Entity = BlockEntities.Find(It.Key());
		ASpawnerDisplayActor* Actor = It.Value();
		if (!IsValid(Actor) || !Wanted(It.Key(), Entity))
		{
			if (IsValid(Actor))
			{
				Actor->Destroy();
			}
			It.RemoveCurrent();
			continue;
		}
		if (Actor->GetEntity() != Entity->Spawner.Entity)
		{
			Setup(Actor, Entity->Spawner);
		}
		Actor->SetSpinDegrees(Spin(Entity->Spawner));
	}
	for (const TPair<FIntVector, FBlockEntity>& Pair : BlockEntities)
	{
		if (SpawnerDisplays.Contains(Pair.Key) || !Wanted(Pair.Key, &Pair.Value))
		{
			continue;
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		ASpawnerDisplayActor* Actor = GetWorld()->SpawnActor<ASpawnerDisplayActor>(ASpawnerDisplayActor::StaticClass(),
			FTransform(GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z)), Params);
		if (Actor)
		{
			Setup(Actor, Pair.Value.Spawner);
			Actor->SetSpinDegrees(Spin(Pair.Value.Spawner));
			SpawnerDisplays.Add(Pair.Key, Actor);
		}
	}
}

// === TEST ===

/**
 * voxel.spawnertest - provjeri stvaratelj i jaja za stvaranje ([SPAWNER] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelSpawnerTestCmd(
	TEXT("voxel.spawnertest"),
	TEXT("Provjeri dio 7f: stvaratelj (kasnjenje, domet, pravila svjetla, granica stvorenja, vrtnja, cestice) i jaja za stvaranje."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForSpawner(World) : nullptr)
			{
				const float Duration = VoxelWorld->RunSpawnerTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
			}
		}));

float AVoxelWorld::RunSpawnerTest()
{
	ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* SpawnerDef = Registry ? Registry->GetBlockDefinition(EBlockType::Spawner) : nullptr;
	const FItemDefinition* SheepEgg = Registry ? Registry->GetItemDefinition(EItemType::SheepSpawnEgg) : nullptr;
	const FItemDefinition* ZombieEgg = Registry ? Registry->GetItemDefinition(EItemType::ZombieSpawnEgg) : nullptr;
	const TSubclassOf<ACreatureBase> SheepClass = GetCreatureClass(TEXT("sheep"));
	const TSubclassOf<ACreatureBase> ZombieCreature = GetCreatureClass(TEXT("zombie"));
	if (!Player || !Registry || !SpawnerDef || !SheepEgg || !ZombieEgg || !SheepClass || !ZombieCreature)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[SPAWNER] test: nema igraca, registryja, definicija ili klasa ovce i zombija"));
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] test GOTOVO: neuspjelih provjera 1 -> FAIL"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Creatures = [this](TSubclassOf<ACreatureBase> Class)
	{
		TArray<ACreatureBase*> Out;
		for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
		{
			if (It->GetClass() == Class.Get() && IsValid(*It))
			{
				Out.Add(*It);
			}
		}
		return Out;
	};
	const auto FeetOf = [this](const ACharacter* Character)
	{
		const FBox Box = GetCharacterBox(Character);
		return FVector(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	};
	const auto Particles = [this](int32 Kind) { return BlockParticles[Kind].Num(); };
	// Ovce i zombi koje svijet stvori na startu nisu dio testa
	for (const TSubclassOf<ACreatureBase>& Class : { SheepClass, ZombieCreature })
	{
		for (ACreatureBase* Creature : Creatures(Class))
		{
			Creature->Destroy();
		}
	}
	SpawnerRandom.Initialize(7);
	ParticleRandom.Initialize(11);

	// 1. Podaci iz jara: cvrstoca 5 (kopanje 7.5 s), krampa, ne sakriva susjede, svjetlo prolazi, bez plijena; jaja
	{
		TArray<FLootDrop> Drops;
		GetBlockDrops(EBlockType::Spawner, 0, EItemType::DiamondPickaxe, Drops);
		Check(SpawnerDef->Behavior == EBlockBehavior::Spawner && FMath::IsNearlyEqual(SpawnerDef->TimeToDestroy, 7.5f) && SpawnerDef->bRequiresTool
			&& SpawnerDef->ToolClass == EToolClass::Pickaxe && !SpawnerDef->bFullCube && !SpawnerDef->bBlocksLight && Drops.Num() == 0,
			FString::Printf(TEXT("stvaratelj: kopanje %.2f s (7.50), krampa %s, puna kocka %s (ne), zaustavlja svjetlo %s (ne), plijen dijamantnom krampom %d (0)"),
				SpawnerDef->TimeToDestroy, SpawnerDef->ToolClass == EToolClass::Pickaxe && SpawnerDef->bRequiresTool ? TEXT("da") : TEXT("ne"),
				SpawnerDef->bFullCube ? TEXT("da") : TEXT("ne"), SpawnerDef->bBlocksLight ? TEXT("da") : TEXT("ne"), Drops.Num()));
		const FSpawnEggDefinition& S = SheepEgg->SpawnEgg;
		const FSpawnEggDefinition& Z = ZombieEgg->SpawnEgg;
		Check(S.Entity == FName(TEXT("sheep")) && FMath::IsNearlyEqual(S.Width, 0.9f) && FMath::IsNearlyEqual(S.Height, 1.3f) && S.bFriendly
			&& Z.Entity == FName(TEXT("zombie")) && FMath::IsNearlyEqual(Z.Width, 0.6f) && FMath::IsNearlyEqual(Z.Height, 1.95f) && !Z.bFriendly,
			FString::Printf(TEXT("jaja: %s %.2f x %.2f %s (sheep 0.90 x 1.30 creature), %s %.2f x %.2f %s (zombie 0.60 x 1.95 monster)"),
				*S.Entity.ToString(), S.Width, S.Height, S.bFriendly ? TEXT("prijateljsko") : TEXT("cudoviste"),
				*Z.Entity.ToString(), Z.Width, Z.Height, Z.bFriendly ? TEXT("prijateljsko") : TEXT("cudoviste")));
	}

	// Poligon: zatvorena kamena soba nad igracem (unutra 9 x 9 x 3, bez svjetla), stvaratelj na sredini poda
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector S(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 8, WorldMaxZ - 6));
	const auto Fill = [this](const FIntVector& Min, const FIntVector& Max, EBlockType Type)
	{
		for (int32 X = Min.X; X <= Max.X; X++)
		{
			for (int32 Y = Min.Y; Y <= Max.Y; Y++)
			{
				for (int32 Z = Min.Z; Z <= Max.Z; Z++)
				{
					SetBlockType(X, Y, Z, Type);
				}
			}
		}
	};
	Fill(S - FIntVector(5, 5, 1), S + FIntVector(5, 5, 3), EBlockType::Stone);
	Fill(S - FIntVector(4, 4, 0), S + FIntVector(4, 4, 2), EBlockType::Air);
	PlaceBlockAt(S, EBlockType::Spawner);
	int32 InteriorLight = 0;
	for (int32 X = -4; X <= 4; X++)
	{
		for (int32 Y = -4; Y <= 4; Y++)
		{
			InteriorLight = FMath::Max(InteriorLight, GetBlockLightAt(S + FIntVector(X, Y, 0)));
		}
	}
	FBlockEntity* Entity = GetBlockEntity(S, false);
	Check(GetBlockTypeAt(S) == EBlockType::Spawner && Entity && Entity->Spawner.Entity.IsNone() && Entity->Spawner.SpawnDelay == 20 && InteriorLight == 0,
		FString::Printf(TEXT("postavljen stvaratelj ima sadrzaj: vrsta %s (nema), kasnjenje %d (20); najjace svjetlo u sobi %d (0); udaljenost do igraca %.1f"),
			Entity ? *Entity->Spawner.Entity.ToString() : TEXT("-"), Entity ? Entity->Spawner.SpawnDelay : -1, InteriorLight,
			FVector::Dist(FeetOf(Player), FVector(S))));
	if (!Entity)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] test GOTOVO: neuspjelih provjera %d -> FAIL"), Failures);
		return 0.f;
	}

	// 2. Prazan stvaratelj: 20 tickova odbrojava, u 21. dobije novo kasnjenje 200-799; nista ne nastane, nema cestica
	{
		const int32 SpawnedBefore = SpawnerSpawnedCount;
		const int32 SmokeBefore = Particles(SmokeParticleKind);
		for (int32 Tick = 0; Tick < 21; Tick++)
		{
			StepSpawner(S, *GetBlockEntity(S, false));
		}
		Entity = GetBlockEntity(S, false);
		SyncSpawnerDisplays();
		Check(SpawnerSpawnedCount == SpawnedBefore && Entity->Spawner.SpawnDelay >= 200 && Entity->Spawner.SpawnDelay < 800
			&& Particles(SmokeParticleKind) == SmokeBefore && !SpawnerDisplays.Contains(S),
			FString::Printf(TEXT("prazan nakon 21 ticka: stvoreno %d (0), kasnjenje %d (200-799), novih cestica %d (0), prikaz %s (nema)"),
				SpawnerSpawnedCount - SpawnedBefore, Entity->Spawner.SpawnDelay, Particles(SmokeParticleKind) - SmokeBefore,
				SpawnerDisplays.Contains(S) ? TEXT("ima") : TEXT("nema")));
	}

	// 3. Jaje zombija na stvaratelju zada vrstu i potrosi se; kasnjenje se ne mijenja. Kamen nije jaje.
	{
		const int32 DelayBefore = Entity->Spawner.SpawnDelay;
		bool bConsume = false;
		const bool bUsed = UseSpawnEgg(S, EItemType::ZombieSpawnEgg, FIntVector(0, 0, 1), bConsume);
		bool bStoneConsume = false;
		const bool bStone = UseSpawnEgg(S, EItemType::Stone, FIntVector(0, 0, 1), bStoneConsume);
		Entity = GetBlockEntity(S, false);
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
			DelaySpawner(Probe);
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
			Entity = GetBlockEntity(S, false);
			Entity->Spawner.SpawnDelay = 0;
			const int32 Before = Creatures(ZombieCreature).Num();
			const int32 SpawnedBefore = SpawnerSpawnedCount;
			const int32 Smoke = Particles(SmokeParticleKind);
			const int32 Flame = Particles(0);
			StepSpawner(S, *Entity);
			Entity = GetBlockEntity(S, false);
			const int32 New = Creatures(ZombieCreature).Num() - Before;
			if (SpawnerSpawnedCount > SpawnedBefore)
			{
				SpawnFeet.Add(LastCreatureSpawnFeet);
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
		StepSpawner(S, *Entity);
		Entity = GetBlockEntity(S, false);
		Check(Creatures(ZombieCreature).Num() == 6 && Entity->Spawner.SpawnDelay >= 200,
			FString::Printf(TEXT("granica: uz 6 zombija ciklus stvori %d (0) i postavi kasnjenje %d (200-799)"),
				Creatures(ZombieCreature).Num() - 6, Entity->Spawner.SpawnDelay));
	}

	// 6. Igrac dalje od 16 blokova: stvaratelj miruje (kasnjenje stoji, nema vrtnje)
	{
		const FVector Home = Player->GetActorLocation();
		Player->SetActorLocation(Home + FVector(20.f * BlockSize, 0.f, 0.f), false, nullptr, ETeleportType::TeleportPhysics);
		Entity = GetBlockEntity(S, false);
		Entity->Spawner.SpawnDelay = 5;
		Entity->Spawner.Spin = 10.0;
		Entity->Spawner.OSpin = 3.0;
		StepSpawner(S, *Entity);
		Entity = GetBlockEntity(S, false);
		const bool bIdle = Entity->Spawner.SpawnDelay == 5 && Entity->Spawner.OSpin == 10.0 && Entity->Spawner.Spin == 10.0;
		Player->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
		Check(bIdle, FString::Printf(TEXT("igrac 20 blokova dalje: kasnjenje %d (5), vrtnja %.1f -> %.1f (10 -> 10)"),
			Entity->Spawner.SpawnDelay, Entity->Spawner.OSpin, Entity->Spawner.Spin));
	}

	// 7. Vrtnja: po ticku 1000 / (kasnjenje klijenta + 200) stupnjeva / 10; prikaz zombija u mjerilu 0.53125 / 1.95
	{
		Entity = GetBlockEntity(S, false);
		Entity->Spawner.SpawnDelay = 1000;
		Entity->Spawner.ClientSpawnDelay = 300;
		Entity->Spawner.Spin = 0.0;
		double Expected = 0.0;
		int32 ClientDelay = 300;
		const int32 Smoke = Particles(SmokeParticleKind);
		const int32 Flame = Particles(0);
		for (int32 Tick = 0; Tick < 10; Tick++)
		{
			StepSpawner(S, *GetBlockEntity(S, false));
			ClientDelay--;
			Expected = FMath::Fmod(Expected + 1000.0 / (ClientDelay + 200.0), 360.0);
		}
		Entity = GetBlockEntity(S, false);
		SyncSpawnerDisplays();
		const ASpawnerDisplayActor* Display = SpawnerDisplays.FindRef(S);
		const float Partial = FMath::Clamp(FurnaceTickAccumulator / VoxelConstants::TickSeconds, 0.f, 1.f);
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
	PlaceItemAt(Torch, EItemType::Torch, FIntVector(0, 0, 1), FVector(1., 0., 0.));
	{
		int32 Spawned = 0;
		for (int32 Tick = 0; Tick < 20; Tick++)
		{
			Entity = GetBlockEntity(S, false);
			Entity->Spawner.SpawnDelay = 0;
			StepSpawner(S, *Entity);
		}
		Spawned = Creatures(ZombieCreature).Num();
		Entity = GetBlockEntity(S, false);
		Check(GetBlockTypeAt(Torch) == EBlockType::Torch && Spawned == 0 && Entity->Spawner.SpawnDelay == 0,
			FString::Printf(TEXT("baklja u sobi (svjetlo %d do %d): u 20 tickova zombija %d (0), kasnjenje %d (0)"),
				GetBlockLightAt(Torch), GetBlockLightAt(S + FIntVector(-4, 4, 0)), Spawned, Entity->Spawner.SpawnDelay));
	}

	// 9. Ovca: pod od trave; uz baklju nastaje samo gdje je svjetlo vece od 8, a bez baklje nigdje
	Fill(S - FIntVector(4, 4, 1), S + FIntVector(4, 4, -1), EBlockType::Grass);
	SetBlockType(S.X, S.Y, S.Z - 1, EBlockType::Stone);
	{
		bool bConsume = false;
		UseSpawnEgg(S, EItemType::SheepSpawnEgg, FIntVector(0, 0, 1), bConsume);
		int32 Ticks = 0;
		while (Creatures(SheepClass).Num() == 0 && Ticks < 40)
		{
			Entity = GetBlockEntity(S, false);
			Entity->Spawner.SpawnDelay = 0;
			StepSpawner(S, *Entity);
			Ticks++;
		}
		bool bRulesOk = Creatures(SheepClass).Num() > 0;
		FString Where;
		for (const ACreatureBase* Sheep : Creatures(SheepClass))
		{
			const FVector Feet = FeetOf(Sheep);
			const FIntVector Cell(FMath::FloorToInt(Feet.X + 0.5), FMath::FloorToInt(Feet.Y + 0.5), FMath::FloorToInt(Feet.Z + 0.5 + 1e-3));
			const int32 Light = GetBlockLightAt(Cell);
			bRulesOk &= GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) == EBlockType::Grass && Light > 8;
			Where += FString::Printf(TEXT(" (%d, %d) svjetlo %d"), Cell.X - S.X, Cell.Y - S.Y, Light);
		}
		SyncSpawnerDisplays();
		const ASpawnerDisplayActor* Display = SpawnerDisplays.FindRef(S);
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
		SetBlockType(Torch.X, Torch.Y, Torch.Z, EBlockType::Air);
		for (int32 Tick = 0; Tick < 40; Tick++)
		{
			Entity = GetBlockEntity(S, false);
			Entity->Spawner.SpawnDelay = 0;
			StepSpawner(S, *Entity);
		}
		Check(Creatures(SheepClass).Num() == 0 && GetBlockLightAt(Torch) == 0,
			FString::Printf(TEXT("ovca u mraku (svjetlo %d): u 40 tickova %d ovaca (0)"), GetBlockLightAt(Torch), Creatures(SheepClass).Num()));
	}

	// 10. Jaje na tlu (EntityType.spawn): gornja stranica trave -> stopala na travi; gornja stranica donje ploce -> na
	//     ploci; bocna stranica zida -> na dnu susjedne celije
	{
		const auto EggAt = [&](const FIntVector& Clicked, const FIntVector& Face, double ExpectedFeetZ, const TCHAR* What)
		{
			const TArray<ACreatureBase*> Before = Creatures(SheepClass);
			bool bConsume = false;
			const bool bUsed = UseSpawnEgg(Clicked, EItemType::SheepSpawnEgg, Face, bConsume);
			ACreatureBase* Spawned = nullptr;
			for (ACreatureBase* Sheep : Creatures(SheepClass))
			{
				Spawned = Before.Contains(Sheep) ? Spawned : Sheep;
			}
			const FVector Feet = Spawned ? LastCreatureSpawnFeet : FVector::ZeroVector;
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
		PlaceBlockAt(Slab, EBlockType::SmoothStoneSlab);
		EggAt(Slab, FIntVector(0, 0, 1), Slab.Z, TEXT("na donju plocu"));
		const FIntVector Wall = S + FIntVector(-5, 0, 1);
		EggAt(Wall, FIntVector(1, 0, 0), Wall.Z - 0.5, TEXT("na bocnu stranicu zida"));
	}

	// 11. Lom dijamantnom krampom: nista ne ispadne, sadrzaj i prikaz nestanu
	{
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		DestroyBlockAt(S, true, EItemType::DiamondPickaxe);
		int32 NewDrops = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			NewDrops += Seen.Contains(*It) ? 0 : 1;
		}
		SyncSpawnerDisplays();
		Check(GetBlockTypeAt(S) == EBlockType::Air && NewDrops == 0 && !GetBlockEntity(S, false) && !SpawnerDisplays.Contains(S),
			FString::Printf(TEXT("lom: ispalo %d (0), sadrzaj %s, prikaz %s"), NewDrops, GetBlockEntity(S, false) ? TEXT("ostao") : TEXT("nestao"),
				SpawnerDisplays.Contains(S) ? TEXT("ostao") : TEXT("nestao")));
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[SPAWNER] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.f;
}
