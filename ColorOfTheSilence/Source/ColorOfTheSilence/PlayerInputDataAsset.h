// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "InputAction.h"
#include "Engine/DataAsset.h"
#include "PlayerInputDataAsset.generated.h"

/**
 * REMEMBER TO ADD NEW VALIDATION FOR EACH INPUT
 */
UCLASS(Blueprintable)
class COLOROFTHESILENCE_API UPlayerInputDataAsset : public UDataAsset
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintCallable)
	bool CheckAllBindingsValid();
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Movement{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Look{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Sprint{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Paint{};
	
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Interact{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Calm{};

	// Hold to aim
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Aim{};

	// Press while aiming to throw
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Throw{};

	// Press to crouch or stand up
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Crouch{};

	// Press to play the jump montage
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS")
	TObjectPtr<UInputAction> Jump{};

	// Press to play the backflip emote
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS|Emotes")
	TObjectPtr<UInputAction> Backflip{};

	// Press to play the scuba emote
	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS|Emotes")
	TObjectPtr<UInputAction> Scuba{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS|Emotes")
	TObjectPtr<UInputAction> Twerk{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS|Emotes")
	TObjectPtr<UInputAction> UpEmote{};

	UPROPERTY(EditDefaultsOnly, BlueprintReadWrite, Category = "CotS|Emotes")
	TObjectPtr<UInputAction> ExitGame{};

	
};
