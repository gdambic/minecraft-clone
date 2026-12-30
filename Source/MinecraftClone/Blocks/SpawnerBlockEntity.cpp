// Stvaratelj (Docs/PLAN_AllBlocks.md, korak 7, dio 7f; Docs/PLAN_Refactoring.md, korak 8): SpawnerBlockEntity i
// BaseSpawner (serverTick, clientTick, delay). Pravila stvaranja ovce i svinje su Animal.checkAnimalSpawnRules, a
// zombija Monster.checkMonsterSpawnRules uz dimenziju Overworld (monster_spawn_block_light_limit 0, svjetlo 0-7).
// Svjetla neba nema (odluka 5), pa vrijedi samo svjetlo blokova. Procitano iz bytecodea 1.21.11. Jaje, stvaranje
// stvorenja i prikaz u kavezu su u VoxelWorldSpawner.cpp, test je Tests/SpawnerTest.cpp.

#include "BlockEntity.h"
#include "BlockDefinition.h"
#include "VoxelLevel.h"
#include "EntityType.h"

namespace
{
	/** Dimenzija Overworld (dimension_type/overworld.json): monster_spawn_block_light_limit i monster_spawn_light_level 0-7 */
	constexpr int32 GMonsterBlockLightLimit = 0;
	constexpr int32 GMonsterLightTestMax = 7;

	/** Animal.isBrightEnoughToSpawn: getRawBrightness > 8 */
	constexpr int32 GAnimalMinBrightness = 8;

	/** Kutija stvorenja iz EntityType.getSpawnAABB: sredina dna na Feet, sirina i visina u blokovima */
	FBox SpawnBox(const FVector& Feet, float Width, float Height)
	{
		return FBox(FVector(Feet.X - Width * 0.5, Feet.Y - Width * 0.5, Feet.Z), FVector(Feet.X + Width * 0.5, Feet.Y + Width * 0.5, Feet.Z + Height));
	}

	/** LevelReader.getLightLevelDependentMagicValue uz ambient_light 0: f / (4 - 3f), f = svjetlo / 15 */
	float LightMagicValue(int32 Light)
	{
		const float F = (float)Light / 15.f;
		return F / (4.f - 3.f * F);
	}
}

bool FSpawnerBlockEntity::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos)
{
	// Level.hasNearbyAlivePlayer(x + 0.5, y + 0.5, z + 0.5, range); nasa sredina celije je cijeli broj
	const bool bNear = Level.HasNearbyAlivePlayer(FVector(Pos), Spawner.RequiredPlayerRange);
	Spawner.ServerTick(Level, Pos, bNear);
	Spawner.ClientTick(Level, Pos, bNear);
	return true;
}

void FSpawnerData::Delay(FRandomStream& Random)
{
	// nextInt(max - min) dodan najmanjem; popis vrsta (spawnPotentials) je prazan, pa vrsta ostaje
	SpawnDelay = MaxSpawnDelay <= MinSpawnDelay ? MinSpawnDelay : MinSpawnDelay + Random.RandHelper(MaxSpawnDelay - MinSpawnDelay);
	// broadcastEvent(1) -> onEventTriggered na klijentu: kasnjenje za vrtnju se vrati na najmanje
	ClientSpawnDelay = MinSpawnDelay;
}

void FSpawnerData::ServerTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bNearPlayer)
{
	if (!bNearPlayer)
	{
		return;
	}
	FRandomStream& Random = Level.GetSpawnerRandom();
	if (SpawnDelay == -1)
	{
		Delay(Random);
	}
	if (SpawnDelay > 0)
	{
		SpawnDelay--;
		return;
	}

	bool bSpawned = false;
	const FEntityTypeDefinition* Type = Entity.IsNone() ? nullptr : Level.GetEntityType(Entity);
	const bool bHasClass = Type && Level.HasCreatureClass(Entity);
	for (int32 Attempt = 0; Attempt < SpawnCount; Attempt++)
	{
		// EntityType.by: prazan stvaratelj (ili vrsta koju igra nema) samo dobije novo kasnjenje
		if (!bHasClass)
		{
			Delay(Random);
			return;
		}

		// Polozaj: x + (r - r) * domet + 0.5, y + nextInt(3) - 1, z + (r - r) * domet + 0.5; nasa sredina celije je cijeli broj
		// Java racuna slijeva nadesno; C++ redoslijed operanada nije odreden, pa je svaki poziv zaseban
		const double X1 = Random.GetFraction();
		const double X2 = Random.GetFraction();
		const int32 DY = Random.RandHelper(3) - 1;
		const double Z1 = Random.GetFraction();
		const double Z2 = Random.GetFraction();
		const double DX = (X1 - X2) * SpawnRange;
		const double DZ = (Z1 - Z2) * SpawnRange;
		const FVector Feet(Pos.X + DX, Pos.Y + DZ, Pos.Z - 0.5 + DY);
		const FBox Box = SpawnBox(Feet, Type->Width, Type->Height);
		if (!Level.NoCollision(Box))
		{
			continue;
		}
		// BlockPos.containing(polozaj)
		const FIntVector Cell(FMath::FloorToInt(Feet.X + 0.5), FMath::FloorToInt(Feet.Y + 0.5), Pos.Z + DY);
		const int32 Light = Level.GetBlockLightAt(Cell);

		// SpawnPlacements.checkSpawnRules (razlog SPAWNER ne preskace pravila svjetla)
		if (Type->bFriendly)
		{
			// Animal.checkAnimalSpawnRules: ispod je oznaka animals_spawnable_on (travnati blok) i svjetlo vece od 8
			if (Level.GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) != EBlockType::Grass || Light <= GAnimalMinBrightness)
			{
				continue;
			}
		}
		else
		{
			// Monster.isDarkEnoughToSpawn: svjetlo neba (ovdje 0) > nextInt(32); svjetlo blokova iznad granice 0; pa
			// najvece svjetlo <= monster_spawn_light_level (0-7)
			Random.RandHelper(32);
			if (Light > GMonsterBlockLightLimit)
			{
				continue;
			}
			if (Light > Random.RandHelper(GMonsterLightTestMax + 1))
			{
				continue;
			}
		}

		// Stvorenja iste vrste u kocki stvaratelja prosirenoj za domet: na granici se stane do sljedeceg kasnjenja
		const FBox Around(FVector(Pos) - FVector(0.5 + SpawnRange), FVector(Pos) + FVector(0.5 + SpawnRange));
		if (Level.CountCreatures(Entity, Around) >= MaxNearbyEntities)
		{
			Delay(Random);
			return;
		}
		const float McYaw = Random.FRand() * 360.f;

		// Mob.checkSpawnRules (PathfinderMob: getWalkTargetValue >= 0): ovca na travi 10, inace svjetlo - 0.5;
		// zombi (Monster) 0.5 - svjetlo
		const float Walk = Type->bFriendly
			? (Level.GetBlockTypeAt(Cell - FIntVector(0, 0, 1)) == EBlockType::Grass ? 10.f : LightMagicValue(Light) - 0.5f)
			: 0.5f - LightMagicValue(Light);
		if (Walk < 0.f)
		{
			continue;
		}
		// Mob.checkSpawnObstruction: bez tekucine (mora) u kutiji i bez zivog bica koje je sijece
		if (!Level.IsSpawnUnobstructed(Feet, Box))
		{
			continue;
		}

		if (!Level.SpawnCreature(Entity, Feet, McYaw))
		{
			Delay(Random);
			return;
		}
		// levelEvent 2004 i Mob.spawnAnim
		Level.PlaySpawnerSpawnEffects(Pos, Feet, Entity);
		bSpawned = true;
	}
	if (bSpawned)
	{
		Delay(Random);
	}
}

void FSpawnerData::ClientTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, bool bNearPlayer)
{
	if (!bNearPlayer)
	{
		OSpin = Spin;
		return;
	}
	// Bez stvorenja za prikaz (prazan stvaratelj) nema ni cestica ni vrtnje
	if (Entity.IsNone() || !Level.GetEntityType(Entity) || !Level.HasCreatureClass(Entity))
	{
		return;
	}
	// Dim i plamen na nasumicnom mjestu unutar celije
	FRandomStream& Random = Level.GetParticleRandom();
	const FVector Position(Pos.X - 0.5 + Random.GetFraction(), Pos.Y - 0.5 + Random.GetFraction(), Pos.Z - 0.5 + Random.GetFraction());
	Level.AddParticle(SmokeParticleKind, Position);
	Level.AddParticle(FlameParticleKind, Position);
	if (ClientSpawnDelay > 0)
	{
		ClientSpawnDelay--;
	}
	OSpin = Spin;
	Spin = FMath::Fmod(Spin + (double)(1000.f / ((float)ClientSpawnDelay + 200.f)), 360.0);
}
