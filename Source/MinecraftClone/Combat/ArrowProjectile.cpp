#include "ArrowProjectile.h"
#include "MinecraftCloneSettings.h"
#include "ItemRenderCache.h"
#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "BlockLightReceiverComponent.h"
#include "CreatureBase.h"
#include "FirstPersonCharacter.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "EngineUtils.h"
#include "ProceduralMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "VoxelConstants.h"
#include "GameClockSubsystem.h"

int32 AArrowProjectile::PickedUpCount = 0;
int32 AArrowProjectile::LastDamageDealt = -1;

namespace
{
	/** Presjek duzine Start + t * Delta (t u [0, 1]) s kutijom; vraca najmanji t ili false */
	bool SegmentBoxHit(const FVector& Start, const FVector& Delta, const FBox& Box, double& OutT)
	{
		double TMin = 0.0;
		double TMax = 1.0;
		for (int32 Axis = 0; Axis < 3; Axis++)
		{
			const double S = Start[Axis];
			const double D = Delta[Axis];
			if (FMath::Abs(D) < 1e-12)
			{
				if (S < Box.Min[Axis] || S > Box.Max[Axis])
				{
					return false;
				}
				continue;
			}
			double T1 = (Box.Min[Axis] - S) / D;
			double T2 = (Box.Max[Axis] - S) / D;
			if (T1 > T2)
			{
				Swap(T1, T2);
			}
			TMin = FMath::Max(TMin, T1);
			TMax = FMath::Min(TMax, T2);
			if (TMin > TMax)
			{
				return false;
			}
		}
		OutT = TMin;
		return true;
	}

	/** Mth.wrapDegrees i AbstractArrow/Projectile.lerpRotation: kut se primice cilju za 0.2 razlike po ticku */
	float LerpRotation(float Current, float Target)
	{
		while (Target - Current < -180.f)
		{
			Current -= 360.f;
		}
		while (Target - Current >= 180.f)
		{
			Current += 360.f;
		}
		return FMath::Lerp(Current, Target, 0.2f);
	}
}

AArrowProjectile::AArrowProjectile()
{
	PrimaryActorTick.bCanEverTick = true;
	Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("ArrowMesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCastShadow(false);
	RootComponent = Mesh;
	// Svjetlo baklje na strijeli kao na dropovima i stvorenjima
	CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("BlockLightReceiver"));
}

int32 AArrowProjectile::BaseHitDamage(double Speed, double Damage)
{
	// AbstractArrow.onHitEntity: Mth.ceil(Mth.clamp(speed * baseDamage, 0, Integer.MAX_VALUE))
	return FMath::CeilToInt(FMath::Clamp(Speed * Damage, 0.0, 2147483647.0));
}

AArrowProjectile* AArrowProjectile::Launch(AVoxelWorld* World, AActor* Shooter, EItemType ArrowItem,
	const FVector& Position, const FVector& Velocity, bool bCrit)
{
	if (!World || !World->GetWorld())
	{
		return nullptr;
	}
	const FVector Location = World->GetActorLocation() + Position * VoxelConstants::BlockSize;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AArrowProjectile* Arrow = World->GetWorld()->SpawnActor<AArrowProjectile>(AArrowProjectile::StaticClass(), Location, FRotator::ZeroRotator, Params);
	if (!Arrow)
	{
		return nullptr;
	}
	Arrow->VoxelWorld = World;
	Arrow->Shooter = Shooter;
	Arrow->ArrowItem = ArrowItem;
	Arrow->Position = Position;
	Arrow->PrevPosition = Position;
	Arrow->Velocity = Velocity;
	Arrow->bCrit = bCrit;
	Arrow->Random.Initialize(FMath::Rand());
	if (const UBlockRegistry* Registry = World ? World->GetRegistry() : nullptr)
	{
		if (const FItemDefinition* Def = Registry->GetItemDefinition(ArrowItem))
		{
			Arrow->BaseDamage = Def->ArrowDamage;
		}
	}
	// Projectile.shoot: kut odmah prati smjer
	const double Horizontal = FVector2D(Velocity.X, Velocity.Y).Size();
	Arrow->Yaw = Arrow->PrevYaw = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X));
	Arrow->Pitch = Arrow->PrevPitch = FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, Horizontal));
	Arrow->BuildMesh();
	Arrow->UpdateVisual(0.f);
	return Arrow;
}

void AArrowProjectile::BuildMesh()
{
	// ArrowModel.createBodyLayer (tekstura 32x32, korijen skaliran 0.9; jedinica = piksel = 1/16 bloka):
	// cross_1 i cross_2 su ploce 16 x 4 piksela (x od -12 do 4, vrh na +x) zakrenute oko x za 45 i 135 stupnjeva,
	// UV (0, 0) - (16, 5) jer je visina skalirana 0.8; back je ploca 5 x 5 na x = -11, zakrenuta 45 i skalirana 0.8,
	// UV (0, 5) - (5, 10) s jedne strane i (5, 5) - (10, 10) s druge
	const float Pixel = 0.9f / VoxelConstants::PixelsPerBlock * VoxelConstants::BlockSize;
	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	auto AddQuad = [&](const FVector (&Corners)[4], const FVector2D (&Uv)[4])
	{
		const int32 Base = Vertices.Num();
		const FVector Normal = FVector::CrossProduct(Corners[2] - Corners[0], Corners[1] - Corners[0]).GetSafeNormal();
		for (int32 i = 0; i < 4; i++)
		{
			Vertices.Add(Corners[i] * Pixel);
			Normals.Add(Normal);
			UVs.Add(Uv[i] / 32.f);
		}
		Triangles.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 });
	};
	for (const float Angle : { 45.f, 135.f })
	{
		const FQuat Rotation(FVector::XAxisVector, FMath::DegreesToRadians(Angle));
		const FVector Corners[4] = {
			Rotation.RotateVector(FVector(-12.f, -2.f, 0.f)), Rotation.RotateVector(FVector(4.f, -2.f, 0.f)),
			Rotation.RotateVector(FVector(4.f, 2.f, 0.f)), Rotation.RotateVector(FVector(-12.f, 2.f, 0.f)) };
		const FVector2D Uv[4] = { FVector2D(0.f, 0.f), FVector2D(16.f, 0.f), FVector2D(16.f, 5.f), FVector2D(0.f, 5.f) };
		AddQuad(Corners, Uv);
	}
	{
		const FQuat Rotation(FVector::XAxisVector, FMath::DegreesToRadians(45.f));
		const float Half = 2.5f * 0.8f;
		const FVector Corners[4] = {
			FVector(-11.f, 0.f, 0.f) + Rotation.RotateVector(FVector(0.f, -Half, -Half)),
			FVector(-11.f, 0.f, 0.f) + Rotation.RotateVector(FVector(0.f, Half, -Half)),
			FVector(-11.f, 0.f, 0.f) + Rotation.RotateVector(FVector(0.f, Half, Half)),
			FVector(-11.f, 0.f, 0.f) + Rotation.RotateVector(FVector(0.f, -Half, Half)) };
		const FVector2D Uv[4] = { FVector2D(0.f, 5.f), FVector2D(5.f, 5.f), FVector2D(5.f, 10.f), FVector2D(0.f, 10.f) };
		AddQuad(Corners, Uv);
	}
	Mesh->CreateMeshSection(0, Vertices, Triangles, Normals, UVs, TArray<FColor>(), TArray<FProcMeshTangent>(), false);

	UItemRenderCache* RenderCache = UItemRenderCache::Get(this);
	UMaterialInterface* Parent = RenderCache ? RenderCache->GetItemSpriteMaterial() : nullptr;
	UTexture2D* Texture = RenderCache ? RenderCache->GetProjectileTexture(ArrowItem) : nullptr;
	if (Parent && Texture)
	{
		UMaterialInstanceDynamic* Material = UMaterialInstanceDynamic::Create(Parent, this);
		Material->SetTextureParameterValue(TEXT("SpriteTexture"), Texture);
		Mesh->SetMaterial(0, Material);
	}
}

void AArrowProjectile::BeginPlay()
{
	Super::BeginPlay();
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Register(EGameTickPhase::Entities, this, [this]()
		{
			if (!IsActorBeingDestroyed())
			{
				SimulateTick();
			}
		});
	}
}

void AArrowProjectile::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this))
	{
		Clock->Unregister(this);
	}
	Super::EndPlay(EndPlayReason);
}

void AArrowProjectile::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	const UGameClockSubsystem* Clock = UGameClockSubsystem::Get(this);
	if (!IsActorBeingDestroyed())
	{
		UpdateVisual(Clock ? Clock->GetPartialTick() : 0.f);
	}
}

FIntVector AArrowProjectile::CellOf(const FVector& At) const
{
	// Celija X mreze ide od X - 0.5 do X + 0.5 (Minecraftov blockPosition = floor)
	return FIntVector(FMath::FloorToInt(At.X + 0.5), FMath::FloorToInt(At.Y + 0.5), FMath::FloorToInt(At.Z + 0.5));
}

bool AArrowProjectile::IsInWater(const FVector& At) const
{
	if (!VoxelWorld.IsValid())
	{
		return false;
	}
	const FVector World = VoxelWorld->GetActorLocation() + At * VoxelConstants::BlockSize;
	float SurfaceZ = 0.f;
	return VoxelWorld->GetSeaSurfaceAt(World, SurfaceZ) && World.Z < SurfaceZ;
}

float AArrowProjectile::HitSoundPitch()
{
	// AbstractArrow: playSound(soundEvent, 1.0, 1.2 / (random.nextFloat() * 0.2 + 0.9))
	return 1.2f / (Random.GetFraction() * 0.2f + 0.9f);
}

void AArrowProjectile::SimulateTick()
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!World)
	{
		Destroy();
		return;
	}
	TicksAlive++;
	PrevPosition = Position;
	PrevYaw = Yaw;
	PrevPitch = Pitch;

	// AbstractArrow.tick: strijela cija je tocka unutar kolizije bloka u kojem je stoji (brzina 0)
	const FIntVector Cell = CellOf(Position);
	const EBlockType CellType = World->GetBlockTypeAt(Cell);
	if (CellType != EBlockType::Air)
	{
		TArray<FBox> Boxes;
		World->GetCellCollisionBoxes(Cell, Boxes);
		for (const FBox& Box : Boxes)
		{
			if (Box.IsInsideOrOn(Position))
			{
				Velocity = FVector::ZeroVector;
				bInGround = true;
				break;
			}
		}
	}

	if (ShakeTime > 0)
	{
		ShakeTime--;
	}

	if (bInGround)
	{
		// Blok oko strijele se promijenio i ispod nje vise nema nicega: pada (startFalling), inace tickDespawn
		const uint16 CellState = World->GetBlockStateAt(Cell);
		if ((CellType != LastType || CellState != LastState) && ShouldFall())
		{
			bInGround = false;
			Velocity *= FVector(Random.GetFraction() * 0.2, Random.GetFraction() * 0.2, Random.GetFraction() * 0.2);
			Life = 0;
		}
		else if (++Life >= DespawnTicks)
		{
			Destroy();
			return;
		}
		InGroundTime++;
		TryPickup();
		return;
	}

	InGroundTime = 0;
	const bool bInWater = IsInWater(Position);
	if (bInWater)
	{
		Velocity *= WaterInertia;
	}
	// Kut prikaza prati smjer leta (lerpRotation)
	const double Horizontal = FVector2D(Velocity.X, Velocity.Y).Size();
	if (!Velocity.IsNearlyZero())
	{
		Yaw = LerpRotation(Yaw, FMath::RadiansToDegrees(FMath::Atan2(Velocity.Y, Velocity.X)));
		Pitch = LerpRotation(Pitch, FMath::RadiansToDegrees(FMath::Atan2(Velocity.Z, Horizontal)));
	}

	StepMoveAndHit();
	if (IsActorBeingDestroyed())
	{
		return;
	}
	if (!bInWater)
	{
		Velocity *= Inertia;
	}
	if (!bInGround)
	{
		Velocity.Z -= Gravity;
	}
	TryPickup();
}

void AArrowProjectile::StepMoveAndHit()
{
	AVoxelWorld* World = VoxelWorld.Get();
	const FVector Start = Position;
	const FVector Delta = Velocity;

	// Blok: ClipContext.Block.COLLIDER od tocke do tocke + brzina, kroz kutije kolizije svake celije na putu
	double BlockT = 2.0;
	FIntVector BlockCell = FIntVector::ZeroValue;
	{
		const FVector End = Start + Delta;
		const FIntVector A = CellOf(FVector(FMath::Min(Start.X, End.X), FMath::Min(Start.Y, End.Y), FMath::Min(Start.Z, End.Z)));
		const FIntVector B = CellOf(FVector(FMath::Max(Start.X, End.X), FMath::Max(Start.Y, End.Y), FMath::Max(Start.Z, End.Z)));
		TArray<FBox> Boxes;
		for (int32 X = A.X; X <= B.X; X++)
		{
			for (int32 Y = A.Y; Y <= B.Y; Y++)
			{
				for (int32 Z = A.Z; Z <= B.Z; Z++)
				{
					const FIntVector Pos(X, Y, Z);
					if (World->GetBlockTypeAt(Pos) == EBlockType::Air)
					{
						continue;
					}
					Boxes.Reset();
					World->GetCellCollisionBoxes(Pos, Boxes);
					for (const FBox& Box : Boxes)
					{
						double T = 0.0;
						if (SegmentBoxHit(Start, Delta, Box, T) && T < BlockT)
						{
							BlockT = T;
							BlockCell = Pos;
						}
					}
				}
			}
		}
	}
	const double PathT = FMath::Min(BlockT, 1.0);

	// Stvorenje na putu do bloka (ProjectileUtil.getEntityHitResult: kutija stvorenja povecana za 0.3);
	// strijela igraca ne pogada igraca, pa su mete samo stvorenja
	ACreatureBase* HitCreature = nullptr;
	double CreatureT = PathT;
	for (TActorIterator<ACreatureBase> It(GetWorld()); It; ++It)
	{
		ACreatureBase* Creature = *It;
		if (!IsValid(Creature) || Creature->CurrentHealth <= 0.f || Creature == Shooter.Get())
		{
			continue;
		}
		const FBox Box = World->GetCharacterBox(Creature).ExpandBy(0.3);
		double T = 0.0;
		if (SegmentBoxHit(Start, Delta * PathT, Box, T) && T * PathT <= CreatureT)
		{
			CreatureT = T * PathT;
			HitCreature = Creature;
		}
	}

	if (HitCreature)
	{
		Position = Start + Delta * CreatureT;
		OnHitCreature(HitCreature, Position);
		return;
	}
	if (BlockT <= 1.0)
	{
		Position = Start + Delta * BlockT;
		OnHitBlock(Position, BlockCell);
		return;
	}
	Position = Start + Delta;
}

void AArrowProjectile::OnHitCreature(ACreatureBase* Creature, const FVector& HitLocation)
{
	AVoxelWorld* World = VoxelWorld.Get();
	// AbstractArrow.onHitEntity: steta iz brzine, kriticna doda nextInt(steta / 2 + 2)
	int32 Damage = BaseHitDamage(Velocity.Size(), BaseDamage);
	if (bCrit)
	{
		Damage = (int32)FMath::Min<int64>((int64)Random.RandHelper(Damage / 2 + 2) + Damage, 2147483647);
	}
	LastHitDamage = Damage;
	bLastHitHurt = Creature->CanBeHurt();
	const FVector Location = World->GetActorLocation() + HitLocation * VoxelConstants::BlockSize;
	if (bLastHitHurt)
	{
		const bool bKilled = Creature->Hurt(FDamageSource::Arrow(this, Shooter.Get()), (float)Damage);
		LastDamageDealt = Damage;
		// LivingEntity.hurtServer: odbacaj 0.4 u smjeru leta strijele (Projectile.calculateHorizontalHurtKnockbackDirection)
		const FVector Direction = FVector(Velocity.X, Velocity.Y, 0.0).GetSafeNormal();
		if (!bKilled && !Direction.IsNearlyZero())
		{
			Creature->ReceiveKnockback(Direction, 0.4f);
		}
		World->PlayEventSoundAtLocation(Location, TEXT("entity.arrow.hit"), 1.f, HitSoundPitch());
		UE_LOG(LogMinecraftClone, Log, TEXT("[BOW] strijela pogodila %s: brzina %.3f, steta %d%s%s"),
			*Creature->GetName(), Velocity.Size(), Damage, bCrit ? TEXT(", kriticna") : TEXT(""), bKilled ? TEXT(", ubijeno") : TEXT(""));
		Destroy();
		return;
	}
	// Pogodak nije prosao (nepovredivost): ProjectileDeflection.REVERSE (brzina * -0.5), pa jos * 0.2
	Velocity *= -0.1;
	Yaw += 170.f + Random.GetFraction() * 20.f;
	UE_LOG(LogMinecraftClone, Log, TEXT("[BOW] strijela odbijena od %s (nepovredivo), nova brzina %.3f"), *Creature->GetName(), Velocity.Size());
	if (Velocity.SizeSquared() < 1.0e-7)
	{
		// Gotovo stoji: ispadne kao predmet (spawnAtLocation s pomakom 0.1 gore)
		AItemDrop::SpawnItemDrop(this, ArrowItem, Location + FVector(0.f, 0.f, 0.1f * VoxelConstants::BlockSize));
		Destroy();
	}
}

void AArrowProjectile::OnHitBlock(const FVector& HitLocation, const FIntVector& Cell)
{
	AVoxelWorld* World = VoxelWorld.Get();
	// AbstractArrow.onHitBlock: lastState, odmak 0.05 po predznaku brzine, brzina 0, zvuk, zabijena, tresenje 7
	LastType = World->GetBlockTypeAt(Cell);
	LastState = World->GetBlockStateAt(Cell);
	Position = HitLocation - FVector(FMath::Sign(Velocity.X), FMath::Sign(Velocity.Y), FMath::Sign(Velocity.Z)) * 0.05;
	Velocity = FVector::ZeroVector;
	World->PlayEventSoundAtLocation(World->GetActorLocation() + Position * VoxelConstants::BlockSize, TEXT("entity.arrow.hit"), 1.f, HitSoundPitch());
	bInGround = true;
	ShakeTime = ShakeTicks;
	bCrit = false;
}

bool AArrowProjectile::ShouldFall() const
{
	// AbstractArrow.shouldFall: zabijena i kutija oko tocke (0.06 na svaku stranu) ne dira nijedan blok
	return bInGround && VoxelWorld.IsValid() && VoxelWorld->NoCollision(FBox(Position, Position).ExpandBy(0.06));
}

void AArrowProjectile::TryPickup()
{
	// Player.aiStep: kutija igraca povecana (1, 0.5, 1) dira strijelu; AbstractArrow.playerTouch: zabijena i ne trese se
	if (!bInGround || ShakeTime > 0 || !VoxelWorld.IsValid())
	{
		return;
	}
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerCharacter(this, 0));
	UInventoryComponent* Inventory = Player ? Player->GetInventoryComponent() : nullptr;
	if (!Inventory)
	{
		return;
	}
	// Kutija strijele (EntityType ARROW 0.5 x 0.5): tocka je sredina dna
	const FBox ArrowBox(Position - FVector(0.25, 0.25, 0.0), Position + FVector(0.25, 0.25, 0.5));
	const FBox PlayerBox = VoxelWorld->GetCharacterBox(Player).ExpandBy(FVector(1.0, 1.0, 0.5));
	if (!PlayerBox.Intersect(ArrowBox))
	{
		return;
	}
	// Pun inventar: strijela ostaje (Inventory.add vrati false)
	if (Inventory->AddItem(ArrowItem, 1) > 0)
	{
		return;
	}
	PickedUpCount++;
	if (USoundBase* Sound = UMinecraftCloneSettings::Load(GetDefault<UMinecraftCloneSettings>()->PickupSound))
	{
		// ClientPacketListener.handleTakeItemEntity: ITEM_PICKUP, glasnoca 0.2, visina ((r1 - r2) * 0.7 + 1) * 2
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GetActorLocation(), 0.2f,
			((Random.GetFraction() - Random.GetFraction()) * 0.7f + 1.f) * 2.f);
	}
	UE_LOG(LogMinecraftClone, Log, TEXT("[BOW] strijela pokupljena nakon %d tickova u bloku"), InGroundTime);
	Destroy();
}

void AArrowProjectile::UpdateVisual(float Alpha)
{
	if (!VoxelWorld.IsValid())
	{
		return;
	}
	const FVector Grid = FMath::Lerp(PrevPosition, Position, (double)Alpha);
	SetActorLocation(VoxelWorld->GetActorLocation() + Grid * VoxelConstants::BlockSize);
	const float VisualYaw = FMath::Lerp(PrevYaw, Yaw, Alpha);
	const float VisualPitch = FMath::Lerp(PrevPitch, Pitch, Alpha);
	// ArrowModel.setupAnim: tresenje zakrece strijelu oko njene osi za -sin(shake * 3) * shake stupnjeva
	const float Shake = FMath::Max(0.f, (float)ShakeTime - Alpha);
	const float Roll = Shake > 0.f ? -FMath::Sin(Shake * 3.f) * Shake : 0.f;
	SetActorRotation(FRotator(VisualPitch, VisualYaw, Roll));
}
