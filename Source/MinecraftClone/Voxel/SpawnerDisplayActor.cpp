#include "SpawnerDisplayActor.h"
#include "BlockLightReceiverComponent.h"
#include "CreatureBase.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace
{
	/** SpawnerRenderer.submitEntityInSpawner: translate(0.5, 0.4, 0.5), pa translate(0, -0.2, 0) i zakret -30 oko x */
	constexpr float GSpawnerPivotHeight = 0.4f;
	constexpr float GSpawnerLeanDrop = 0.2f;
	constexpr float GSpawnerLeanDegrees = 30.f;

	/** TrialSpawnerRenderer.extractSpawnerData: scale = 0.53125, / max(sirina, visina) kad je veca od 1 */
	constexpr float GSpawnerEntityScale = 0.53125f;
}

ASpawnerDisplayActor::ASpawnerDisplayActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Pivot = CreateDefaultSubobject<USceneComponent>(TEXT("Pivot"));
	Pivot->SetupAttachment(Root);
	Lean = CreateDefaultSubobject<USceneComponent>(TEXT("Lean"));
	Lean->SetupAttachment(Pivot);
	Mesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Mesh"));
	Mesh->SetupAttachment(Lean);
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetCanEverAffectNavigation(false);
	Mesh->SetGenerateOverlapEvents(false);
	LightReceiver = CreateDefaultSubobject<UBlockLightReceiverComponent>(TEXT("LightReceiver"));
}

void ASpawnerDisplayActor::SetCreature(FName InEntity, TSubclassOf<ACreatureBase> Class, float Width, float Height, float BlockSize)
{
	Entity = InEntity;
	CellSize = BlockSize;
	const ACreatureBase* Defaults = Class ? Class->GetDefaultObject<ACreatureBase>() : nullptr;
	const USkeletalMeshComponent* Template = Defaults ? Defaults->GetMesh() : nullptr;
	if (!Template)
	{
		Mesh->SetSkeletalMeshAsset(nullptr);
		return;
	}

	// Mesh, materijali i animacija iz zadanog objekta klase (BP_Sheep, BP_Zombie), bez logike stvorenja
	Mesh->SetSkeletalMeshAsset(Template->GetSkeletalMeshAsset());
	for (int32 Index = 0; Index < Template->GetNumMaterials(); Index++)
	{
		Mesh->SetMaterial(Index, Template->GetMaterial(Index));
	}
	if (Template->GetAnimationMode() == EAnimationMode::AnimationBlueprint && Template->AnimClass)
	{
		Mesh->SetAnimInstanceClass(Template->AnimClass);
	}
	// Stvorenje za prikaz se ne tickuje (ageInTicks ostaje 0): poza se izracuna jednom i stoji
	Mesh->TickAnimation(0.f, false);
	Mesh->RefreshBoneTransforms();
	Mesh->bPauseAnims = true;

	// Stopala stvorenja u ishodistu: mesh je u liku smjesten prema sredini kapsule. Minecraftovo stvorenje s
	// yRot 0 gleda na jug (+z, nas +Y), a nas lik gleda u +X svog actora, pa jos 90 stupnjeva oko okomite osi.
	const float HalfHeight = Defaults->GetCapsuleComponent() ? Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 0.f;
	FTransform Relative = Template->GetRelativeTransform();
	Relative.AddToTranslation(FVector(0.f, 0.f, HalfHeight));
	Mesh->SetRelativeTransform(Relative * FTransform(FRotator(0.f, 90.f, 0.f)));

	const float Largest = FMath::Max(Width, Height);
	DisplayScale = Largest > 1.f ? GSpawnerEntityScale / Largest : GSpawnerEntityScale;

	// Minecraftov zakret oko x za -30 nase +Z (gore) salje prema -Y (sjever): tijelo se nagne unatrag
	Pivot->SetRelativeLocation(FVector(0.f, 0.f, (GSpawnerPivotHeight - 0.5f) * BlockSize));
	Lean->SetRelativeLocation(FVector(0.f, 0.f, -GSpawnerLeanDrop * BlockSize));
	Lean->SetRelativeRotation(FQuat(FVector::XAxisVector, FMath::DegreesToRadians(GSpawnerLeanDegrees)));
	Lean->SetRelativeScale3D(FVector(DisplayScale));
	LightReceiver->UpdateNow();
}

void ASpawnerDisplayActor::SetSpinDegrees(float Degrees)
{
	// Axis.YP.rotationDegrees(spin): Minecraftov zakret oko y za kut a je u nasim osima zakret oko Z za -a
	SpinDegrees = Degrees;
	Pivot->SetRelativeRotation(FQuat(FVector::ZAxisVector, FMath::DegreesToRadians(-Degrees)));
}

FString ASpawnerDisplayActor::GetMeshName() const
{
	const USkeletalMesh* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	return Asset ? Asset->GetName() : FString(TEXT("nema"));
}
