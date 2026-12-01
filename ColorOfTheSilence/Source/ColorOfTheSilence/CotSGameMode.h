// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "CotSGameMode.generated.h"

UCLASS()
class COLOROFTHESILENCE_API ACotSGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	ACotSGameMode();

	// Resets UCotSObjectiveSubsystem before any actor's BeginPlay runs, so every fresh level load
	// (the first playthrough, or a restart after a win or a loss) starts with a clean key budget.
	// Without this, a game-instance-scoped subsystem like the objective tracker remembers the last
	// run's state across the level reload, and every KeySpot stays empty.
	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
};
