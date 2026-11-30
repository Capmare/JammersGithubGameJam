#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "MonsterController.generated.h"

class UStateTree;
class UStateTreeAIComponent;

UCLASS()
class COLOROFTHESILENCE_API AMonsterController : public AAIController
{
	GENERATED_BODY()

public:
	AMonsterController();

	virtual void PostInitializeComponents() override;

	void ResetBehavior();
	void StopBehavior();

	FString DescribeBehavior() const;

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "CotS")
	TSoftObjectPtr<UStateTree> StateTreeAsset{};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CotS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStateTreeAIComponent> StateTreeComponent{};

	// A move request that makes no progress for this long restarts the State Tree
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS", meta = (ClampMin = "0.5"))
	float StuckMoveSeconds{3.f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS", meta = (ClampMin = "0"))
	float StuckMoveDistance{50.f};

private:
	void CheckStuckMove();

	FTimerHandle StuckTimer{};
	FVector StuckAnchor{FVector::ZeroVector};
	float StuckTime{};
};
