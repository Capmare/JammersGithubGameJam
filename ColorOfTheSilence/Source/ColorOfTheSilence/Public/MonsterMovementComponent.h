#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MonsterMovementComponent.generated.h"

UCLASS()
class COLOROFTHESILENCE_API UMonsterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	virtual float GetMaxSpeed() const override;

	void SetSpeedMultiplier(float NewMultiplier) { SpeedMultiplier = FMath::Max(NewMultiplier, 0.f); }
	float GetSpeedMultiplier() const { return SpeedMultiplier; }

private:
	float SpeedMultiplier{1.f};
};
