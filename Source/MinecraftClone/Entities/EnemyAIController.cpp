#include "EnemyAIController.h"
#include "EnemyBase.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "VoxelNavigation.h"
#include "MinecraftClone.h"

AEnemyAIController::AEnemyAIController()
{
	// Create Behavior Tree and Blackboard components
	BehaviorTreeComponent = CreateDefaultSubobject<UBehaviorTreeComponent>(TEXT("BehaviorTreeComponent"));
	BlackboardComponent = CreateDefaultSubobject<UBlackboardComponent>(TEXT("BlackboardComponent"));

	// Use blackboard from this controller
	Blackboard = BlackboardComponent;

	DefaultNavigationFilterClass = UNavFilter_NoWater::StaticClass();
}

void AEnemyAIController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	// Na kopnu put nikad ne ulazi u more; mob koji je ipak u moru smije kroz vodu van
	DefaultNavigationFilterClass = VoxelNav::FilterFor(GetPawn());
}

void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	AEnemyBase* Enemy = Cast<AEnemyBase>(InPawn);
	if (!Enemy)
	{
		UE_LOG(LogVoxelCreatures, Error, TEXT("EnemyAIController: Possessed pawn is not an AEnemyBase!"));
		return;
	}

	// Get behavior tree from enemy
	UBehaviorTree* BehaviorTree = Enemy->GetBehaviorTree();
	if (!BehaviorTree)
	{
		UE_LOG(LogVoxelCreatures, Warning, TEXT("EnemyAIController: No BehaviorTree set on %s"), *Enemy->GetName());
		return;
	}

	// Initialize blackboard
	if (BehaviorTree->BlackboardAsset)
	{
		BlackboardComponent->InitializeBlackboard(*BehaviorTree->BlackboardAsset);
		UE_LOG(LogVoxelCreatures, Log, TEXT("EnemyAIController: Blackboard initialized for %s"), *Enemy->GetName());
	}

	// Start behavior tree
	BehaviorTreeComponent->StartTree(*BehaviorTree);
	UE_LOG(LogVoxelCreatures, Log, TEXT("EnemyAIController: Started BehaviorTree for %s"), *Enemy->GetName());
}

void AEnemyAIController::OnUnPossess()
{
	// Stop behavior tree
	if (BehaviorTreeComponent)
	{
		BehaviorTreeComponent->StopTree();
	}

	Super::OnUnPossess();
}

AEnemyBase* AEnemyAIController::GetControlledEnemy() const
{
	return Cast<AEnemyBase>(GetPawn());
}
