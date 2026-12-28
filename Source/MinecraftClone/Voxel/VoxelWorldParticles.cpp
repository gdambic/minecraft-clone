// Cestice blokova po Minecraftu (Docs/PLAN_Torches.md): plamen i dim baklje,
// iskre kostanog brasna (Docs/PLAN_AllBlocks.md, dio 6c) i spore cvijeta spora
// (dio 6e). Koji blok i koliko cesto ispusta cestice ponavlja ClientLevel.animateTick,
// a gibanje cestica klase Particle, RisingParticle, FlameParticle, BaseAshSmokeParticle,
// SuspendedTownParticle, DripParticle i SuspendedParticle (procitano iz 1.21.11 jara).
// Dio AVoxelWorld-a.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ClientLevel.animateTick: toliko nasumicnih celija po ticku, jednom u dometu 16 i jednom u dometu 32 */
	constexpr int32 AnimateSamplesPerTick = 667;

	/** Broj slicica dima (particles/smoke.json: generic_7 ... generic_0) */
	constexpr int32 SmokeFrames = 8;

	/** Custom data cestice: slicica, pa RGB boja */
	constexpr int32 NumParticleCustomFloats = 4;

	const TCHAR* GParticleMaterialPaths[NumBlockParticleKinds] = {
		TEXT("/Game/Blocks/Particles/MI_ParticleFlame.MI_ParticleFlame"),
		TEXT("/Game/Blocks/Particles/MI_ParticleSmoke.MI_ParticleSmoke"),
		TEXT("/Game/Blocks/Particles/MI_ParticleGlint.MI_ParticleGlint"),
		TEXT("/Game/Blocks/Particles/MI_ParticleSpore.MI_ParticleSpore"),
		TEXT("/Game/Blocks/Particles/MI_ParticleSpore.MI_ParticleSpore"),
		TEXT("/Game/Blocks/Particles/MI_ParticleNote.MI_ParticleNote"),
		TEXT("/Game/Blocks/Particles/MI_ParticleGlow.MI_ParticleGlow"),
		TEXT("/Game/Blocks/Particles/MI_ParticleCopperFlame.MI_ParticleCopperFlame")
	};

	const TCHAR* GParticleComponentNames[NumBlockParticleKinds] = {
		TEXT("ISM_ParticleFlame"), TEXT("ISM_ParticleSmoke"), TEXT("ISM_ParticleGlint"), TEXT("ISM_ParticleSporeFall"), TEXT("ISM_ParticleSporeAir"),
		TEXT("ISM_ParticleNote"), TEXT("ISM_ParticleGlow"), TEXT("ISM_ParticleCopperFlame")
	};

	/**
	 * Boja spore (SporeBlossomFallProvider i SporeBlossomAirProvider: setColor 0.32, 0.5, 0.22). Minecraft je mnozi
	 * u prikaznom prostoru, a nas materijal u linearnom, pa se pretvara kao boja dima.
	 */
	FLinearColor SporeColor()
	{
		return FLinearColor(FMath::Pow(0.32f, 2.2f), FMath::Pow(0.5f, 2.2f), FMath::Pow(0.22f, 2.2f));
	}

	TAutoConsoleVariable<int32> CVarVoxelParticles(
		TEXT("voxel.particles"), 1,
		TEXT("Cestice blokova (plamen i dim baklje): 1 = ukljuceno, 0 = iskljuceno."));

	/**
	 * Kvadrat 1x1 u ravnini YZ: Y = desno, Z = gore, U raste udesno, V prema
	 * dolje. Instanca zakrenuta kao kamera (X naprijed, Y desno, Z gore) zato
	 * stoji uspravno i licem prema kameri.
	 */
	UStaticMesh* BuildParticleQuad(UObject* Outer)
	{
		FMeshDescription MeshDescription;
		FStaticMeshAttributes Attributes(MeshDescription);
		Attributes.Register();

		const FName SlotName(TEXT("Particle"));
		const FPolygonGroupID Group = MeshDescription.CreatePolygonGroup();
		Attributes.GetPolygonGroupMaterialSlotNames()[Group] = SlotName;

		const FVector3f Corners[4] = {
			FVector3f(0.f, -0.5f, 0.5f), FVector3f(0.f, 0.5f, 0.5f), FVector3f(0.f, 0.5f, -0.5f), FVector3f(0.f, -0.5f, -0.5f)
		};
		const FVector2f CornerUVs[4] = { FVector2f(0.f, 0.f), FVector2f(1.f, 0.f), FVector2f(1.f, 1.f), FVector2f(0.f, 1.f) };
		FVertexInstanceID Instances[4];
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			const FVertexID Vertex = MeshDescription.CreateVertex();
			Attributes.GetVertexPositions()[Vertex] = Corners[Corner];
			Instances[Corner] = MeshDescription.CreateVertexInstance(Vertex);
			Attributes.GetVertexInstanceNormals()[Instances[Corner]] = FVector3f(-1.f, 0.f, 0.f);
			Attributes.GetVertexInstanceTangents()[Instances[Corner]] = FVector3f(0.f, 1.f, 0.f);
			Attributes.GetVertexInstanceBinormalSigns()[Instances[Corner]] = 1.f;
			Attributes.GetVertexInstanceColors()[Instances[Corner]] = FVector4f(1.f, 1.f, 1.f, 1.f);
			Attributes.GetVertexInstanceUVs().Set(Instances[Corner], 0, CornerUVs[Corner]);
		}
		MeshDescription.CreateTriangle(Group, { Instances[0], Instances[3], Instances[2] });
		MeshDescription.CreateTriangle(Group, { Instances[0], Instances[2], Instances[1] });

		UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, MakeUniqueObjectName(Outer, UStaticMesh::StaticClass(), TEXT("SM_BlockParticleQuad")), RF_Transient);
		Mesh->GetStaticMaterials().Add(FStaticMaterial(nullptr, SlotName, SlotName));

		UStaticMesh::FBuildMeshDescriptionsParams Params;
		Params.bFastBuild = true;
		Params.bAllowCpuAccess = true;
		Params.bMarkPackageDirty = false;
		Params.bCommitMeshDescription = false;
		TArray<const FMeshDescription*> Descriptions;
		Descriptions.Add(&MeshDescription);
		Mesh->BuildFromMeshDescriptions(Descriptions, Params);
		return Mesh;
	}
}

void AVoxelWorld::EnsureParticleComponents()
{
	if (ParticleComponents[NumBlockParticleKinds - 1])
	{
		return;
	}
	if (!GetRootComponent())
	{
		BuildBlockAssetCache();
	}

	if (!ParticleQuadMesh)
	{
		ParticleQuadMesh = BuildParticleQuad(this);
	}
	for (int32 Kind = 0; Kind < NumBlockParticleKinds; Kind++)
	{
		if (ParticleComponents[Kind])
		{
			continue;
		}
		UMaterialInterface* Material = LoadObject<UMaterialInterface>(nullptr, GParticleMaterialPaths[Kind]);
		if (!Material)
		{
			UE_LOG(LogVoxelWorld, Error, TEXT("VoxelWorld: nema %s - pokreni Tools > MinecraftClone > Import Torch"), GParticleMaterialPaths[Kind]);
		}

		UInstancedStaticMeshComponent* ISM = NewObject<UInstancedStaticMeshComponent>(this, GParticleComponentNames[Kind]);
		ISM->SetStaticMesh(ParticleQuadMesh);
		if (Material)
		{
			ISM->SetMaterial(0, Material);
		}
		ISM->SetMobility(EComponentMobility::Movable);
		ISM->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		ISM->SetCanEverAffectNavigation(false);
		ISM->SetCastShadow(false);
		ISM->SetNumCustomDataFloats(NumParticleCustomFloats);
		ISM->SetupAttachment(GetRootComponent());
		ISM->RegisterComponent();
		ParticleComponents[Kind] = ISM;
	}
}

FVector AVoxelWorld::RandomParticleVelocity(const FVector& InitialVelocity)
{
	// Particle(level, x, y, z, xa, ya, za): zadana brzina plus nasumican smjer, pa duljina
	// (r + r + 1) * 0.15 * 0.4 i 0.1 prema gore
	FVector Velocity(
		InitialVelocity.X + (ParticleRandom.FRand() * 2.f - 1.f) * 0.4f,
		InitialVelocity.Y + (ParticleRandom.FRand() * 2.f - 1.f) * 0.4f,
		InitialVelocity.Z + (ParticleRandom.FRand() * 2.f - 1.f) * 0.4f);
	const double Speed = (ParticleRandom.FRand() + ParticleRandom.FRand() + 1.f) * 0.15f;
	const double Length = FMath::Max(Velocity.Size(), UE_DOUBLE_SMALL_NUMBER);
	Velocity = Velocity / Length * Speed * 0.4;
	Velocity.Z += 0.1;
	return Velocity;
}

void AVoxelWorld::SpawnBlockParticle(int32 Kind, const FVector& Position, const FVector& InitialVelocity)
{
	FBlockParticle Particle;
	if (Kind == SporeFallParticleKind)
	{
		// SporeBlossomFallProvider: DripParticle.FallingParticle bez pocetne brzine (Particle(level, x, y, z)),
		// velicina kao SingleQuadParticle, trajanje 64 / randomBetween(0.1, 0.9) tickova, gravitacija 0.005
		Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * 0.5f + 0.5f) * 2.f;
		Particle.Position = Position;
		Particle.PreviousPosition = Position;
		Particle.Lifetime = (int32)(64.f / (0.1f + ParticleRandom.FRand() * 0.8f));
		Particle.Gravity = 0.005f;
		Particle.Friction = 0.98f;
		Particle.bCollides = true;
		Particle.Color = SporeColor();
		BlockParticles[Kind].Add(Particle);
		return;
	}

	FVector Velocity = RandomParticleVelocity(InitialVelocity);

	// SingleQuadParticle: quadSize = 0.1 * (r * 0.5 + 0.5) * 2
	Particle.QuadSize = 0.1f * (ParticleRandom.FRand() * 0.5f + 0.5f) * 2.f;
	Particle.Position = Position;

	if (Kind == 0 || Kind == CopperFlameParticleKind)
	{
		// RisingParticle: brzina na stotinku, pomak mjesta do 0.05 po osi, trajanje 8 / (r * 0.8 + 0.2) + 4 ticka
		Velocity *= 0.01;
		Particle.Position += FVector(
			(ParticleRandom.FRand() - ParticleRandom.FRand()) * 0.05f,
			(ParticleRandom.FRand() - ParticleRandom.FRand()) * 0.05f,
			(ParticleRandom.FRand() - ParticleRandom.FRand()) * 0.05f);
		Particle.Lifetime = (int32)(8.0 / (ParticleRandom.FRand() * 0.8 + 0.2)) + 4;
		Particle.Gravity = 0.f;
		Particle.bCollides = false;
		Particle.Color = FLinearColor::White;
	}
	else if (Kind == SporeAirParticleKind)
	{
		// SporeBlossomAirProvider: SuspendedParticle (y - 0.125, velicina * (r * 0.6 + 0.6), bez sudara, trenje 1),
		// trajanje 500 do 1000 tickova, gravitacija 0.01
		Particle.Position.Z -= 0.125;
		Particle.QuadSize *= ParticleRandom.FRand() * 0.6f + 0.6f;
		Particle.Lifetime = ParticleRandom.RandRange(500, 1000);
		Particle.Gravity = 0.01f;
		Particle.Friction = 1.f;
		Particle.bCollides = false;
		Particle.Color = SporeColor();
	}
	else if (Kind == NoteParticleKind)
	{
		// NoteParticle: brzina na stotinku i 0.2 prema gore, trenje 0.66, ubrzanje kad je put gore zatvoren,
		// velicina * 1.5, trajanje 6 tickova. Boja dolazi iz SpawnNoteParticle (visina tona).
		Velocity *= 0.01;
		Velocity.Z += 0.2;
		Particle.QuadSize *= 1.5f;
		Particle.Lifetime = 6;
		Particle.Gravity = 0.f;
		Particle.Friction = 0.66f;
		Particle.bCollides = true;
		Particle.Color = FLinearColor::White;
	}
	else if (Kind == 2)
	{
		// SuspendedTownParticle (HAPPY_VILLAGER): brzina na 0.02, velicina * (r * 0.6 + 0.5),
		// trajanje 20 / (r * 0.8 + 0.2) tickova, bez gravitacije i bez sudara (move samo pomakne
		// kutiju), brzina se po ticku mnozi s 0.99; HappyVillagerProvider boju postavi na bijelu
		Velocity *= 0.02;
		Particle.QuadSize *= ParticleRandom.FRand() * 0.6f + 0.5f;
		Particle.Lifetime = (int32)(20.0 / (ParticleRandom.FRand() * 0.8 + 0.2));
		Particle.Gravity = 0.f;
		Particle.Friction = 0.99f;
		Particle.bCollides = false;
		Particle.Color = FLinearColor::White;
	}
	else
	{
		// SmokeParticle -> BaseAshSmokeParticle(0.1, 0.1, 0.1, ..., scale 1, boja do 0.3, trajanje 8, gravitacija -0.1)
		Velocity *= 0.1;
		// Minecraft boju (siva do 0.3) mnozi u prikaznom prostoru, a nas materijal u
		// linearnom; bez pretvorbe bi dim bio svijetlosiv umjesto gotovo crn
		const float Grey = FMath::Pow(ParticleRandom.FRand() * 0.3f, 2.2f);
		Particle.Color = FLinearColor(Grey, Grey, Grey);
		Particle.QuadSize *= 0.75f;
		Particle.Lifetime = FMath::Max((int32)(8.0 / (ParticleRandom.FRand() * 0.8 + 0.2)), 1);
		Particle.Gravity = -0.1f;
		Particle.bCollides = true;
	}

	Particle.Velocity = Velocity;
	Particle.PreviousPosition = Particle.Position;
	BlockParticles[Kind].Add(Particle);
}

bool AVoxelWorld::AnimateBlock(const FIntVector& Pos)
{
	const EBlockType Type = GetBlockTypeAt(Pos);
	const EBlockBehavior Behavior = BehaviorByType[(uint16)Type];
	if (Behavior == EBlockBehavior::SporeBlossom || Behavior == EBlockBehavior::HangingMoss)
	{
		return AnimateFlatPlant(Pos, Type);
	}
	if (Behavior == EBlockBehavior::Furnace)
	{
		// FurnaceBlock.animateTick: samo dok gori. Dim i plamen nastaju na prednjoj
		// stranici: 0.52 bloka od sredine prema naprijed, do 0.3 bloka lijevo ili
		// desno i do 6 piksela iznad dna celije. U svakom desetom pozivu pucketa.
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const uint16 State = GetBlockStateAt(Pos);
		if (!Def || Def->GetStatePropertyValue(State, TEXT("lit")) != TEXT("true"))
		{
			return false;
		}
		if (Def->FurnaceRecipeType != ECookingRecipeType::Smelting)
		{
			// BlastFurnaceBlock.animateTick: samo dim na prednjoj stranici, do 9 piksela iznad dna celije.
			// SmokerBlock.animateTick: dim nad sredinom, 1.1 bloka iznad dna. Oba u svakom desetom pozivu sviraju svoj zvuk.
			const bool bBlast = Def->FurnaceRecipeType == ECookingRecipeType::Blasting;
			UBlockRegistry* Sounds = UBlockRegistry::Get(this);
			float Volume = 1.f;
			float Pitch = 1.f;
			USoundBase* Sound = ParticleRandom.FRand() < 0.1f
				? Sounds->GetEventSound(bBlast ? TEXT("block.blastfurnace.fire_crackle") : TEXT("block.smoker.smoke"), Volume, Pitch)
				: nullptr;
			if (Sound)
			{
				UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch, 0.f,
					Sounds->GetBlockSoundAttenuation());
			}
			if (!bBlast)
			{
				SpawnBlockParticle(1, FVector(Pos.X, Pos.Y, Pos.Z - 0.5 + 1.1));
				return true;
			}
			const FIntVector Facing = Def->GetFacing(State);
			const double Sideways = ParticleRandom.FRand() * 0.6 - 0.3;
			const double Up = ParticleRandom.FRand() * 9.0 / 16.0;
			SpawnBlockParticle(1, FVector(
				Pos.X + (Facing.X != 0 ? Facing.X * 0.52 : Sideways),
				Pos.Y + (Facing.Y != 0 ? Facing.Y * 0.52 : Sideways),
				Pos.Z - 0.5 + Up));
			return true;
		}
		if (ParticleRandom.FRand() < 0.1f)
		{
			PlayFurnaceCrackle(GridToWorld(Pos.X, Pos.Y, Pos.Z));
		}
		const FIntVector Facing = Def->GetFacing(State);
		const double Sideways = ParticleRandom.FRand() * 0.6 - 0.3;
		const double Up = ParticleRandom.FRand() * 6.0 / 16.0;
		const FVector Position(
			Pos.X + (Facing.X != 0 ? Facing.X * 0.52 : Sideways),
			Pos.Y + (Facing.Y != 0 ? Facing.Y * 0.52 : Sideways),
			Pos.Z - 0.5 + Up);
		SpawnBlockParticle(1, Position);
		SpawnBlockParticle(0, Position);
		return true;
	}
	if (Behavior != EBlockBehavior::Torch && Behavior != EBlockBehavior::WallTorch)
	{
		return false;
	}

	// TorchBlock.animateTick: sredina celije, 0.7 bloka iznad dna (srediste celije je nasa pozicija, pa +0.2).
	// WallTorchBlock.animateTick: jos 0.22 gore i 0.27 prema zidu. Plamen je flameParticle baklje (bakrena: copper_fire_flame).
	FVector Position(Pos.X, Pos.Y, Pos.Z + 0.2);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (Behavior == EBlockBehavior::WallTorch)
	{
		const FIntVector Facing = Def ? Def->GetFacing(GetBlockStateAt(Pos)) : FIntVector::ZeroValue;
		Position += FVector(-0.27 * Facing.X, -0.27 * Facing.Y, 0.22);
	}

	SpawnBlockParticle(1, Position);
	SpawnBlockParticle(Def && Def->FlameParticle == TEXT("copper_fire_flame") ? CopperFlameParticleKind : 0, Position);
	return true;
}

int32 AVoxelWorld::AnimateTickAround(const FIntVector& Center)
{
	// ClientLevel.animateTick: 667 puta po jedna nasumicna celija u dometu 16 i
	// u dometu 32. Pomak po osi je nextInt(domet) - nextInt(domet), pa su
	// celije blize igracu cesce na redu.
	int32 Animated = 0;
	for (int32 Sample = 0; Sample < AnimateSamplesPerTick; Sample++)
	{
		for (const int32 Range : { 16, 32 })
		{
			const FIntVector Offset(
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range),
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range),
				ParticleRandom.RandHelper(Range) - ParticleRandom.RandHelper(Range));
			Animated += AnimateBlock(Center + Offset) ? 1 : 0;
		}
	}
	return Animated;
}

void AVoxelWorld::StepBlockParticles()
{
	for (int32 Kind = 0; Kind < NumBlockParticleKinds; Kind++)
	{
		TArray<FBlockParticle>& Particles = BlockParticles[Kind];
		for (int32 Index = Particles.Num() - 1; Index >= 0; Index--)
		{
			FBlockParticle& Particle = Particles[Index];

			// Particle.tick; DripParticle.tick broji trajanje unatrag prije pomaka (preMoveUpdate) i gravitaciju
			// oduzima cijelu
			Particle.PreviousPosition = Particle.Position;
			if (Particle.Age++ >= Particle.Lifetime)
			{
				Particles.RemoveAtSwap(Index);
				continue;
			}
			Particle.Gravity *= Particle.GravityDecay;
			Particle.Friction *= Particle.FrictionDecay;
			Particle.Velocity.Z -= (Kind == SporeFallParticleKind ? 1.0 : 0.04) * Particle.Gravity;

			// Particle.move: os po os; puna kocka zaustavlja cesticu koja ima fiziku (dim)
			bool bVerticalBlocked = false;
			for (int32 Axis = 0; Axis < 3; Axis++)
			{
				FVector Next = Particle.Position;
				Next[Axis] += Particle.Velocity[Axis];
				const FIntVector Cell(FMath::FloorToInt(Next.X + 0.5), FMath::FloorToInt(Next.Y + 0.5), FMath::FloorToInt(Next.Z + 0.5));
				if (Particle.bCollides && IsFullCube(GetBlockTypeAt(Cell)))
				{
					if (Axis == 2)
					{
						bVerticalBlocked = true;
					}
					else
					{
						Particle.Velocity[Axis] = 0.0;
					}
					continue;
				}
				Particle.Position = Next;
			}

			// DripParticle.FallingParticle.postMoveUpdate: spora na tlu nestaje
			if (Kind == SporeFallParticleKind && bVerticalBlocked && Particle.Velocity.Z < 0.0)
			{
				Particles.RemoveAtSwap(Index);
				continue;
			}

			// speedUpWhenYMotionIsBlocked: dim se pod stropom razlijeva u stranu
			if (Kind != SporeFallParticleKind && Particle.bCollides && bVerticalBlocked)
			{
				Particle.Velocity.X *= 1.1;
				Particle.Velocity.Y *= 1.1;
			}
			Particle.Velocity *= Particle.Friction;
		}
	}
}

void AVoxelWorld::UpdateBlockParticleVisuals(float PartialTick)
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	const FQuat CameraRotation = Camera ? Camera->GetCameraRotation().Quaternion() : FQuat::Identity;
	const FVector WorldOrigin = GetActorLocation();

	for (int32 Kind = 0; Kind < NumBlockParticleKinds; Kind++)
	{
		UInstancedStaticMeshComponent* ISM = ParticleComponents[Kind];
		const TArray<FBlockParticle>& Particles = BlockParticles[Kind];
		if (!ISM)
		{
			continue;
		}

		// Broj instanci prati broj cestica; koja instanca crta koju cesticu nije bitno
		while (ISM->GetInstanceCount() > Particles.Num())
		{
			ISM->RemoveInstance(ISM->GetInstanceCount() - 1);
		}
		if (ISM->GetInstanceCount() < Particles.Num())
		{
			TArray<FTransform> NewInstances;
			NewInstances.Init(FTransform::Identity, Particles.Num() - ISM->GetInstanceCount());
			ISM->AddInstances(NewInstances, /*bShouldReturnIndices=*/false, /*bWorldSpace=*/true);
		}
		if (Particles.Num() == 0)
		{
			continue;
		}

		TArray<FTransform> Transforms;
		TArray<float> Custom;
		Transforms.Reserve(Particles.Num());
		Custom.Reserve(Particles.Num() * NumParticleCustomFloats);
		for (const FBlockParticle& Particle : Particles)
		{
			const float Progress = FMath::Clamp((Particle.Age + PartialTick) / FMath::Max(Particle.Lifetime, 1), 0.f, 1.f);

			// FlameParticle.getQuadSize: smanjuje se na pola; BaseAshSmokeParticle: naraste u prvoj 1/32 trajanja.
			// SingleQuadParticle crta kvadrat od -size do +size, pa je stranica dvostruka.
			// SuspendedTownParticle ne mijenja velicinu
			const float Size = Kind == 0 || Kind == CopperFlameParticleKind ? Particle.QuadSize * (1.f - Progress * Progress * 0.5f)
				: (Kind == 1 && Particle.bGrowIn) || Kind == NoteParticleKind ? Particle.QuadSize * FMath::Clamp(Progress * 32.f, 0.f, 1.f)
				: Particle.QuadSize;
			const FVector Position = FMath::Lerp(Particle.PreviousPosition, Particle.Position, (double)PartialTick);
			Transforms.Emplace(CameraRotation, WorldOrigin + Position * BlockSize, FVector(2.f * Size * BlockSize));

			// SpriteSet.get(age, lifetime): slicica = age * (broj - 1) / lifetime
			const int32 Frame = Kind != 1 ? 0 : FMath::Min(Particle.Age * (SmokeFrames - 1) / FMath::Max(Particle.Lifetime, 1), SmokeFrames - 1);
			Custom.Add((float)Frame);
			Custom.Add(Particle.Color.R);
			Custom.Add(Particle.Color.G);
			Custom.Add(Particle.Color.B);
		}
		ISM->BatchUpdateInstancesTransforms(0, Transforms, /*bWorldSpace=*/true, /*bMarkRenderStateDirty=*/true);
		ISM->SetCustomData(0, Particles.Num() - 1, Custom);
	}
}

void AVoxelWorld::TickBlockParticles(float DeltaSeconds)
{
	const APawn* Player = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
	if (!Player || !bAssetCacheReady)
	{
		return;
	}
	if (CVarVoxelParticles.GetValueOnGameThread() == 0)
	{
		int32 Alive = 0;
		for (const TArray<FBlockParticle>& Particles : BlockParticles)
		{
			Alive += Particles.Num();
		}
		if (Alive > 0)
		{
			for (TArray<FBlockParticle>& Particles : BlockParticles)
			{
				Particles.Reset();
			}
			UpdateBlockParticleVisuals(0.f);
		}
		return;
	}
	EnsureParticleComponents();

	// Simulacija ide Minecraftovim tickom; nakon zastoja se ne nadoknaduje vise od 5 tickova
	ParticleTickAccumulator = FMath::Min(ParticleTickAccumulator + DeltaSeconds, 5 * VoxelConstants::TickSeconds);
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation() + FVector(BlockSize * 0.5f));
	while (ParticleTickAccumulator >= VoxelConstants::TickSeconds)
	{
		ParticleTickAccumulator -= VoxelConstants::TickSeconds;
		StepBlockParticles();
		AnimateTickAround(PlayerGrid);
	}
	UpdateBlockParticleVisuals(ParticleTickAccumulator / VoxelConstants::TickSeconds);
}
