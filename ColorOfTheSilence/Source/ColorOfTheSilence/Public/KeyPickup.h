// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InteractableInterface.h"
#include "KeyPickup.generated.h"

class AKeySpot;
class USceneComponent;
class USphereComponent;
class USkeletalMeshComponent;
class UAnimationAsset;
class USkeletalMesh;
class UPrimitiveComponent;

/**
 * A key the player can pick up.
 *
 * Do not place these in the level. Put AKeySpot actors in the level instead.
 * The objective subsystem spawns this actor on a random spot.
 * You may place one by hand if you want a fixed key.
 *
 * The player must look at the key and press the interact key. Walking into it
 * does nothing. APlayerCharacter::TryPickUp finds this actor with a line trace
 * and calls PickUp on it. The key then tells the objective subsystem.
 */
UCLASS(Blueprintable, BlueprintType)
class COLOROFTHESILENCE_API AKeyPickup : public AActor, public IInteractableInterface
{
	GENERATED_BODY()

public:
	AKeyPickup();

	// Interface call from the player interact key.
	virtual void PickUp_Implementation(AActor* Interactor) override;

	/** The spot that spawned this key. Null for a hand placed key. */
	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "CotS")
	AKeySpot* GetSourceSpot() const;

	void SetSourceSpot(AKeySpot* Spot);

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "CotS")
	bool IsCollected() const { return bCollected; }

	UFUNCTION(BlueprintCallable, BlueprintPure, Category = "CotS")
	bool IsHeld() const { return bHeld; }

	void Launch(const FVector& Velocity, bool bMakeNoise = true);

	/**
	 * Give this key to the player.
	 * Collector is the pawn that pressed the interact key on this key.
	 * Returns false if the game is over, or if this key was already collected.
	 */
	UFUNCTION(BlueprintCallable, Category = "CotS")
	bool Collect(AActor* Collector);

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void BeginPlay() override;
	virtual void NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, bool bSelfMoved, FVector HitLocation, FVector HitNormal, FVector NormalImpulse, const FHitResult& Hit) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CotS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> PhysicsBody{};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CotS", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> KeyRoot{};

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CotS|Visual", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USkeletalMeshComponent> KeySkeletalMesh{};

	// Loops on KeySkeletalMesh from BeginPlay, for example Anim_KeyWingFlap. Empty uses Anim to Play of the mesh, also in a loop
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Visual", meta = (AllowPrivateAccess = "true"))
	TSoftObjectPtr<UAnimationAsset> IdleAnim{FSoftObjectPath{TEXT("/Game/Characters/AdditionalAnim/Anim_KeyWingFlap.Anim_KeyWingFlap")}};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Visual", meta = (AllowPrivateAccess = "true"))
	TSoftObjectPtr<USkeletalMesh> KeyMesh{FSoftObjectPath{TEXT("/Game/Characters/AdditionalAnim/R_Key.R_Key")}};

	// R_Key has no physics asset, so its bounds ignore the animation and the camera can cull the key
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Visual", meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	float KeyBoundsScale{4.f};

	/** The player interact ray hits this volume. Pawns walk through it. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "CotS|Interact", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> InteractVolume{};

	/**
	 * Radius of the volume the player must hit with the interact ray.
	 * Keep this small. The camera arm also casts on this channel, so a big volume can push the camera.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Interact", meta = (AllowPrivateAccess = "true", ClampMin = "1.0"))
	float InteractRadius{50.f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Throw", meta = (AllowPrivateAccess = "true", ClampMin = "0.01"))
	float HeldScale{0.1f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Throw", meta = (AllowPrivateAccess = "true", ClampMin = "1"))
	float CollisionRadius{15.f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Throw", meta = (AllowPrivateAccess = "true", ClampMin = "0.1"))
	float MassKg{0.5f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Throw", meta = (AllowPrivateAccess = "true", ClampMin = "0", ClampMax = "1"))
	float GroundNormalMinZ{0.7f};

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS|Throw", meta = (AllowPrivateAccess = "true", ClampMin = "0"))
	float ImpactHintStrength{1.f};

	/** Only a pawn the player controls can collect the key. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "CotS", meta = (AllowPrivateAccess = "true"))
	bool bPlayerOnly{true};

private:
	void FreezePhysics();
	void PlayIdleAnim() const;
	void SetHeld(bool bNewHeld);

	TWeakObjectPtr<AKeySpot> SourceSpot{};
	FTimerHandle FreezeTimer{};
	FVector GroundScale{FVector::OneVector};
	bool bCollected{};
	bool bHeld{};
	bool bLaunched{};
	bool bThrownPending{};
};
