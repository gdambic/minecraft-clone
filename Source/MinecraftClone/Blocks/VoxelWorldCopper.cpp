// Bakar (Docs/PLAN_AllBlocks.md, dio 9a): oksidacija u nasumicnom ticku (ChangeOverTimeBlock.changeOverTime) i
// cestice voska i struganja (ParticleUtils.spawnParticlesOnBlockFaces, GlowParticle); sjekira i sace su ponasanja
// predmeta (FAxeItem, FHoneycombItem),
// prepisano iz bytecodea 1.21.11. Bakreni oblici (dio 9b) koriste postojeca ponasanja; pravila druge polovice vrata
// i bakrene skrinje su u ChangeCopperBlock i VoxelWorldContainers.cpp. Testovi su u Tests/CopperTest.cpp i Tests/CopperShapeTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockParticleComponent.h"
#include "CopperBlock.h"
#include "BlockRegistry.h"

using namespace VoxelGrid;

namespace
{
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
	return Registry ? Registry->GetCopperAge(Type) : -1;
}

void AVoxelWorld::ChangeCopperBlock(const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType)
{
	WeatheringCopper::ChangeBlock(*this, Pos, Def, NewType);
}

void AVoxelWorld::SpawnCopperParticles(const FIntVector& Pos, ECopperParticle Kind)
{
	FRandomStream& ParticleRandom = Particles->GetRandom();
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
	FRandomStream& ParticleRandom = Particles->GetRandom();
	// GlowParticle: SingleQuadParticle s trenjem 0.96, velicinom * 0.75, bez sudara; Particle(level, x, y, z, 0, 0, 0)
	// izvuce nasumicnu brzinu koju provider zamijeni (setParticleSpeed). Vosak: vodoravno * 0.01 / 2, okomito * 0.01;
	// struganje sve * 0.01. Trajanje 10 + nextInt(30) tickova. Boja po vrsti, struganje jedna od dvije.
	Particles->EnsureComponents();
	Particles->RandomVelocity(FVector::ZeroVector);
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
	Particles->Add(GlowParticleKind, Particle);
}
