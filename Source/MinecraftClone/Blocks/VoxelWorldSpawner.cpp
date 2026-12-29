// Stvaratelj i jaja za stvaranje (Docs/PLAN_AllBlocks.md, korak 7, dio 7f): ono sto BaseSpawner trazi od svijeta
// (kolizija, stvorenja u blizini, stvaranje), SpawnerRenderer i SpawnEggItem. Sam BaseSpawner je u
// SpawnerBlockEntity.cpp. Procitano iz bytecodea 1.21.11.

#include "VoxelWorld.h"
#include "GameClockSubsystem.h"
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
		if (Registry)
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

bool AVoxelWorld::HasCreatureClass(FName Entity) const
{
	return GetCreatureClass(Entity) != nullptr;
}

bool AVoxelWorld::UseSpawnEgg(const FIntVector& Clicked, EItemType Item, const FIntVector& ClickedFace, bool& bOutConsume)
{
	bOutConsume = false;
	const FItemDefinition* ItemDef = Registry && Item != EItemType::None ? Registry->GetItemDefinition(Item) : nullptr;
	if (!ItemDef || !ItemDef->SpawnEgg.IsValid())
	{
		return false;
	}
	const FSpawnEggDefinition& Egg = ItemDef->SpawnEgg;

	// SpawnEggItem.useOn: stvaratelj (Spawner) dobije vrstu iz jajeta (setEntityId), jaje se potrosi
	if (BehaviorByType[(uint16)GetBlockTypeAt(Clicked)] == EBlockBehavior::Spawner)
	{
		FSpawnerBlockEntity* Entity = CastBlockEntity<FSpawnerBlockEntity>(GetBlockEntity(Clicked));
		if (!Entity)
		{
			return true;
		}
		Entity->Spawner.Entity = Egg.Entity;
		Entity->SetChanged(*this, Clicked);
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

bool AVoxelWorld::NoCollision(const FBox& Box)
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

// === STVARANJE IZ STVARATELJA ===

bool AVoxelWorld::HasNearbyAlivePlayer(const FVector& Center, double Range) const
{
	// Level.hasNearbyAlivePlayer: udaljenost do stopala igraca manja od dometa
	const ACharacter* Player = Cast<ACharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	if (!Player)
	{
		return false;
	}
	const FBox Box = GetCharacterBox(Player);
	const FVector Feet(Box.GetCenter().X, Box.GetCenter().Y, Box.Min.Z);
	return FVector::DistSquared(Feet, Center) < Range * Range;
}

int32 AVoxelWorld::CountCreatures(FName Entity, const FBox& Box)
{
	const TSubclassOf<ACreatureBase> Class = GetCreatureClass(Entity);
	int32 Count = 0;
	for (TActorIterator<ACreatureBase> It(GetWorld()); Class && It; ++It)
	{
		if (It->GetClass() == Class.Get() && IsValid(*It) && StrictlyIntersects(GetCharacterBox(*It), Box))
		{
			Count++;
		}
	}
	return Count;
}

bool AVoxelWorld::IsSpawnUnobstructed(const FVector& Feet, const FBox& Box)
{
	// Bez tekucine (mora) na stopalima i bez zivog bica koje sijece kutiju
	float SeaSurfaceZ = 0.f;
	const FVector WorldFeet = GetActorLocation() + Feet * BlockSize;
	if (GetSeaSurfaceAt(WorldFeet, SeaSurfaceZ) && WorldFeet.Z < SeaSurfaceZ)
	{
		return false;
	}
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		if (IsValid(*It) && StrictlyIntersects(GetCharacterBox(*It), Box))
		{
			return false;
		}
	}
	return true;
}

bool AVoxelWorld::SpawnCreature(FName Entity, const FVector& Feet, float McYaw)
{
	const TSubclassOf<ACreatureBase> Class = GetCreatureClass(Entity);
	return Class && SpawnCreatureAtFeet(Class, Feet, McYaw) != nullptr;
}

void AVoxelWorld::PlaySpawnerSpawnEffects(const FIntVector& Pos, const FVector& Feet, FName Entity)
{
	SpawnerSpawnedCount++;
	// levelEvent 2004: 20 dima i plamena u kocki 2 x 2 x 2 oko sredine stvaratelja
	for (int32 Index = 0; Index < GSpawnerSpawnParticles; Index++)
	{
		const FVector Position(Pos.X + (ParticleRandom.GetFraction() - 0.5) * 2.0, Pos.Y + (ParticleRandom.GetFraction() - 0.5) * 2.0,
			Pos.Z + (ParticleRandom.GetFraction() - 0.5) * 2.0);
		AddParticle(SmokeParticleKind, Position);
		AddParticle(FlameParticleKind, Position);
	}
	// Mob.spawnAnim
	if (const FSpawnEggDefinition* Egg = FindSpawnEgg(Entity))
	{
		SpawnPoofParticles(Feet, *Egg);
	}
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

void AVoxelWorld::UpdateSpawnerDisplay(const FIntVector& Pos)
{
	const TUniquePtr<FBlockEntity>* Found = BlockEntities.Find(Pos);
	const FSpawnerBlockEntity* Entity = Found ? CastBlockEntity<FSpawnerBlockEntity>(Found->Get()) : nullptr;
	const FVoxelChunk* Chunk = FindChunk(GridToChunk(Pos));
	const FSpawnEggDefinition* Egg = Entity && !Entity->Spawner.Entity.IsNone() ? FindSpawnEgg(Entity->Spawner.Entity) : nullptr;
	const TSubclassOf<ACreatureBase> Class = Egg ? GetCreatureClass(Entity->Spawner.Entity) : nullptr;
	const bool bShow = Chunk && Chunk->bVisualsBuilt && Entity && Entity->Type == GetBlockTypeAt(Pos) && Class;
	TObjectPtr<ASpawnerDisplayActor>* Existing = SpawnerDisplays.Find(Pos);
	ASpawnerDisplayActor* Actor = Existing && IsValid(*Existing) ? Existing->Get() : nullptr;
	if (!bShow)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		SpawnerDisplays.Remove(Pos);
		return;
	}
	if (!Actor)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Actor = GetWorld()->SpawnActor<ASpawnerDisplayActor>(ASpawnerDisplayActor::StaticClass(), FTransform(GridToWorld(Pos.X, Pos.Y, Pos.Z)), Params);
		if (!Actor)
		{
			return;
		}
		SpawnerDisplays.Add(Pos, Actor);
	}
	if (Actor->GetEntity() != Entity->Spawner.Entity)
	{
		Actor->SetCreature(Entity->Spawner.Entity, Class, Egg->Width, Egg->Height, BlockSize);
	}
}
