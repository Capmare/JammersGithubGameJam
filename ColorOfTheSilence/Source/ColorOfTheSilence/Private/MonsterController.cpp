#include "MonsterController.h"

#include "Components/StateTreeAIComponent.h"
#include "CotSObjectiveSubsystem.h"
#include "StateTree.h"
#include "MonsterCharacter.h"
#include "MonsterFreezeComponent.h"
#include "Navigation/PathFollowingComponent.h"

namespace
{
	constexpr float StuckCheckInterval{0.25f};
}

AMonsterController::AMonsterController()
{
	StateTreeComponent = CreateDefaultSubobject<UStateTreeAIComponent>(TEXT("StateTreeComponent"));
	StateTreeComponent->SetStartLogicAutomatically(false);
	StateTreeAsset = TSoftObjectPtr<UStateTree>(FSoftObjectPath(TEXT("/Game/AI/ST_Monster.ST_Monster")));
}

void AMonsterController::PostInitializeComponents()
{
	Super::PostInitializeComponents();

	if (UStateTree* Tree{StateTreeAsset.LoadSynchronous()}) StateTreeComponent->SetStateTree(Tree);
}

void AMonsterController::StopBehavior()
{
	StopMovement();
	if (StateTreeComponent->IsRunning())
	{
		UE_LOG(LogCotS, Log, TEXT("Monster AI: stop behavior"));
		StateTreeComponent->StopLogic(TEXT("Dormant"));
	}
}

void AMonsterController::ResetBehavior()
{
	UE_LOG(LogCotS, Log, TEXT("Monster AI: reset behavior (pawn %s, tree %s)"), *GetNameSafe(GetPawn()), *StateTreeAsset.ToString());
	StopMovement();
	if (StateTreeComponent->IsRunning()) StateTreeComponent->StopLogic(TEXT("Reset"));
	if (GetPawn()) StateTreeComponent->StartLogic();
}

// The tree needs a possessed pawn. A spawned controller begins play before it possesses, a placed one after.
void AMonsterController::BeginPlay()
{
	Super::BeginPlay();

	if (GetPawn()) ResetBehavior();
	GetWorldTimerManager().SetTimer(StuckTimer, this, &AMonsterController::CheckStuckMove, StuckCheckInterval, true);
}

void AMonsterController::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(StuckTimer);

	Super::EndPlay(Reason);
}

void AMonsterController::CheckStuckMove()
{
	const AMonsterCharacter* Monster{Cast<AMonsterCharacter>(GetPawn())};
	const UPathFollowingComponent* Follower{GetPathFollowingComponent()};
	const UMonsterFreezeComponent* Freeze{Monster ? Monster->GetFreezeComponent() : nullptr};
	const EPathFollowingStatus::Type Status{Follower ? Follower->GetStatus() : EPathFollowingStatus::Idle};
	const bool bTryingToMove{Status == EPathFollowingStatus::Moving || Status == EPathFollowingStatus::Waiting};
	const bool bWatch{Monster && StateTreeComponent->IsRunning() && bTryingToMove && !Monster->IsDormant() && !Monster->IsGrabbing() && !(Freeze && Freeze->IsFrozen())};

	if (!bWatch || FVector::Dist(Monster->GetActorLocation(), StuckAnchor) > StuckMoveDistance)
	{
		StuckTime = 0.f;
		if (Monster) StuckAnchor = Monster->GetActorLocation();
		return;
	}

	StuckTime += StuckCheckInterval;
	if (StuckTime < StuckMoveSeconds) return;

	UE_LOG(LogCotS, Log, TEXT("Monster AI: move is stuck for %.1f s (path status %d, %s). Restart the behavior."), StuckTime, static_cast<int32>(Status), *DescribeBehavior());
	StuckTime = 0.f;
	ResetBehavior();
}

void AMonsterController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	if (HasActorBegunPlay()) ResetBehavior();
}

FString AMonsterController::DescribeBehavior() const
{
	FString States;
#if WITH_GAMEPLAY_DEBUGGER
	for (const FName& Name : StateTreeComponent->GetActiveStateNames()) States += Name.ToString() + TEXT(" > ");
#endif
	const UPathFollowingComponent* Follower{GetPathFollowingComponent()};
	return FString::Printf(TEXT("running %d status %d path %d states [%s]"), StateTreeComponent->IsRunning(), static_cast<int32>(StateTreeComponent->GetStateTreeRunStatus()), Follower ? static_cast<int32>(Follower->GetStatus()) : -1, *States);
}
