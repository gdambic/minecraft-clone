// Bakar (Docs/PLAN_AllBlocks.md, dio 9a): oksidacija u nasumicnom ticku (ChangeOverTimeBlock.changeOverTime),
// struganje oksidacije i skidanje voska sjekirom (AxeItem.evaluateNewBlockState), vosak od saca
// (HoneycombItem.useOn) i cestice voska i struganja (ParticleUtils.spawnParticlesOnBlockFaces, GlowParticle),
// prepisano iz bytecodea 1.21.11. Bakreni oblici (dio 9b) koriste postojeca ponasanja; pravila druge polovice vrata
// i bakrene skrinje su u ChangeCopperBlock i VoxelWorldContainers.cpp. Testovi su u Tests/CopperTest.cpp i Tests/CopperShapeTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "ToolData.h"

using namespace VoxelGrid;

namespace
{
	/** ChangeOverTimeBlock.changeOverTime: vjerojatnost da blok u nasumicnom ticku uopce pogleda susjede */
	constexpr float WeatheringTickChance = 0.05688889f;

	/** ChangeOverTimeBlock.SCAN_DISTANCE: susjedi do te Manhattanove udaljenosti */
	constexpr int32 WeatheringScanDistance = 4;

	/**
	 * Boja cestice (GlowParticle WaxOnProvider, WaxOffProvider, ScrapeProvider: setColor). Minecraft je mnozi u
	 * prikaznom prostoru, a nas materijal u linearnom, pa se pretvara kao boja spore.
	 */
	FLinearColor DisplayColor(float R, float G, float B)
	{
		return FLinearColor(FMath::Pow(R, 2.2f), FMath::Pow(G, 2.2f), FMath::Pow(B, 2.2f));
	}
}

int32 AVoxelWorld::GetCopperAge(EBlockType Type) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Def && Def->WeatheringAge < 0 && Def->UnwaxedBlock != EBlockType::Air)
	{
		Def = Registry->GetBlockDefinition(Def->UnwaxedBlock);
	}
	return Def ? Def->WeatheringAge : -1;
}

void AVoxelWorld::ChangeCopperBlock(const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* NewDef = Registry ? Registry->GetBlockDefinition(NewType) : nullptr;
	if (!NewDef)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);

	// Sadrzaj bakrene skrinje ostaje (CopperChestBlock.shouldChangedStateKeepBlockEntity: nova vrsta u copper_chests)
	if (Def.Behavior == EBlockBehavior::Chest && Registry->HasBlockTag(NewType, TEXT("copper_chests")))
	{
		if (FBlockEntity* Entity = BlockEntities.Find(Pos))
		{
			Entity->Type = NewType;
		}
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, NewType, NewDef->WithPropertiesOf(Def, State));
	if (Def.Behavior == EBlockBehavior::Chest)
	{
		SyncChestPartner(Pos);
	}
}

void AVoxelWorld::TickWeathering(const FIntVector& Pos, const FBlockDefinition& Def)
{
	// ChangeOverTimeBlock.changeOverTime: s vjerojatnoscu 0.0569 getNextState, pa setBlockAndUpdate
	if (Def.WeatheringNext == EBlockType::Air || BlockTickRandom.FRand() >= WeatheringTickChance)
	{
		return;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}

	// getNextState: blokovi koji oksidiraju (ChangeOverTimeBlock istog enuma, s voskom nisu) do Manhattanove udaljenosti 4.
	// Manje oksidiran susjed zaustavlja promjenu; inace vjerojatnost raste s udjelom vise oksidiranih:
	// ((vise + 1) / (vise + isti + 1))^2 * getChanceModifier
	int32 Same = 0;
	int32 Older = 0;
	for (int32 DX = -WeatheringScanDistance; DX <= WeatheringScanDistance; DX++)
	{
		for (int32 DY = -WeatheringScanDistance; DY <= WeatheringScanDistance; DY++)
		{
			for (int32 DZ = -WeatheringScanDistance; DZ <= WeatheringScanDistance; DZ++)
			{
				const int32 Distance = FMath::Abs(DX) + FMath::Abs(DY) + FMath::Abs(DZ);
				if (Distance == 0 || Distance > WeatheringScanDistance)
				{
					continue;
				}
				const EBlockType Type = GetBlockTypeAt(Pos + FIntVector(DX, DY, DZ));
				const FBlockDefinition* Near = Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
				if (!Near || Near->WeatheringAge < 0)
				{
					continue;
				}
				if (Near->WeatheringAge < Def.WeatheringAge)
				{
					return;
				}
				(Near->WeatheringAge > Def.WeatheringAge ? Older : Same)++;
			}
		}
	}
	const float Ratio = (Older + 1.f) / (Older + Same + 1.f);
	if (BlockTickRandom.FRand() < Ratio * Ratio * Def.WeatheringChance)
	{
		ChangeCopperBlock(Pos, Def, Def.WeatheringNext);
	}
}

bool AVoxelWorld::UseAxeOnCopper(const FIntVector& Pos, EItemType Item)
{
	// AxeItem.evaluateNewBlockState, nakon guljenja: prethodni stupanj oksidacije (item.axe.scrape, dogadaj 3005),
	// inace inacica bez voska (item.axe.wax_off, dogadaj 3004)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def || !UToolDataLibrary::IsCorrectTool(Item, EToolClass::Axe))
	{
		return false;
	}
	if (Def->WeatheringPrevious != EBlockType::Air)
	{
		ChangeCopperBlock(Pos, *Def, Def->WeatheringPrevious);
		PlayEventSoundAt(Pos, TEXT("item.axe.scrape"));
		SpawnCopperParticles(Pos, ECopperParticle::Scrape);
		return true;
	}
	if (Def->UnwaxedBlock != EBlockType::Air)
	{
		ChangeCopperBlock(Pos, *Def, Def->UnwaxedBlock);
		PlayEventSoundAt(Pos, TEXT("item.axe.wax_off"));
		SpawnCopperParticles(Pos, ECopperParticle::WaxOff);
		return true;
	}
	return false;
}

bool AVoxelWorld::ApplyHoneycomb(FIntVector Pos)
{
	// HoneycombItem.useOn: blok iz WAXABLES postane inacica s voskom (withPropertiesOf), dogadaj 3003 (cestice WAX_ON i
	// item.honeycomb.wax_on); bez toga PASS i sace se ne trosi
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def || Def->WaxedBlock == EBlockType::Air)
	{
		return false;
	}
	ChangeCopperBlock(Pos, *Def, Def->WaxedBlock);
	SpawnCopperParticles(Pos, ECopperParticle::WaxOn);
	PlayEventSoundAt(Pos, TEXT("item.honeycomb.wax_on"));
	return true;
}

void AVoxelWorld::SpawnCopperParticles(const FIntVector& Pos, ECopperParticle Kind)
{
	// ParticleUtils.spawnParticlesOnBlockFaces: na svakoj od sest stranica UniformInt(3, 5) cestica. spawnParticleOnFace:
	// srediste + 0.55 po normali stranice, po ostalim osima nasumicno -0.5..0.5; brzina (getRandomSpeedRanges, tri
	// vrijednosti -0.5..0.5) samo po osima stranice
	static const FIntVector Faces[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
	for (const FIntVector& Face : Faces)
	{
		const int32 Count = ParticleRandom.RandRange(3, 5);
		for (int32 Index = 0; Index < Count; Index++)
		{
			const FVector Speed(ParticleRandom.FRandRange(-0.5f, 0.5f), ParticleRandom.FRandRange(-0.5f, 0.5f), ParticleRandom.FRandRange(-0.5f, 0.5f));
			FVector Position(Pos);
			FVector Velocity = FVector::ZeroVector;
			for (int32 Axis = 0; Axis < 3; Axis++)
			{
				if (Face[Axis] == 0)
				{
					Position[Axis] += ParticleRandom.FRandRange(-0.5f, 0.5f);
					Velocity[Axis] = Speed[Axis];
				}
				else
				{
					Position[Axis] += Face[Axis] * 0.55;
				}
			}
			SpawnGlowParticle(Kind, Position, Velocity);
		}
	}
}

void AVoxelWorld::SpawnGlowParticle(ECopperParticle Kind, const FVector& Position, const FVector& Speed)
{
	// GlowParticle: SingleQuadParticle s trenjem 0.96, velicinom * 0.75, bez sudara; Particle(level, x, y, z, 0, 0, 0)
	// izvuce nasumicnu brzinu koju provider zamijeni (setParticleSpeed). Vosak: vodoravno * 0.01 / 2, okomito * 0.01;
	// struganje sve * 0.01. Trajanje 10 + nextInt(30) tickova. Boja po vrsti, struganje jedna od dvije.
	EnsureParticleComponents();
	RandomParticleVelocity(FVector::ZeroVector);
	FBlockParticle Particle;
	Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * 0.5f + 0.5f) * 2.f * 0.75f;
	Particle.Position = Position;
	Particle.PreviousPosition = Position;
	Particle.Friction = 0.96f;
	Particle.Gravity = 0.f;
	Particle.bCollides = false;
	if (Kind == ECopperParticle::Scrape)
	{
		Particle.Color = ParticleRandom.FRand() < 0.5f ? DisplayColor(0.29f, 0.58f, 0.51f) : DisplayColor(0.43f, 0.77f, 0.62f);
		Particle.Velocity = Speed * 0.01;
	}
	else
	{
		Particle.Color = Kind == ECopperParticle::WaxOn ? DisplayColor(0.91f, 0.55f, 0.08f) : DisplayColor(1.f, 0.9f, 1.f);
		Particle.Velocity = FVector(Speed.X * 0.01 / 2.0, Speed.Y * 0.01 / 2.0, Speed.Z * 0.01);
	}
	Particle.Lifetime = 10 + ParticleRandom.RandHelper(30);
	BlockParticles[GlowParticleKind].Add(Particle);
}
