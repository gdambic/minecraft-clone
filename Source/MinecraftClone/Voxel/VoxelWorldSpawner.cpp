// Stvaratelj i jaja za stvaranje (Docs/PLAN_AllBlocks.md, korak 7, dio 7f): SpawnerBlock, SpawnerBlockEntity,
// BaseSpawner, SpawnerRenderer i SpawnEggItem. Pravila stvaranja ovce i svinje su Animal.checkAnimalSpawnRules, a
// zombija Monster.checkMonsterSpawnRules uz dimenziju Overworld (monster_spawn_block_light_limit 0, svjetlo 0-7).
// Svjetla neba nema (odluka 5), pa vrijedi samo svjetlo blokova. Procitano iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "CreatureBase.h"
#include "Pig.h"
#include "Sheep.h"
#include "SpawnerDisplayActor.h"
#include "Zombie.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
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
