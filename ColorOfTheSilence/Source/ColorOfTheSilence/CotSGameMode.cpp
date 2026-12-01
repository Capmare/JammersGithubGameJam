// Fill out your copyright notice in the Description page of Project Settings.


#include "CotSGameMode.h"

#include "CotSObjectiveSubsystem.h"
#include "PlayerCharacter.h"

ACotSGameMode::ACotSGameMode()
{
	DefaultPawnClass = APlayerCharacter::StaticClass();
}

void ACotSGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);

	if (UCotSObjectiveSubsystem* Subsystem{UCotSObjectiveSubsystem::Get(this)}) Subsystem->ResetObjectives();
}
