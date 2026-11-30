#include "MonsterMovementComponent.h"

float UMonsterMovementComponent::GetMaxSpeed() const
{
	return Super::GetMaxSpeed() * SpeedMultiplier;
}
