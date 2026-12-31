#include "StargateEffectActor.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MinecraftClone.h"
#include "MinecraftCloneSettings.h"
#include "VoxelWorld.h"

namespace
{
	const TCHAR* GPlaneMeshPath = TEXT("/Engine/BasicShapes/Plane.Plane");
	const TCHAR* GSphereMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	const TCHAR* GCubeMeshPath = TEXT("/Engine/BasicShapes/Cube.Cube");

	/** Engineovi oblici su 100 UU, kao blok */
	constexpr double GMeshSize = 100.0;

	/** Otvor je 3x3 bloka */
	constexpr double GOpeningBlocks = 3.0;

	/** Sirina kawoosha u blokovima (malo uza od otvora) */
	constexpr double GKawooshWidthBlocks = 2.6;

	/** Sjaj chevrona malo veci od bloka, da ne treperi s njegovim stranicama */
	constexpr double GChevronGlowScale = 1.04;

	/** Svjetla (kandele) i dometi (UU); vrijednosti su polazne, za pregled u editoru */
	constexpr float GHorizonLightCandelas = 60.f;
	constexpr float GHorizonLightRadius = 1000.f;
	constexpr float GChevronLightCandelas = 8.f;
	constexpr float GChevronLightRadius = 350.f;
	const FLinearColor GHorizonLightColor(0.30f, 0.60f, 1.00f);
	const FLinearColor GChevronLightColor(1.00f, 0.45f, 0.05f);

	/** Zvukovi iz serije nisu u repou; dok ih nema, sviraju postojeci zvucni dogadaji */
	const FName GChevronSound = TEXT("block.iron_trapdoor.close");
	const FName GKawooshSound = TEXT("entity.arrow.shoot");
	const FName GClosingSound = TEXT("block.iron_door.close");

	const TCHAR* PhaseName(EStargatePhase Phase)
	{
		switch (Phase)
		{
		case EStargatePhase::Dialing: return TEXT("biranje");
		case EStargatePhase::Kawoosh: return TEXT("kawoosh");
		case EStargatePhase::Established: return TEXT("horizont ustaljen");
		case EStargatePhase::Closing: return TEXT("gasenje");
		case EStargatePhase::Closed: return TEXT("ugaseno");
		}
		return TEXT("?");
	}

	UPointLightComponent* MakeLight(AActor* Owner, USceneComponent* Parent, const TCHAR* Name, const FLinearColor& Color, float Radius)
	{
		UPointLightComponent* Light = Owner->CreateDefaultSubobject<UPointLightComponent>(Name);
		Light->SetupAttachment(Parent);
		Light->SetIntensityUnits(ELightUnits::Candelas);
		Light->SetLightColor(Color);
		Light->SetAttenuationRadius(Radius);
		Light->SetCastShadows(false);
		Light->SetVisibility(false);
		return Light;
	}

	UStaticMeshComponent* MakeMesh(AActor* Owner, USceneComponent* Parent, const TCHAR* Name)
	{
		UStaticMeshComponent* Mesh = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Mesh->SetupAttachment(Parent);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetVisibility(false);
		return Mesh;
	}
}

AStargateEffectActor::AStargateEffectActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Horizon = MakeMesh(this, Root, TEXT("Horizon"));
	Kawoosh = MakeMesh(this, Root, TEXT("Kawoosh"));
	HorizonLight = MakeLight(this, Root, TEXT("HorizonLight"), GHorizonLightColor, GHorizonLightRadius);
	for (int32 Index = 0; Index < ChevronCount; Index++)
	{
		Chevrons.Add(MakeMesh(this, Root, *FString::Printf(TEXT("Chevron%d"), Index + 1)));
		ChevronLights.Add(MakeLight(this, Root, *FString::Printf(TEXT("ChevronLight%d"), Index + 1), GChevronLightColor, GChevronLightRadius));
	}
}

FIntPoint AStargateEffectActor::GetChevronOffset(int32 Index)
{
	// Kao u seriji: od gornjeg kuta niz jednu stranu, pa uz drugu, gornji srednji posljednji
	static const FIntPoint Offsets[ChevronCount] = {
		FIntPoint(2, 2), FIntPoint(2, 0), FIntPoint(2, -2), FIntPoint(-2, -2), FIntPoint(-2, 0), FIntPoint(-2, 2), FIntPoint(0, 2) };
	return Offsets[FMath::Clamp(Index, 0, ChevronCount - 1)];
}

EStargatePhase AStargateEffectActor::GetDialPhaseAt(float T, int32& OutLitChevrons)
{
	OutLitChevrons = FMath::Clamp(FMath::FloorToInt(T / ChevronInterval), 0, ChevronCount);
	if (T < KawooshStart)
	{
		return EStargatePhase::Dialing;
	}
	return T < EstablishedStart ? EStargatePhase::Kawoosh : EStargatePhase::Established;
}

float AStargateEffectActor::GetKawooshDepthAt(float T)
{
	if (T <= 0.f || T >= KawooshDuration)
	{
		return 0.f;
	}
	// Brz izlazak (usporava pri vrhu), sporiji povratak
	const float OutTime = KawooshDuration * KawooshOutFraction;
	if (T < OutTime)
	{
		const float U = T / OutTime;
		return KawooshMaxDepth * (1.f - FMath::Square(1.f - U));
	}
	const float U = (T - OutTime) / (KawooshDuration - OutTime);
	return KawooshMaxDepth * (1.f - U * U * (3.f - 2.f * U));
}

void AStargateEffectActor::Init(AVoxelWorld* InWorld, const FIntVector& Center, const FIntVector& Normal, bool bDial, int32 InFrontSign)
{
	VoxelWorld = InWorld;
	GateCenter = Center;
	GateNormal = Normal;
	FrontSign = InFrontSign < 0 ? -1 : 1;
	Elapsed = 0.f;
	LitChevrons = 0;

	const FVector N(Normal);
	const FVector Lateral(Normal.Y, Normal.X, 0.0);
	SetActorLocationAndRotation(InWorld->GridToWorld(Center.X, Center.Y, Center.Z), FRotator::ZeroRotator);

	const UMinecraftCloneSettings* Settings = GetDefault<UMinecraftCloneSettings>();
	UStaticMesh* Plane = LoadObject<UStaticMesh>(nullptr, GPlaneMeshPath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, GSphereMeshPath);
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, GCubeMeshPath);

	// Ravnina (normala +Z) okrenuta prema osi vrata, 3x3 bloka; materijal je dvostran
	Horizon->SetStaticMesh(Plane);
	Horizon->SetMaterial(0, UMinecraftCloneSettings::Load(Settings->StargateHorizonMaterial));
	Horizon->SetRelativeRotation(FRotationMatrix::MakeFromZX(N, FVector::UpVector).Rotator());
	Horizon->SetRelativeScale3D(FVector(GOpeningBlocks, GOpeningBlocks, 1.0));

	// Kugla rastegnuta po osi vrata (lokalni X); mjerilo po X postavlja UpdateVisuals iz dubine
	Kawoosh->SetStaticMesh(Sphere);
	if (UMaterialInterface* KawooshBase = UMinecraftCloneSettings::Load(Settings->StargateKawooshMaterial))
	{
		KawooshMaterial = UMaterialInstanceDynamic::Create(KawooshBase, this);
		Kawoosh->SetMaterial(0, KawooshMaterial);
	}
	Kawoosh->SetRelativeRotation(FRotationMatrix::MakeFromX(N * FrontSign).Rotator());

	UMaterialInterface* ChevronMaterial = UMinecraftCloneSettings::Load(Settings->StargateChevronMaterial);
	for (int32 Index = 0; Index < ChevronCount; Index++)
	{
		const FIntPoint Offset = GetChevronOffset(Index);
		const FVector Location = (Lateral * Offset.X + FVector::UpVector * Offset.Y) * AVoxelWorld::BlockSize;
		Chevrons[Index]->SetStaticMesh(Cube);
		Chevrons[Index]->SetMaterial(0, ChevronMaterial);
		Chevrons[Index]->SetRelativeLocation(Location);
		Chevrons[Index]->SetRelativeScale3D(FVector(GChevronGlowScale * AVoxelWorld::BlockSize / GMeshSize));
		ChevronLights[Index]->SetRelativeLocation(Location);
	}

	SetPhase(bDial ? EStargatePhase::Dialing : EStargatePhase::Established);
	UpdateVisuals();
}

void AStargateEffectActor::Advance(float DeltaSeconds)
{
	if (Phase == EStargatePhase::Closed)
	{
		return;
	}
	Elapsed += DeltaSeconds;
	AVoxelWorld* World = VoxelWorld.Get();

	if (Phase == EStargatePhase::Closing)
	{
		ClosingElapsed += DeltaSeconds;
		if (ClosingElapsed >= ClosingDuration)
		{
			SetPhase(EStargatePhase::Closed);
		}
	}
	else if (Phase == EStargatePhase::Dialing || Phase == EStargatePhase::Kawoosh)
	{
		int32 Lit = 0;
		const EStargatePhase DialPhase = GetDialPhaseAt(Elapsed, Lit);
		while (LitChevrons < Lit)
		{
			LitChevrons++;
			UE_LOG(LogVoxelWorld, Log, TEXT("[STARGATE] chevron %d zakljucan, t=%.2f s"), LitChevrons, Elapsed);
			if (World)
			{
				const FIntPoint Offset = GetChevronOffset(LitChevrons - 1);
				const FIntVector Lateral(GateNormal.Y, GateNormal.X, 0);
				const FIntVector Cell = GateCenter + Lateral * Offset.X + FIntVector(0, 0, Offset.Y);
				World->PlayEventSoundAt(Cell, GChevronSound, 1.f, 0.8f);
			}
		}
		if (DialPhase != Phase)
		{
			SetPhase(DialPhase);
			if (DialPhase == EStargatePhase::Kawoosh && World)
			{
				World->PlayEventSoundAt(GateCenter, GKawooshSound, 2.f, 0.5f);
			}
		}
	}
	UpdateVisuals();
}

void AStargateEffectActor::Close()
{
	if (Phase == EStargatePhase::Closing || Phase == EStargatePhase::Closed)
	{
		return;
	}
	// Bez horizonta nema se sto uvuci
	const bool bHadHorizon = Phase == EStargatePhase::Kawoosh || Phase == EStargatePhase::Established;
	ClosingElapsed = 0.f;
	LitChevrons = 0;
	KawooshDepth = 0.f;
	SetPhase(bHadHorizon ? EStargatePhase::Closing : EStargatePhase::Closed);
	if (bHadHorizon)
	{
		if (AVoxelWorld* World = VoxelWorld.Get())
		{
			World->PlayEventSoundAt(GateCenter, GClosingSound, 1.f, 0.6f);
		}
	}
	UpdateVisuals();
}

float AStargateEffectActor::GetHorizonScale() const
{
	switch (Phase)
	{
	case EStargatePhase::Kawoosh:
	case EStargatePhase::Established:
		return 1.f;
	case EStargatePhase::Closing:
		return FMath::Clamp(1.f - ClosingElapsed / ClosingDuration, 0.f, 1.f);
	default:
		return 0.f;
	}
}

bool AStargateEffectActor::HasVisuals() const
{
	return Horizon->GetStaticMesh() && Horizon->GetMaterial(0) && Kawoosh->GetStaticMesh() && KawooshMaterial
		&& Chevrons[0]->GetStaticMesh() && Chevrons[0]->GetMaterial(0);
}

void AStargateEffectActor::SetPhase(EStargatePhase NewPhase)
{
	if (Phase == NewPhase && Elapsed > 0.f)
	{
		return;
	}
	Phase = NewPhase;
	UE_LOG(LogVoxelWorld, Log, TEXT("[STARGATE] vrata (%d,%d,%d): %s, t=%.2f s"), GateCenter.X, GateCenter.Y, GateCenter.Z,
		PhaseName(NewPhase), Elapsed);
}

void AStargateEffectActor::UpdateVisuals()
{
	// Horizont: cijeli otvor, pri gasenju se smanjuje prema sredini; svjetlo lagano treperi kao odsjaj vode
	const float HorizonScale = GetHorizonScale();
	Horizon->SetVisibility(HorizonScale > 0.f);
	Horizon->SetRelativeScale3D(FVector(GOpeningBlocks * HorizonScale, GOpeningBlocks * HorizonScale, 1.0));
	const float Shimmer = 0.85f + 0.10f * FMath::Sin(Elapsed * 7.3f) + 0.05f * FMath::Sin(Elapsed * 17.9f);
	HorizonLight->SetVisibility(HorizonScale > 0.f);
	HorizonLight->SetIntensity(GHorizonLightCandelas * HorizonScale * Shimmer);

	// Kawoosh: kugla kojoj je straznji rub u ravnini horizonta, a prednji na dubini
	KawooshDepth = Phase == EStargatePhase::Kawoosh ? GetKawooshDepthAt(Elapsed - KawooshStart) : 0.f;
	Kawoosh->SetVisibility(KawooshDepth > 1.f);
	if (KawooshDepth > 1.f)
	{
		const FVector Forward = FVector(GateNormal) * FrontSign;
		Kawoosh->SetRelativeLocation(Forward * (KawooshDepth * 0.5));
		Kawoosh->SetRelativeScale3D(FVector(KawooshDepth / GMeshSize, GKawooshWidthBlocks, GKawooshWidthBlocks));
		if (KawooshMaterial)
		{
			// Vrtlog je najgusci na vrhu izlaska i prozirniji dok se vraca
			KawooshMaterial->SetScalarParameterValue(TEXT("Opacity"), 0.35f + 0.5f * KawooshDepth / KawooshMaxDepth);
		}
	}

	for (int32 Index = 0; Index < ChevronCount; Index++)
	{
		const bool bLit = Index < LitChevrons;
		Chevrons[Index]->SetVisibility(bLit);
		ChevronLights[Index]->SetVisibility(bLit);
		ChevronLights[Index]->SetIntensity(GChevronLightCandelas);
	}
}
