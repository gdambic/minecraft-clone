#include "StargateComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
#include "StargateEffectActor.h"
#include "VoxelWorld.h"
#include "WorldTravelSubsystem.h"
#include "MinecraftClone.h"

namespace
{
	const FIntVector GStargateNormals[] = { FIntVector(1, 0, 0), FIntVector(0, 1, 0) };

	const TCHAR* AxisName(const FIntVector& Normal)
	{
		return Normal.X != 0 ? TEXT("X") : TEXT("Y");
	}
}

bool FStargate::IsOpen() const
{
	return Effects.IsValid() && Effects->IsOpen();
}

UStargateComponent::UStargateComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

AVoxelWorld* UStargateComponent::GetVoxelWorld() const
{
	return Cast<AVoxelWorld>(GetOwner());
}

bool UStargateComponent::IsRing(const FIntVector& Center, const FIntVector& Normal) const
{
	const AVoxelWorld* World = GetVoxelWorld();
	if (!World)
	{
		return false;
	}
	const FIntVector Lateral(Normal.Y, Normal.X, 0);
	for (int32 Up = -RingRadius; Up <= RingRadius; Up++)
	{
		for (int32 Side = -RingRadius; Side <= RingRadius; Side++)
		{
			const bool bRim = FMath::Max(FMath::Abs(Side), FMath::Abs(Up)) == RingRadius;
			const EBlockType Type = World->GetBlockTypeAt(Center + Lateral * Side + FIntVector(0, 0, Up));
			if (Type != (bRim ? EBlockType::Stargateum : EBlockType::Air))
			{
				return false;
			}
		}
	}
	return true;
}

const FStargate* UStargateComponent::FindGate(const FIntVector& Center) const
{
	return Gates.FindByPredicate([&Center](const FStargate& Gate) { return Gate.Center == Center; });
}

void UStargateComponent::OnBlockChanged(const FIntVector& Pos)
{
	// Vrata kojima je Pos u prstenu ili otvoru: slomljen prsten ili blok u otvoru ih gasi
	for (int32 Index = Gates.Num() - 1; Index >= 0; Index--)
	{
		const FStargate& Gate = Gates[Index];
		const FIntVector Offset = Pos - Gate.Center;
		const int32 Along = Offset.X * Gate.Normal.X + Offset.Y * Gate.Normal.Y;
		const int32 Side = Offset.X * Gate.Normal.Y + Offset.Y * Gate.Normal.X;
		if (Along == 0 && FMath::Abs(Side) <= RingRadius && FMath::Abs(Offset.Z) <= RingRadius && !IsRing(Gate.Center, Gate.Normal))
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[STARGATE] vrata ugasena: srediste (%d,%d,%d), os %s, promjena u (%d,%d,%d)"),
				Gate.Center.X, Gate.Center.Y, Gate.Center.Z, AxisName(Gate.Normal), Pos.X, Pos.Y, Pos.Z);
			if (AStargateEffectActor* Effects = Gate.Effects.Get())
			{
				Effects->Close();
				ClosingEffects.Add(Effects);
			}
			Gates.RemoveAt(Index);
		}
	}

	// Postavljen Stargateum moze biti bilo koji od 16 blokova oboda, u ravnini po X ili po Y
	const AVoxelWorld* World = GetVoxelWorld();
	if (!World || bBuildingArrivalGate || World->GetBlockTypeAt(Pos) != EBlockType::Stargateum)
	{
		return;
	}
	for (const FIntVector& Normal : GStargateNormals)
	{
		const FIntVector Lateral(Normal.Y, Normal.X, 0);
		for (int32 Up = -RingRadius; Up <= RingRadius; Up++)
		{
			for (int32 Side = -RingRadius; Side <= RingRadius; Side++)
			{
				if (FMath::Max(FMath::Abs(Side), FMath::Abs(Up)) != RingRadius)
				{
					continue;
				}
				const FIntVector Center = Pos - Lateral * Side - FIntVector(0, 0, Up);
				if (!FindGate(Center) && IsRing(Center, Normal))
				{
					FStargate Gate;
					Gate.Center = Center;
					Gate.Normal = Normal;
					AddGate(Gate);
				}
			}
		}
	}
}

void UStargateComponent::AddGate(FStargate Gate)
{
	AVoxelWorld* World = GetVoxelWorld();
	if (World)
	{
		// Kawoosh izlazi prema igracu koji je zatvorio prsten; dolazna vrata gledaju prema mjestu pojavljivanja (+os)
		int32 FrontSign = 1;
		if (!Gate.bArrival)
		{
			if (const APawn* Player = UGameplayStatics::GetPlayerPawn(World, 0))
			{
				const FVector Center = World->GridToWorld(Gate.Center.X, Gate.Center.Y, Gate.Center.Z);
				FrontSign = ((Player->GetActorLocation() - Center) | FVector(Gate.Normal)) < 0.0 ? -1 : 1;
			}
		}
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (AStargateEffectActor* Effects = World->GetWorld()->SpawnActor<AStargateEffectActor>(Params))
		{
			Effects->Init(World, Gate.Center, Gate.Normal, /*bDial=*/!Gate.bArrival, FrontSign);
			Gate.Effects = Effects;
		}
	}
	Gates.Add(Gate);
	UE_LOG(LogVoxelWorld, Warning, TEXT("[STARGATE] vrata aktivna: srediste (%d,%d,%d), os %s%s"),
		Gate.Center.X, Gate.Center.Y, Gate.Center.Z, AxisName(Gate.Normal), Gate.bArrival ? TEXT(", dolazna") : TEXT(""));
}

void UStargateComponent::AdvanceEffects(float DeltaSeconds)
{
	for (const FStargate& Gate : Gates)
	{
		if (AStargateEffectActor* Effects = Gate.Effects.Get())
		{
			Effects->Advance(DeltaSeconds);
		}
	}
	for (int32 Index = ClosingEffects.Num() - 1; Index >= 0; Index--)
	{
		AStargateEffectActor* Effects = ClosingEffects[Index].Get();
		if (Effects)
		{
			Effects->Advance(DeltaSeconds);
		}
		if (!Effects || Effects->GetPhase() == EStargatePhase::Closed)
		{
			if (Effects)
			{
				Effects->Destroy();
			}
			ClosingEffects.RemoveAt(Index);
		}
	}
}

void UStargateComponent::UpdateFrame(float DeltaSeconds)
{
	AdvanceEffects(DeltaSeconds);

	AVoxelWorld* World = GetVoxelWorld();
	const APawn* Player = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
	if (!Player)
	{
		bHasLastPlayerLocation = false;
		return;
	}
	const FVector Location = Player->GetActorLocation();
	const FVector Last = LastPlayerLocation;
	const bool bHadLast = bHasLastPlayerLocation;
	LastPlayerLocation = Location;
	bHasLastPlayerLocation = true;
	if (!bHadLast || Gates.Num() == 0)
	{
		return;
	}

	// Ravnina horizonta prolazi sredistem prstena; otvor je 3x3 bloka oko sredista
	const double HalfOpening = (RingRadius - 0.5) * AVoxelWorld::BlockSize;
	for (const FStargate& Gate : Gates)
	{
		const FVector Center = World->GridToWorld(Gate.Center.X, Gate.Center.Y, Gate.Center.Z);
		const FVector Normal(Gate.Normal);
		const FVector Lateral(Gate.GetLateral());
		const double Before = (Last - Center) | Normal;
		const double After = (Location - Center) | Normal;
		if ((Before < 0.0) == (After < 0.0) || Before == After)
		{
			continue;
		}
		const FVector Crossing = FMath::Lerp(Last, Location, Before / (Before - After)) - Center;
		if (FMath::Abs(Crossing | Lateral) > HalfOpening || FMath::Abs(Crossing.Z) > HalfOpening)
		{
			continue;
		}

		if (!Gate.IsOpen())
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[STARGATE] igrac prosao kroz vrata (%d,%d,%d) - horizont jos nije ustaljen"),
				Gate.Center.X, Gate.Center.Y, Gate.Center.Z);
			continue;
		}
		const FString& Destination = World->StargateDestination;
		if (Gate.bArrival || Destination.IsEmpty())
		{
			UE_LOG(LogVoxelWorld, Warning, TEXT("[STARGATE] igrac prosao kroz vrata (%d,%d,%d) - %s"), Gate.Center.X, Gate.Center.Y,
				Gate.Center.Z, Gate.bArrival ? TEXT("dolazna vrata jos ne vode nikamo") : TEXT("svijet nema odredista vrata"));
			continue;
		}
		UE_LOG(LogVoxelWorld, Warning, TEXT("[STARGATE] igrac prosao kroz vrata (%d,%d,%d) -> %s"), Gate.Center.X, Gate.Center.Y,
			Gate.Center.Z, *Destination);
		if (UWorldTravelSubsystem* Travel = UWorldTravelSubsystem::Get(World))
		{
			Travel->Travel(World, Destination, /*bByStargate=*/true);
		}
		return;
	}
}

bool UStargateComponent::BuildArrivalGate(const FIntPoint& Column)
{
	AVoxelWorld* World = GetVoxelWorld();
	if (!World)
	{
		return false;
	}
	// Os ne ovisi o seedu, kao ni mjesto pojavljivanja
	FRandomStream Random(static_cast<int32>(FPlatformTime::Cycles()));
	FStargate Gate;
	Gate.Normal = GStargateNormals[Random.RandRange(0, 1)];
	Gate.bArrival = true;
	const FIntVector Lateral = Gate.GetLateral();
	const int32 Ground = World->GetGroundHeightAt(Column.X, Column.Y);
	Gate.Center = FIntVector(Column.X, Column.Y, Ground + RingRadius);

	// Otvor i dva bloka ispred i iza vrata, od razine tla do vrha otvora
	for (int32 Along = -2; Along <= 2; Along++)
	{
		for (int32 Side = -(RingRadius - 1); Side <= RingRadius - 1; Side++)
		{
			for (int32 Up = -(RingRadius - 1); Up <= RingRadius - 1; Up++)
			{
				const FIntVector Cell = Gate.Center + Gate.Normal * Along + Lateral * Side + FIntVector(0, 0, Up);
				if (World->GetBlockTypeAt(Cell) != EBlockType::Air)
				{
					World->SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Air);
				}
			}
		}
	}

	// Prsten se ne aktivira usput (OnBlockChanged): vrata se dodaju kao dolazna
	bBuildingArrivalGate = true;
	for (int32 Up = -RingRadius; Up <= RingRadius; Up++)
	{
		for (int32 Side = -RingRadius; Side <= RingRadius; Side++)
		{
			if (FMath::Max(FMath::Abs(Side), FMath::Abs(Up)) == RingRadius)
			{
				const FIntVector Cell = Gate.Center + Lateral * Side + FIntVector(0, 0, Up);
				World->SetBlockType(Cell.X, Cell.Y, Cell.Z, EBlockType::Stargateum);
			}
		}
	}
	bBuildingArrivalGate = false;

	if (!IsRing(Gate.Center, Gate.Normal))
	{
		UE_LOG(LogVoxelWorld, Error, TEXT("[STARGATE] dolazna vrata u (%d,%d,%d) nisu nastala (chunk nije ucitan?)"),
			Gate.Center.X, Gate.Center.Y, Gate.Center.Z);
		return false;
	}
	AddGate(Gate);
	return true;
}

bool UStargateComponent::GetArrivalPlacement(FIntVector& OutCell, FIntVector& OutFacing) const
{
	const FStargate* Gate = Gates.FindByPredicate([](const FStargate& Candidate) { return Candidate.bArrival; });
	if (!Gate)
	{
		return false;
	}
	// Dva bloka ispred vrata, okrenut od njih: kao da je upravo izasao kroz horizont
	OutCell = Gate->Center + Gate->Normal * 2;
	OutFacing = Gate->Normal;
	return true;
}
