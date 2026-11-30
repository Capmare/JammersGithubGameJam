// Fill out your copyright notice in the Description page of Project Settings.


#include "KeyPickup.h"

#include "CotSObjectiveSubsystem.h"
#include "Components/SphereComponent.h"
#include "Animation/AnimationAsset.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/Pawn.h"
#include "KeySpot.h"
#include "CotSMonsterDirector.h"
#include "TimerManager.h"
#include "PhysicalMaterials/PhysicalMaterial.h"

AKeyPickup::AKeyPickup()
{
	PhysicsBody = CreateDefaultSubobject<USphereComponent>(TEXT("PhysicsBody"));
	SetRootComponent(PhysicsBody);
	PhysicsBody->InitSphereRadius(CollisionRadius);
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	PhysicsBody->SetSimulatePhysics(false);
	PhysicsBody->SetNotifyRigidBodyCollision(true);
	PhysicsBody->SetCanEverAffectNavigation(false);
	PhysicsBody->BodyInstance.DOFMode = EDOFMode::SixDOF;
	PhysicsBody->BodyInstance.bLockXRotation = true;
	PhysicsBody->BodyInstance.bLockYRotation = true;
	PhysicsBody->BodyInstance.bLockZRotation = true;

	KeyRoot = CreateDefaultSubobject<USceneComponent>(TEXT("KeyRoot"));
	KeyRoot->SetupAttachment(PhysicsBody);

	// A new name, so the old static mesh settings in BP_KeyPickup do not load into a component of another class
	KeySkeletalMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("KeySkeletalMesh"));
	KeySkeletalMesh->SetupAttachment(KeyRoot);
	KeySkeletalMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	KeySkeletalMesh->SetGenerateOverlapEvents(false);

	InteractVolume = CreateDefaultSubobject<USphereComponent>(TEXT("InteractVolume"));
	InteractVolume->SetupAttachment(KeyRoot);
	InteractVolume->SetSphereRadius(InteractRadius);
	InteractVolume->SetCollisionObjectType(ECC_WorldDynamic);
	InteractVolume->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	InteractVolume->SetCollisionResponseToAllChannels(ECR_Ignore);
	InteractVolume->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
	InteractVolume->SetGenerateOverlapEvents(false);
	InteractVolume->SetCanEverAffectNavigation(false);
}

void AKeyPickup::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);

	if (!KeySkeletalMesh->GetSkeletalMeshAsset() && !KeyMesh.IsNull())
	{
		if (USkeletalMesh* Mesh{KeyMesh.LoadSynchronous()}) KeySkeletalMesh->SetSkeletalMeshAsset(Mesh);
		else UE_LOG(LogCotS, Warning, TEXT("Key '%s' cannot load the mesh %s."), *GetName(), *KeyMesh.ToString());
	}
}

void AKeyPickup::BeginPlay()
{
	Super::BeginPlay();

	InteractVolume->SetSphereRadius(InteractRadius);
	PhysicsBody->SetSphereRadius(CollisionRadius);
	PhysicsBody->SetMassOverrideInKg(NAME_None, MassKg);

	UPhysicalMaterial* PhysMaterial{NewObject<UPhysicalMaterial>(this)};
	PhysMaterial->Restitution = 0.f;
	PhysMaterial->Friction = 1.f;
	PhysMaterial->bOverrideRestitutionCombineMode = true;
	PhysMaterial->RestitutionCombineMode = EFrictionCombineMode::Min;
	PhysicsBody->SetPhysMaterialOverride(PhysMaterial);

	KeySkeletalMesh->SetBoundsScale(KeyBoundsScale);
	GroundScale = KeyRoot->GetRelativeScale3D();
	PlayIdleAnim();
}

void AKeyPickup::PlayIdleAnim() const
{
	UAnimationAsset* Anim{IdleAnim.IsNull() ? KeySkeletalMesh->AnimationData.AnimToPlay.Get() : IdleAnim.LoadSynchronous()};
	if (!Anim || !KeySkeletalMesh->GetSkeletalMeshAsset()) return;

	KeySkeletalMesh->PlayAnimation(Anim, true);
	UE_LOG(LogCotS, Verbose, TEXT("Key '%s' loops %s on %s."), *GetName(), *Anim->GetName(), *GetNameSafe(KeySkeletalMesh->GetSkeletalMeshAsset()));
}

void AKeyPickup::PickUp_Implementation(AActor* Interactor)
{
	if (bHeld || !Interactor)
	{
		UE_LOG(LogCotS, Verbose, TEXT("Key '%s' ignores the interact call. Held: %d"), *GetName(), bHeld ? 1 : 0);
		return;
	}

	if (bPlayerOnly)
	{
		const APawn* InteractingPawn{Cast<APawn>(Interactor)};
		if (!InteractingPawn || !InteractingPawn->IsPlayerControlled())
		{
			UE_LOG(LogCotS, Verbose, TEXT("Key '%s' ignores '%s'. The caller is not a player controlled pawn."), *GetName(), *Interactor->GetName());
			return;
		}
	}

	if (bCollected || Collect(Interactor)) SetHeld(true);
}

void AKeyPickup::SetHeld(const bool bNewHeld)
{
	bHeld = bNewHeld;
	bLaunched = false;
	GetWorldTimerManager().ClearTimer(FreezeTimer);
	FreezeTimer.Invalidate();
	PhysicsBody->SetSimulatePhysics(false);
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorEnableCollision(!bNewHeld);
	KeyRoot->SetRelativeScale3D(bNewHeld ? GroundScale * HeldScale : GroundScale);
}

void AKeyPickup::Launch(const FVector& Velocity, const bool bMakeNoise)
{
	SetHeld(false);
	bLaunched = true;
	bThrownPending = bMakeNoise;
	PhysicsBody->SetCollisionProfileName(TEXT("PhysicsActor"));
	PhysicsBody->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	PhysicsBody->SetCollisionResponseToChannel(ECC_Camera, ECR_Ignore);
	PhysicsBody->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	PhysicsBody->SetEnableGravity(true);
	PhysicsBody->SetSimulatePhysics(true);
	PhysicsBody->WakeAllRigidBodies();
	PhysicsBody->SetPhysicsLinearVelocity(Velocity);
	PhysicsBody->SetPhysicsAngularVelocityInDegrees(FVector::ZeroVector);
	PlayIdleAnim();
}

void AKeyPickup::FreezePhysics()
{
	FreezeTimer.Invalidate();
	bLaunched = false;
	PhysicsBody->SetSimulatePhysics(false);
	PhysicsBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetActorRotation(FRotator{0.0, GetActorRotation().Yaw, 0.0});
	PlayIdleAnim();
}

void AKeyPickup::NotifyHit(UPrimitiveComponent* MyComp, AActor* Other, UPrimitiveComponent* OtherComp, const bool bSelfMoved, const FVector HitLocation, const FVector HitNormal, const FVector NormalImpulse, const FHitResult& Hit)
{
	Super::NotifyHit(MyComp, Other, OtherComp, bSelfMoved, HitLocation, HitNormal, NormalImpulse, Hit);

	if (bLaunched && Hit.ImpactNormal.Z >= GroundNormalMinZ && !FreezeTimer.IsValid())
	{
		FreezeTimer = GetWorldTimerManager().SetTimerForNextTick(this, &AKeyPickup::FreezePhysics);
	}

	if (!bThrownPending) return;

	bThrownPending = false;
	if (ImpactHintStrength > 0.f) UCotSMonsterDirector::SendHint(this, HitLocation, ImpactHintStrength, TEXT("KeyImpact"));
}

AKeySpot* AKeyPickup::GetSourceSpot() const
{
	return SourceSpot.Get();
}

void AKeyPickup::SetSourceSpot(AKeySpot* Spot)
{
	SourceSpot = Spot;
}

bool AKeyPickup::Collect(AActor* Collector)
{
	if (!Collector)
	{
		UE_LOG(LogCotS, Warning, TEXT("Key '%s' got a null collector."), *GetName());
		return false;
	}

	if (bCollected)
	{
		UE_LOG(LogCotS, Log, TEXT("Key '%s' is already collected. '%s' cannot collect it again."), *GetName(), *Collector->GetName());
		return false;
	}

	if (bPlayerOnly)
	{
		const APawn* CollectorPawn{Cast<APawn>(Collector)};
		if (!CollectorPawn || !CollectorPawn->IsPlayerControlled())
		{
			UE_LOG(LogCotS, Log, TEXT("Key '%s' rejects '%s'. Only a player controlled pawn may collect a key."), *GetName(), *Collector->GetName());
			return false;
		}
	}

	UCotSObjectiveSubsystem* Subsystem{UCotSObjectiveSubsystem::Get(this)};
	if (!Subsystem)
	{
		UE_LOG(LogCotS, Warning, TEXT("Key '%s' found no objective subsystem. The key stays in the world."), *GetName());
		return false;
	}

	if (Subsystem->IsGameFinished())
	{
		UE_LOG(LogCotS, Log, TEXT("Key '%s' is locked. The game is over."), *GetName());
		return false;
	}

	if (!Subsystem->ReportKeyCollected(this))
	{
		UE_LOG(LogCotS, Warning, TEXT("Key '%s' was not counted. The objective subsystem refused the key."), *GetName());
		return false;
	}

	bCollected = true;
	UE_LOG(LogCotS, Log, TEXT("Key '%s' collected by '%s'."), *GetName(), *Collector->GetName());

	if (AKeySpot* Spot{GetSourceSpot()}; Spot && Spot->GetSpawnedKey() == this)
	{
		Spot->ReleaseSpawnedKey();
		UE_LOG(LogCotS, Log, TEXT("KeySpot '%s' is free again."), *Spot->GetName());
	}

	return true;
}
