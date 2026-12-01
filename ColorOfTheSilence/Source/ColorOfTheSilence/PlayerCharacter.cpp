// Fill out your copyright notice in the Description page of Project Settings.


#include "PlayerCharacter.h"

#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PrimitiveComponent.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/InputDeviceSubsystem.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "InputAction.h"
#include "UObject/ConstructorHelpers.h"
#include "PaintEffectComponent.h"
#include "CotSHeartbeatComponent.h"
#include "CotSQTEPromptComponent.h"
#include "InteractableInterface.h"
#include "PlayerInputDataAsset.h"
#include "ThrowablePickup.h"
#include "KeyPickup.h"
#include "CotSMonsterDirector.h"
#include "CotSObjectiveSubsystem.h"
#include "MonsterCharacter.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Blueprint/UserWidget.h"
#include "DrawDebugHelpers.h"


APlayerCharacter::APlayerCharacter()
{
	PrimaryActorTick.bCanEverTick = true;

	BackflipKeys = {EKeys::One, EKeys::Gamepad_DPad_Down};
	ScubaKeys = {EKeys::Two, EKeys::Gamepad_DPad_Left};
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> BackflipFinder(TEXT("/Game/Characters/Player/Anim_Player_BackFlip_Montage.Anim_Player_BackFlip_Montage"));
	static ConstructorHelpers::FObjectFinder<UAnimSequenceBase> ScubaFinder(TEXT("/Game/Characters/Player/Anim_Player_Scuba_Montage.Anim_Player_Scuba_Montage"));
	if (BackflipFinder.Succeeded()) BackflipAnim = BackflipFinder.Object;
	if (ScubaFinder.Succeeded()) ScubaAnim = ScubaFinder.Object;

	bUseControllerRotationYaw = true;
	GetCharacterMovement()->bOrientRotationToMovement = false;
	GetCharacterMovement()->MaxWalkSpeed = WalkingSpeed;
	GetCharacterMovement()->NavAgentProps.bCanCrouch = true;
	GetCharacterMovement()->MaxWalkSpeedCrouched = CrouchingSpeed;

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->TargetArmLength = 250.f;
	CameraBoom->SocketOffset = FVector{0.f, 51.076555f, 26.390126f};
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->ProbeSize = 4.f;
	CameraBoom->bDoCollisionTest = true;

	PlayerCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("PlayerCamera"));
	PlayerCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	PlayerCamera->bUsePawnControlRotation = false;

	PaintEffect = CreateDefaultSubobject<UPaintEffectComponent>(TEXT("PaintEffect"));
	Heartbeat = CreateDefaultSubobject<UCotSHeartbeatComponent>(TEXT("Heartbeat"));
	QTEPrompts = CreateDefaultSubobject<UCotSQTEPromptComponent>(TEXT("QTEPrompts"));
}

void APlayerCharacter::BeginPlay()
{
	Super::BeginPlay();

	QTEPrompts->OnPromptHit.AddUObject(this, &APlayerCharacter::Struggle);
	QTEPrompts->OnFailLimitReached.AddUObject(this, &APlayerCharacter::FailStruggle);
	QTEPrompts->OnPromptMissed.AddWeakLambda(this, [this](const int32 Fails, const int32 FailLimit, const bool bWrongKey)
	{
		if (bWrongKey) ShowMissPaint();
		PlayMissPunch();
		OnQTEMissed.Broadcast(Fails, FailLimit);
	});
	GetCharacterMovement()->MaxWalkSpeedCrouched = CrouchingSpeed;
	if (UCotSObjectiveSubsystem* Objectives{UCotSObjectiveSubsystem::Get(this)}) Objectives->OnGameEnded.AddUniqueDynamic(this, &APlayerCharacter::HandleGameEnded);
	DefaultFieldOfView = PlayerCamera->FieldOfView;
	DefaultArmLength = IntroEndArmLength;
	CameraBoom->TargetArmLength = IntroStartArmLength;
	bIntroZoom = true;
	IntroLookAlpha = 1.f;
	DefaultCameraRelativeRotation = PlayerCamera->GetRelativeRotation().Quaternion();
	ApplySpeed(WalkingSpeed);
	Stamina = MaxStamina;

	APlayerController* PlayerController{Cast<APlayerController>(GetController())};
	if (PlayerController && PlayerController->PlayerCameraManager)
	{
		PlayerController->PlayerCameraManager->ViewPitchMin = MinCameraPitch;
		PlayerController->PlayerCameraManager->ViewPitchMax = MaxCameraPitch;
	}
	if (!PlayerController) return;

	// A menu or the end screen can leave the viewport in UI Only with the cursor shown. That state
	// lives on the viewport, not the level, so it survives a level load. Force it back here, so
	// gameplay never silently inherits a leftover UI input mode from whatever screen came before it.
	PlayerController->SetInputMode(FInputModeGameOnly{});
	PlayerController->SetShowMouseCursor(false);

	if (auto* Subsystem{ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PlayerController->GetLocalPlayer())})
	{
		if (InputMappingReference) Subsystem->AddMappingContext(InputMappingReference, 0);
		AddEmoteMappings(*Subsystem);
	}
}

// The project actions are the fallback, so the emotes work before DA_PlayerInput has its slots set
void APlayerCharacter::ResolveEmoteActions()
{
	if (!BackflipAction) BackflipAction = InputReference && InputReference->Backflip ? InputReference->Backflip.Get() : LoadObject<UInputAction>(nullptr, TEXT("/Game/Native/Input/IA_Backflip.IA_Backflip"));
	if (!ScubaAction) ScubaAction = InputReference && InputReference->Scuba ? InputReference->Scuba.Get() : LoadObject<UInputAction>(nullptr, TEXT("/Game/Native/Input/IA_Scuba.IA_Scuba"));
	if (!UpEmoteAction) UpEmoteAction = InputReference && InputReference->UpEmote ? InputReference->UpEmote.Get() : NewObject<UInputAction>(this, TEXT("IA_UpEmote"));
}

void APlayerCharacter::AddEmoteMappings(UEnhancedInputLocalPlayerSubsystem& Subsystem)
{
	ResolveEmoteActions();
	if (!EmoteMappingContext) EmoteMappingContext = NewObject<UInputMappingContext>(this, TEXT("EmoteMappingContext"));

	EmoteMappingContext->UnmapAll();
	for (const FKey& Key : BackflipKeys) if (BackflipAction && Key.IsValid()) EmoteMappingContext->MapKey(BackflipAction, Key);
	for (const FKey& Key : ScubaKeys) if (ScubaAction && Key.IsValid()) EmoteMappingContext->MapKey(ScubaAction, Key);
	for (const FKey& Key : UpEmoteKeys) if (UpEmoteAction && Key.IsValid()) EmoteMappingContext->MapKey(UpEmoteAction, Key);
	Subsystem.AddMappingContext(EmoteMappingContext, 1);
	UE_LOG(LogCotS, Log, TEXT("Emote keys mapped: backflip action %s (%d keys), scuba action %s (%d keys)"), *GetNameSafe(BackflipAction), BackflipKeys.Num(), *GetNameSafe(ScubaAction), ScubaKeys.Num());
}

void APlayerCharacter::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);

	UpdateStamina(DeltaTime);
	// Only X and Y change, so gravity still works
	FVector& Velocity{GetCharacterMovement()->Velocity};
	if (bAiming)
	{
		Velocity.X = 0.0;
		Velocity.Y = 0.0;
	}
	else if (IsTiredPausing())
	{
		const FVector Slowed{FMath::VInterpTo(Velocity, FVector{0.0, 0.0, Velocity.Z}, DeltaTime, ExhaustedSlowDownSpeed)};
		Velocity.X = Slowed.X;
		Velocity.Y = Slowed.Y;
	}
	if (bAiming) UpdateAimPreview();
	UpdateCrouchCamera(DeltaTime);
	if (bPickedUp) UpdateStruggle(DeltaTime);
	UpdateCrouchOrbit(DeltaTime);
	UpdateCrouchIdle();
	UpdateAimZoom(DeltaTime);
	UpdateIntroLook(DeltaTime);
}

void APlayerCharacter::OnStartCrouch(const float HalfHeightAdjust, const float ScaledHalfHeightAdjust)
{
	Super::OnStartCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	CameraHeightOffset += ScaledHalfHeightAdjust;
}

void APlayerCharacter::OnEndCrouch(const float HalfHeightAdjust, const float ScaledHalfHeightAdjust)
{
	Super::OnEndCrouch(HalfHeightAdjust, ScaledHalfHeightAdjust);
	CameraHeightOffset -= ScaledHalfHeightAdjust;
}

// The capsule moves at once. This offset hides the jump and eases the camera to its new height
void APlayerCharacter::UpdateCrouchCamera(const float DeltaTime)
{
	CameraHeightOffset = FMath::FInterpTo(CameraHeightOffset, 0.f, DeltaTime, CrouchCameraSpeed);
	CameraBoom->TargetOffset = FVector{0.f, 0.f, CameraHeightOffset};
}

void APlayerCharacter::UpdateCrouchOrbit(const float DeltaTime)
{
	if (IsEmoting())
	{
		// The camera turns to face the player. After the emote the return below turns it back behind the player
		bCameraReturning = true;
		if (AController* PlayerController{GetController()})
		{
			FRotator Control{PlayerController->GetControlRotation()};
			const float FrontYaw{static_cast<float>(GetActorRotation().Yaw) + 180.f};
			Control.Yaw = FMath::FInterpTo(Control.Yaw, Control.Yaw + FRotator::NormalizeAxis(FrontYaw - Control.Yaw), DeltaTime, EmoteCameraTurnSpeed);
			PlayerController->SetControlRotation(Control);
		}
	}
	else if (bIsCrouched) bCameraReturning = true;
	else if (bCameraReturning)
	{
		if (AController* PlayerController{GetController()})
		{
			FRotator Control{PlayerController->GetControlRotation()};
			Control.Yaw = FMath::FInterpTo(Control.Yaw, Control.Yaw + FRotator::NormalizeAxis(GetActorRotation().Yaw - Control.Yaw), DeltaTime, CrouchCameraReturnSpeed);
			PlayerController->SetControlRotation(Control);
			if (FMath::Abs(FRotator::NormalizeAxis(GetActorRotation().Yaw - Control.Yaw)) < 1.f) bCameraReturning = false;
		}
		else bCameraReturning = false;
	}

	bUseControllerRotationYaw = !bPickedUp && (bAiming || !bCameraReturning);
}

void APlayerCharacter::UpdateIntroLook(const float DeltaTime)
{
	if (IntroLookAlpha <= 0.f) return;

	if (!bIntroZoom) IntroLookAlpha = FMath::FInterpTo(IntroLookAlpha, 0.f, DeltaTime, IntroLookReturnSpeed);
	if (IntroLookAlpha <= 0.01f)
	{
		IntroLookAlpha = 0.f;
		PlayerCamera->SetRelativeRotation(DefaultCameraRelativeRotation);
		return;
	}

	const USkeletalMeshComponent* MeshComponent{GetMesh()};
	const bool bHasBone{MeshComponent && !IntroLookBone.IsNone() && MeshComponent->GetBoneIndex(IntroLookBone) != INDEX_NONE};
	const FVector Target{bHasBone ? MeshComponent->GetBoneLocation(IntroLookBone) : GetActorLocation()};

	const USceneComponent* Parent{PlayerCamera->GetAttachParent()};
	const FQuat ParentRotation{Parent ? Parent->GetSocketQuaternion(PlayerCamera->GetAttachSocketName()) : FQuat::Identity};
	const FVector ToTarget{Target - PlayerCamera->GetComponentLocation()};
	if (ToTarget.IsNearlyZero()) return;

	const FQuat LookRelative{ParentRotation.Inverse() * ToTarget.ToOrientationQuat()};
	PlayerCamera->SetRelativeRotation(FQuat::Slerp(DefaultCameraRelativeRotation, LookRelative, IntroLookAlpha));
}

void APlayerCharacter::UpdateAimZoom(const float DeltaTime)
{
	const float TargetFieldOfView{bAiming ? AimFieldOfView : DefaultFieldOfView};
	const float TargetArmLength{bAiming ? AimArmLength : DefaultArmLength};

	PlayerCamera->SetFieldOfView(FMath::FInterpTo(PlayerCamera->FieldOfView, TargetFieldOfView, DeltaTime, AimZoomSpeed));
	if (bAiming) bIntroZoom = false;
	CameraBoom->TargetArmLength = FMath::FInterpTo(CameraBoom->TargetArmLength, TargetArmLength, DeltaTime, bIntroZoom ? IntroZoomSpeed : AimZoomSpeed);
	if (bIntroZoom && FMath::IsNearlyEqual(CameraBoom->TargetArmLength, TargetArmLength, 0.5f)) bIntroZoom = false;
}

void APlayerCharacter::PlayCrouchAnim(const float Rate)
{
	StopCrouchIdle();

	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!StandUpAnim || !AnimInstance)
	{
		if (Rate < 0.f) StartCrouchIdle();
		return;
	}

	const float StartTime{Rate < 0.f ? FMath::Max(0.f, static_cast<float>(StandUpAnim->GetPlayLength()) - CrouchDownSkipSeconds) : 0.f};
	if (Rate < 0.f)
	{
		AnimInstance->Montage_Play(StandUpAnim, Rate, EMontagePlayReturnType::MontageLength, StartTime);
	}
	else
	{
		StandUpEndTime = GetWorld()->GetTimeSeconds() + StandUpAnim->GetPlayLength() / Rate;
		AnimInstance->Montage_PlayWithBlendSettings(StandUpAnim, FMontageBlendSettings{0.f}, Rate, EMontagePlayReturnType::MontageLength, StartTime);
	}

	if (Rate < 0.f)
	{
		FOnMontageBlendingOutStarted BlendOut{};
		BlendOut.BindWeakLambda(this, [this](UAnimMontage*, const bool bInterrupted)
		{
			if (!bInterrupted && bIsCrouched) StartCrouchIdle();
		});
		AnimInstance->Montage_SetBlendingOutDelegate(BlendOut, StandUpAnim);
	}
}

bool APlayerCharacter::IsStandingUp() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < StandUpEndTime;
}

void APlayerCharacter::StartCrouchIdle()
{
	if (!bIsCrouched) return;

	bCrouchIdleActive = true;
	PlayCrouchIdle(GetWantedCrouchIdle(), 0.2f);
}

void APlayerCharacter::StopCrouchIdle()
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (CrouchIdleMontage && AnimInstance) AnimInstance->Montage_Stop(0.f, CrouchIdleMontage);
	CrouchIdleMontage = nullptr;
	CrouchIdlePlaying = nullptr;
	bCrouchIdleActive = false;
}

void APlayerCharacter::UpdateCrouchIdle()
{
	const float Stress{IsValid(Heartbeat) ? Heartbeat->GetStress() : 0.f};
	bCrouchScared = Stress >= (bCrouchScared ? CrouchScaredStress - CrouchScaredMargin : CrouchScaredStress);

	if (!bCrouchIdleActive || !bIsCrouched) return;
	if (UAnimSequenceBase* Wanted{GetWantedCrouchIdle()}; Wanted != CrouchIdlePlaying) PlayCrouchIdle(Wanted, CrouchIdleSwapBlendSeconds);
}

// A null Anim stops the slot montage, so the Anim Blueprint crouch pose shows again
void APlayerCharacter::PlayCrouchIdle(UAnimSequenceBase* Anim, const float BlendSeconds)
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!AnimInstance) return;

	if (CrouchIdleMontage) AnimInstance->Montage_Stop(BlendSeconds, CrouchIdleMontage);
	CrouchIdleMontage = Anim ? AnimInstance->PlaySlotAnimationAsDynamicMontage(Anim, CrouchSlotName, BlendSeconds, BlendSeconds, 1.f, MAX_int32) : nullptr;
	CrouchIdlePlaying = Anim;
}

UAnimSequenceBase* APlayerCharacter::GetWantedCrouchIdle() const
{
	return bCrouchScared && CrouchScaredIdleAnim ? CrouchScaredIdleAnim.Get() : CrouchIdleAnim.Get();
}

void APlayerCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	auto* EnhancedInput{Cast<UEnhancedInputComponent>(PlayerInputComponent)};
	if (!EnhancedInput || !InputReference || !InputReference->CheckAllBindingsValid()) return;

	EnhancedInput->BindAction(InputReference->Movement, ETriggerEvent::Triggered, this, &APlayerCharacter::ApplyMovementInput);
	EnhancedInput->BindAction(InputReference->Look, ETriggerEvent::Triggered, this, &APlayerCharacter::ApplyLookInput);
	EnhancedInput->BindAction(InputReference->Sprint, ETriggerEvent::Started, this, &APlayerCharacter::StartSprint);
	EnhancedInput->BindAction(InputReference->Sprint, ETriggerEvent::Completed, this, &APlayerCharacter::StopSprint);
#if !UE_BUILD_SHIPPING
	EnhancedInput->BindAction(InputReference->Paint, ETriggerEvent::Started, this, &APlayerCharacter::DebugTogglePaint);
#endif
	EnhancedInput->BindAction(InputReference->Calm, ETriggerEvent::Started, this, &APlayerCharacter::StartCalm);
	EnhancedInput->BindAction(InputReference->Calm, ETriggerEvent::Completed, this, &APlayerCharacter::StopCalm);
	EnhancedInput->BindAction(InputReference->Interact, ETriggerEvent::Started, this, &APlayerCharacter::TryPickUp);
	EnhancedInput->BindAction(InputReference->Crouch, ETriggerEvent::Started, this, &APlayerCharacter::ToggleCrouch);
	EnhancedInput->BindAction(InputReference->Aim, ETriggerEvent::Started, this, &APlayerCharacter::StartAim);
	EnhancedInput->BindAction(InputReference->Aim, ETriggerEvent::Completed, this, &APlayerCharacter::CancelAim);
	EnhancedInput->BindAction(InputReference->Aim, ETriggerEvent::Canceled, this, &APlayerCharacter::CancelAim);
	EnhancedInput->BindAction(InputReference->Throw, ETriggerEvent::Started, this, &APlayerCharacter::ThrowHeldItem);

	EnhancedInput->BindAction(InputReference->Twerk, ETriggerEvent::Started, this, &APlayerCharacter::PlayTwerk);

	if (InputReference->Jump) EnhancedInput->BindAction(InputReference->Jump, ETriggerEvent::Started, this, &APlayerCharacter::StartJump);
	ResolveEmoteActions();
	if (BackflipAction) EnhancedInput->BindAction(BackflipAction, ETriggerEvent::Started, this, &APlayerCharacter::PlayBackflip);
	if (ScubaAction) EnhancedInput->BindAction(ScubaAction, ETriggerEvent::Started, this, &APlayerCharacter::PlayScuba);
	if (UpEmoteAction) EnhancedInput->BindAction(UpEmoteAction, ETriggerEvent::Started, this, &APlayerCharacter::PlayUpEmote);
}

void APlayerCharacter::ApplyMovementInput(const FInputActionValue& Value)
{
	if (bPickedUp) return;
	if (bCalm || bAiming || IsTiredPausing() || IsJumping() || IsStandingUp() || IsEmoting()) return;

	const FVector2D Clamped{Value.Get<FVector2D>().GetClampedToMaxSize(1.0)};
	if (!Clamped.IsNearlyZero() && GetWorld()->GetTimeSeconds() - CrouchStartTime > CrouchMoveGraceSeconds) ExitCrouch();
	if (IsStandingUp()) return;
	AddMovementInput(GetActorForwardVector(), Clamped.Y);
	AddMovementInput(GetActorRightVector(), Clamped.X);
}

bool APlayerCharacter::IsUsingGamepad() const
{
	const APlayerController* PlayerController{Cast<APlayerController>(GetController())};
	const UInputDeviceSubsystem* Devices{UInputDeviceSubsystem::Get()};
	if (!PlayerController || !Devices) return false;

	return Devices->GetMostRecentlyUsedHardwareDevice(PlayerController->GetPlatformUserId()).PrimaryDeviceType == EHardwareDevicePrimaryType::Gamepad;
}

void APlayerCharacter::ApplyLookInput(const FInputActionValue& Value)
{
	if (bPickedUp) return;
	if (IsTiredPausing()) return;

	FVector2D Look{Value.Get<FVector2D>()};
	if (bInvertGamepadPitch && IsUsingGamepad()) Look.Y = -Look.Y;

	if (bAiming)
	{
		AimOffset = ClampAimOffset(AimOffset + FRotator{Look.Y, Look.X, 0.f}, MaxAimYaw, MaxAimPitch);
		if (AController* PlayerController{GetController()})
		{
			PlayerController->SetControlRotation((AimBaseRotation + AimOffset).GetNormalized());
		}
		return;
	}

	AddControllerYawInput(Look.X);
	AddControllerPitchInput(-Look.Y);
}

FRotator APlayerCharacter::ClampAimOffset(const FRotator& Offset, const float MaxYaw, const float MaxPitch)
{
	return FRotator{
		FMath::Clamp(FRotator::NormalizeAxis(Offset.Pitch), -MaxPitch, MaxPitch),
		FMath::Clamp(FRotator::NormalizeAxis(Offset.Yaw), -MaxYaw, MaxYaw),
		0.f};
}

void APlayerCharacter::StartAim()
{
	if (bPickedUp) return;
	if (bAiming || !IsValid(HeldItem) || bCalm) return;

	const AController* PlayerController{GetController()};
	if (!PlayerController) return;

	bAiming = true;
	AimBaseRotation = PlayerController->GetControlRotation();
	AimOffset = FRotator::ZeroRotator;
	ApplySpeed(WalkingSpeed);
	GetCharacterMovement()->StopMovementImmediately();
	OnAimChanged(true);
}

void APlayerCharacter::CancelAim()
{
	const bool bWasAiming{bAiming};
	bAiming = false;
	if (bWasAiming) OnAimChanged(false);
	AimOffset = FRotator::ZeroRotator;
	if (bSprintHeld && CanSprint()) ApplySpeed(SprintingSpeed);
}

void APlayerCharacter::ThrowHeldItem()
{
	if (bPickedUp) return;
	if (!bAiming) return;

	const AController* PlayerController{GetController()};
	CancelAim();

	if (!IsValid(HeldItem) || !PlayerController) return;

	if (ThrowAnim) PlayAnimMontage(ThrowAnim);

	ReleaseHeldItem(GetThrowDirection() * ThrowSpeed, true);
	OnObjectThrown.Broadcast();
}

AActor* APlayerCharacter::TakeHeldItem()
{
	AActor* Held{HeldItem};
	HeldItem = nullptr;
	if (IsValid(Held)) Held->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	return Held;
}

void APlayerCharacter::ReleaseHeldItem(const FVector& Velocity, const bool bThrown)
{
	AActor* Held{TakeHeldItem()};
	if (!IsValid(Held)) return;

	const FVector Direction{GetThrowDirection()};

	if (AKeyPickup* Key{Cast<AKeyPickup>(Held)})
	{
		Key->SetActorLocationAndRotation(GetThrowStart(), Direction.Rotation(), false, nullptr, ETeleportType::TeleportPhysics);
		Key->Launch(Velocity, bThrown);
		return;
	}

	FActorSpawnParameters SpawnParams{};
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	SpawnParams.Instigator = this;
	SpawnParams.bDeferConstruction = true;

	AActor* Thrown{GetWorld()->SpawnActor<AActor>(Held->GetClass(), FTransform{Direction.Rotation(), GetThrowStart()}, SpawnParams)};

	AThrowablePickup* HeldThrowable{Cast<AThrowablePickup>(Held)};
	if (AThrowablePickup* ThrownThrowable{Cast<AThrowablePickup>(Thrown)})
	{
		if (HeldThrowable) ThrownThrowable->UseMesh(HeldThrowable->GetCurrentMesh());
		if (bThrown) ThrownThrowable->MarkThrown();
	}

	Held->Destroy();
	if (!Thrown) return;

	Thrown->FinishSpawning(FTransform{Direction.Rotation(), GetThrowStart()});

	if (AThrowablePickup* ThrownThrowable{Cast<AThrowablePickup>(Thrown)})
	{
		ThrownThrowable->Launch(Velocity);
	}
	else if (UPrimitiveComponent* Body{Cast<UPrimitiveComponent>(Thrown->GetRootComponent())})
	{
		Body->SetSimulatePhysics(true);
		Body->SetPhysicsLinearVelocity(Velocity);
	}
}

FVector APlayerCharacter::GetThrowDirection() const
{
	return GetController() ? GetController()->GetControlRotation().Vector() : GetActorForwardVector();
}

FVector APlayerCharacter::GetThrowStart() const
{
	return GetPawnViewLocation() + GetThrowDirection() * ThrowSpawnDistance;
}

void APlayerCharacter::UpdateAimPreview() const
{
	if (!bShowThrowPreview || !IsValid(HeldItem)) return;

	FPredictProjectilePathParams Params{};
	Params.StartLocation = GetThrowStart();
	Params.LaunchVelocity = GetThrowDirection() * ThrowSpeed;
	Params.ProjectileRadius = 5.f;
	Params.MaxSimTime = PreviewSeconds;
	Params.SimFrequency = 15.f;
	Params.bTraceWithCollision = true;
	Params.TraceChannel = ECC_Visibility;
	Params.ActorsToIgnore = {const_cast<APlayerCharacter*>(this), HeldItem};

	FPredictProjectilePathResult Result{};
	UGameplayStatics::PredictProjectilePath(this, Params, Result);

	for (int32 Index{1}; Index < Result.PathData.Num(); ++Index)
	{
		DrawDebugLine(GetWorld(), Result.PathData[Index - 1].Location, Result.PathData[Index].Location, FColor::White, false, -1.f, 0, 2.f);
	}

	DrawDebugSphere(GetWorld(), Result.LastTraceDestination.Location, 12.f, 8, Result.HitResult.bBlockingHit ? FColor::Green : FColor::Red, false, -1.f, 0, 1.5f);
}

void APlayerCharacter::StartSprint()
{
	if (bPickedUp) return;
	bSprintHeld = true;
	if (CanSprint()) ApplySpeed(SprintingSpeed);
}

void APlayerCharacter::StopSprint()
{
	bSprintHeld = false;
	ApplySpeed(WalkingSpeed);
}

void APlayerCharacter::ToggleCrouch()
{
	if (bPickedUp) return;
	if (IsStandingUp()) return;
	if (bAiming) return;

	if (bIsCrouched)
	{
		ExitCrouch();
		return;
	}

	if (!CanCrouch()) return;

	Crouch();
	CrouchStartTime = GetWorld()->GetTimeSeconds();
	ApplySpeed(WalkingSpeed);
	PlayCrouchAnim(-CrouchAnimRate);
}

bool APlayerCharacter::IsJumping() const
{
	const UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	return JumpAnim && AnimInstance && AnimInstance->Montage_IsPlaying(JumpAnim);
}

bool APlayerCharacter::CanEmote() const
{
	return GetMesh()->GetAnimInstance() && !bPickedUp && !bAiming && !bCalm && !bIsCrouched && !IsTiredPausing() && !IsJumping() && !IsStandingUp() && !IsEmoting() && !GetCharacterMovement()->IsFalling();
}

void APlayerCharacter::PlayEmote(UAnimSequenceBase* Anim)
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!Anim || !CanEmote())
	{
		UE_LOG(LogCotS, Log, TEXT("Emote blocked: anim %s, anim instance %d, picked up %d, aiming %d, calm %d, crouched %d, tired %d, jumping %d, standing up %d, emoting %d, falling %d"),
			*GetNameSafe(Anim), AnimInstance != nullptr, bPickedUp, bAiming, bCalm, bIsCrouched, IsTiredPausing(), IsJumping(), IsStandingUp(), IsEmoting(), GetCharacterMovement()->IsFalling());
		return;
	}

	GetCharacterMovement()->StopMovementImmediately();
	// A montage plays on its own slot. Only a plain animation needs the dynamic montage on EmoteSlotName
	if (UAnimMontage* Montage{Cast<UAnimMontage>(Anim)})
	{
		EmoteMontage = AnimInstance->Montage_Play(Montage) > 0.f ? Montage : nullptr;
	}
	else
	{
		EmoteMontage = AnimInstance->PlaySlotAnimationAsDynamicMontage(Anim, EmoteSlotName, EmoteBlendSeconds, EmoteBlendSeconds);
	}
	UE_LOG(LogCotS, Log, TEXT("Emote %s plays: %s"), *Anim->GetName(), EmoteMontage ? TEXT("ok") : TEXT("failed"));
}

void APlayerCharacter::StopEmote()
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (EmoteMontage && AnimInstance) AnimInstance->Montage_Stop(EmoteBlendSeconds, EmoteMontage);
	EmoteMontage = nullptr;
}

bool APlayerCharacter::IsEmoting() const
{
	const UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	return EmoteMontage && AnimInstance && AnimInstance->Montage_IsPlaying(EmoteMontage);
}

void APlayerCharacter::StartJump()
{
	if (bPickedUp) return;
	if (!JumpAnim || bAiming || bCalm || IsTiredPausing() || IsJumping()) return;
	if (GetCharacterMovement()->IsFalling()) return;

	if (bIsCrouched) ExitCrouch();
	if (UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()})
	{
		AnimInstance->Montage_Play(JumpAnim);
		const float Delay{static_cast<float>(JumpAnim->GetPlayLength()) * JumpImpulseFraction};
		GetWorldTimerManager().SetTimer(JumpImpulseTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
		{
			if (!IsJumping()) return;
			LaunchCharacter(GetActorForwardVector() * JumpForwardImpulse + FVector{0.0, 0.0, static_cast<double>(JumpUpImpulse)}, false, false);
		}), FMath::Max(Delay, KINDA_SMALL_NUMBER), false);
	}
}

void APlayerCharacter::ExitCrouch()
{
	if (!bIsCrouched || !GetCharacterMovement()->bWantsToCrouch) return;

	UnCrouch();
	PlayCrouchAnim(CrouchAnimRate);
	if (bSprintHeld && CanSprint()) ApplySpeed(SprintingSpeed);
}

void APlayerCharacter::StartCalm()
{
	if (bPickedUp) return;
	bCalm = true;
	ApplySpeed(WalkingSpeed);
	GetCharacterMovement()->StopMovementImmediately();
}

void APlayerCharacter::StopCalm()
{
	bCalm = false;
	if (bSprintHeld && CanSprint()) ApplySpeed(SprintingSpeed);
}

void APlayerCharacter::UpdateStamina(const float DeltaTime)
{
	const bool bRunningOutOfBreath{Stamina <= 0.f && FullyTiredTime > 0.f};
	const bool bSprinting{bSprintHeld && CanSprint() && (bRunningOutOfBreath || !GetVelocity().IsNearlyZero())};
	// The heart reads this value through IsRunning
	bRunning = bSprinting;

	if (bSprinting)
	{
		Stamina = FMath::Max(0.f, Stamina - StaminaDrainPerSecond * DeltaTime);
		if (Stamina <= 0.f)
		{
			FullyTiredTime += DeltaTime;
			const float Alpha{FMath::Clamp(FullyTiredTime / FMath::Max(FullyTiredSeconds, KINDA_SMALL_NUMBER), 0.f, 1.f)};
			ApplySpeed(FMath::Lerp(SprintingSpeed, 0.f, Alpha));
		}
		if (FullyTiredTime >= FullyTiredSeconds)
		{
			FullyTiredTime = 0.f;
			bExhausted = true;
			ApplySpeed(WalkingSpeed);
			StartTiredPause();
		}
		return;
	}

	FullyTiredTime = 0.f;
	Stamina = FMath::Min(MaxStamina, Stamina + StaminaRegenPerSecond * (bCalm ? CalmRegenMultiplier : 1.f) * DeltaTime);
	if (bExhausted && Stamina >= SprintResumeStamina)
	{
		bExhausted = false;
		if (bSprintHeld && !bCalm) ApplySpeed(SprintingSpeed);
	}
}

bool APlayerCharacter::IsTiredPausing() const
{
	return GetWorld() && GetWorld()->GetTimeSeconds() < TiredPauseEndTime;
}

void APlayerCharacter::StartTiredPause()
{
	float MontageLength{};
	if (ExhaustedAnim)
	{
		if (UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()})
		{
			FMontageBlendSettings BlendIn{ExhaustedBlendInSeconds};
			BlendIn.Blend.BlendOption = EAlphaBlendOption::HermiteCubic;
			MontageLength = AnimInstance->Montage_PlayWithBlendSettings(ExhaustedAnim, BlendIn);
		}
	}
	const float Pause{MontageLength > 0.f ? MontageLength : static_cast<float>(FMath::FRandRange(MinExhaustedPause, FMath::Max(MinExhaustedPause, MaxExhaustedPause)))};
	TiredPauseEndTime = GetWorld()->GetTimeSeconds() + Pause;
}

void APlayerCharacter::SetSoundWorld(const bool bSound)
{
	if (bPaintActive == bSound) return;

	bPaintActive = bSound;
	if (!IsValid(PaintEffect)) return;

	if (!bPaintActive)
	{
		PaintEffect->Reverse();
		return;
	}

	// The heart opens a ripple on each beat, so the sound world starts with the ripple of one beat.
	if (IsValid(Heartbeat) && Heartbeat->bPulseReveal) PaintEffect->PulseRadius(Heartbeat->GetRevealRadius(), Heartbeat->GetBeatInterval());
	else PaintEffect->Start();
}

void APlayerCharacter::DebugTogglePaint()
{
	SetSoundWorld(!bPaintActive);
}

void APlayerCharacter::BeginWorldSwapping()
{
	if (bWorldSwapping) return;

	bWorldSwapping = true;
	SwapRandom.Initialize(static_cast<int32>(FPlatformTime::Cycles64()));
	SetSoundWorld(true);
	ScheduleNextWorldSwap();
}

void APlayerCharacter::ScheduleNextWorldSwap()
{
	const float Wait{static_cast<float>(SwapRandom.FRandRange(MinWorldSwapSeconds, FMath::Max(MinWorldSwapSeconds, MaxWorldSwapSeconds)))};
	GetWorldTimerManager().SetTimer(WorldSwapTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		SetSoundWorld(!bPaintActive);
		ScheduleNextWorldSwap();
	}), Wait, false);
}

void APlayerCharacter::ApplySpeed(const float NewSpeed) const
{
	GetCharacterMovement()->MaxWalkSpeed = NewSpeed;
}

AActor* APlayerCharacter::FindPickupCandidate()
{
	UWorld* World{ GetWorld() };
	if (!World)
	{
		return nullptr;
	}

	APlayerController* PlayerController{Cast<APlayerController>(GetController())};

	if (!PlayerController)
	{
		return nullptr;
	}

	FVector ViewLocation{};
	FRotator ViewRotation{};

	PlayerController->GetPlayerViewPoint(ViewLocation, ViewRotation);

	const FVector Start{ViewLocation};
	const FVector End{Start + ViewRotation.Vector() * PickUpDistance};

	FCollisionQueryParams QueryParams{};
	QueryParams.AddIgnoredActor(this);

	TArray<FHitResult> Hits{};
	World->SweepMultiByChannel(Hits, Start, End, FQuat::Identity, ECC_Visibility, FCollisionShape::MakeSphere(PickUpRadius), QueryParams);

	// The sweep ends at the first blocking hit, so a wall hides what is behind it
	AActor* Candidate{};
	for (const FHitResult& Hit : Hits)
	{
		AActor* HitActor{Hit.GetActor()};
		if (IsValid(HitActor) && HitActor->GetClass()->ImplementsInterface(UInteractableInterface::StaticClass()))
		{
			Candidate = HitActor;
			break;
		}
	}

#if WITH_EDITOR
	if (ShowPickUpDebugRay)
	{
		const FColor Color{Candidate ? FColor::Green : FColor::Red};
		DrawDebugLine(World, Start, End, Color, false, 5.0f, 0, 2.0f);
		DrawDebugSphere(World, End, PickUpRadius, 12, Color, false, 5.0f, 0, 1.0f);
	}
#endif

	return Candidate;
}

void APlayerCharacter::TryPickUp()
{
	if (bPickedUp) return;
	// UE_LOG(LogTemp, Log, TEXT("Trying Pickup!"));
	
	AActor* TargetActor{FindPickupCandidate()};

	if (!TargetActor)
	{
		// UE_LOG(LogTemp, Log, TEXT("No Pickupable found!"));
		return;
	}

	// The pickup can destroy itself in Execute_PickUp, so the animation plays first
	if (PickupAnim) PlayAnimMontage(PickupAnim);

	IInteractableInterface::Execute_PickUp(TargetActor, this);
	PickUp(TargetActor);
}

// Currently unused, actions can be done here on the player itself
void APlayerCharacter::PickUp(AActor* TargetActor)
{
	if (!IsValid(TargetActor) || TargetActor == HeldItem) return;

	const AThrowablePickup* Throwable{Cast<AThrowablePickup>(TargetActor)};
	const AKeyPickup* Key{Cast<AKeyPickup>(TargetActor)};
	if (!(Throwable && Throwable->IsHeld()) && !(Key && Key->IsHeld())) return;

	if (IsValid(HeldItem)) ReleaseHeldItem(FVector::ZeroVector, false);

	HeldItem = TargetActor;
	TargetActor->AttachToComponent(GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, HandSocketName);

	//UE_LOG(LogTemp, Log, TEXT("Player Picked Up %s"), *TargetActor->GetName());
}

void APlayerCharacter::BeginPickedUp(AMonsterCharacter* Monster)
{
	if (bPickedUp || !IsValid(Monster)) return;

	bPickedUp = true;
	PickedUpBy = Monster;
	PickedUpMeshTransform = GetMesh()->GetRelativeTransform();
	StruggleProgress = 0.f;
	StruggleTimeRemaining = StruggleTimeLimit;

	CancelAim();
	if (bCalm) StopCalm();
	StopEmote();
	StopCrouchIdle();
	UnCrouch();
	bSprintHeld = false;

	UCharacterMovementComponent* Movement{GetCharacterMovement()};
	Movement->StopMovementImmediately();
	Movement->DisableMovement();
	SetActorEnableCollision(false);
	LogPickedUpTransforms(TEXT("before pickup"));

	SetActorLocation(Monster->GetHoldLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	SetActorRotation(FRotator{0.0, Monster->GetActorRotation().Yaw + 180.0, 0.0});

	SavedAnimTickOption = GetMesh()->VisibilityBasedAnimTickOption;
	GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;

	PickedUpLogTimer = 0.f;
	LogPickedUpTransforms(TEXT("after pickup"));

	if (APlayerController* PlayerController{Cast<APlayerController>(GetController())})
	{
		if (UCameraComponent* GrabCamera{Monster->GetGrabCamera()})
		{
			GrabCamera->Activate();
			PlayerController->SetViewTargetWithBlend(Monster, Monster->GetGrabCameraBlendTime());
		}
	}

	PlayPickedUpLoop();

	GetWorldTimerManager().PauseTimer(WorldSwapTimer);
	SetSoundWorld(true);
	if (IsValid(PaintEffect))
	{
		PaintEffect->SetPulsesBlocked(true);
		PaintEffect->ResetPaintColor();
		PaintEffect->Start();
	}

	OnPickedUp.Broadcast(Monster);
	OnStruggleStarted.Broadcast(StruggleTimeLimit);
	QTEPrompts->StartPrompts(QTEButtonData, QTEPromptWidgetClass, QTEDifficulty);
	OnStruggleProgressChanged.Broadcast(0.f);
}

void APlayerCharacter::EndPickedUp(const bool bEscaped)
{
	if (!bPickedUp) return;

	bPickedUp = false;
	QTEPrompts->StopPrompts();
	AMonsterCharacter* Monster{PickedUpBy.Get()};
	PickedUpBy.Reset();

	if (IsValid(PaintEffect))
	{
		PaintEffect->SetPulsesBlocked(false);
		PaintEffect->ResetPaintColor();
	}
	SetSoundWorld(false);
	GetWorldTimerManager().UnPauseTimer(WorldSwapTimer);

	LogPickedUpTransforms(TEXT("before release"));
	GetMesh()->SetRelativeLocationAndRotation(PickedUpMeshTransform.GetLocation(), PickedUpMeshTransform.GetRotation());
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorEnableCollision(true);

	GetMesh()->VisibilityBasedAnimTickOption = SavedAnimTickOption;

	if (UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()})
	{
		if (PickedUpAnim) AnimInstance->Montage_Stop(0.2f, PickedUpAnim);
		if (HittingPickedUpAnim) AnimInstance->Montage_Stop(0.2f, HittingPickedUpAnim);
		if (MissPickedUpAnim) AnimInstance->Montage_Stop(0.2f, MissPickedUpAnim);
	}

	if (!bEscaped) return;

	UCharacterMovementComponent* Movement{GetCharacterMovement()};
	Movement->SetDefaultMovementMode();

	APlayerController* PlayerController{Cast<APlayerController>(GetController())};
	if (Monster)
	{
		const FVector MonsterLocation{Monster->GetActorLocation()};
		const FVector Forward{Monster->GetActorForwardVector()};
		SetActorLocation(MonsterLocation + Forward * Monster->GetEscapeDistance(), false, nullptr, ETeleportType::TeleportPhysics);

		const FRotator Facing{0.0, (-Forward).Rotation().Yaw, 0.0};
		SetActorRotation(Facing);
		if (PlayerController) PlayerController->SetControlRotation(Facing);

		if (UCameraComponent* GrabCamera{Monster->GetGrabCamera()}) GrabCamera->Deactivate();
		if (PlayerController) PlayerController->SetViewTargetWithBlend(this, Monster->GetGrabCameraBlendTime());
		Monster->ReleasePlayer();
	}
	else if (PlayerController)
	{
		PlayerController->SetViewTargetWithBlend(this, 0.f);
	}

	OnEscaped.Broadcast();
}

void APlayerCharacter::Struggle()
{
	if (!bPickedUp) return;

	StruggleProgress = FMath::Clamp(StruggleProgress + QTEPrompts->GetProgressPerHit(), 0.f, 1.f);
	OnStrugglePressed.Broadcast();
	OnStruggleProgressChanged.Broadcast(StruggleProgress);

	if (StruggleProgress >= 1.f - KINDA_SMALL_NUMBER)
	{
		EndPickedUp(true);
		return;
	}

	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!AnimInstance || !HittingPickedUpAnim) return;

	AnimInstance->Montage_Play(HittingPickedUpAnim);
	FOnMontageEnded EndDelegate{};
	EndDelegate.BindWeakLambda(this, [this](UAnimMontage*, const bool bInterrupted)
	{
		if (!bInterrupted && bPickedUp) PlayPickedUpLoop();
	});
	AnimInstance->Montage_SetEndDelegate(EndDelegate, HittingPickedUpAnim);
}

void APlayerCharacter::PlayMissPunch()
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!bPickedUp || !AnimInstance || !MissPickedUpAnim) return;

	AnimInstance->Montage_Play(MissPickedUpAnim);
	FOnMontageEnded EndDelegate{};
	EndDelegate.BindWeakLambda(this, [this](UAnimMontage*, const bool bInterrupted)
	{
		if (!bInterrupted && bPickedUp) PlayPickedUpLoop();
	});
	AnimInstance->Montage_SetEndDelegate(EndDelegate, MissPickedUpAnim);
}

void APlayerCharacter::ShowMissPaint()
{
	if (!IsValid(PaintEffect)) return;

	PaintEffect->FlashFull(MissPaintColor, MissPaintSeconds, MissPaintRiseSeconds);
}

void APlayerCharacter::HandleGameEnded(const EGameOutcome Outcome)
{
	APlayerController* PlayerController{Cast<APlayerController>(GetController())};
	if (!PlayerController || !PlayerController->IsLocalController()) return;

	if (!GameEndWidgetClass)
	{
		UE_LOG(LogCotS, Warning, TEXT("Player %s: the game ended (%s), but Game End Widget Class is not set."), *GetName(), *UEnum::GetValueAsString(Outcome));
		return;
	}

	if (GameEndWidget) GameEndWidget->RemoveFromParent();
	GameEndWidget = CreateWidget<UUserWidget>(PlayerController, GameEndWidgetClass);
	if (!GameEndWidget) return;

	GameEndWidget->AddToViewport(100);
	FInputModeUIOnly InputMode{};
	InputMode.SetWidgetToFocus(GameEndWidget->TakeWidget());
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	PlayerController->SetInputMode(InputMode);
	PlayerController->SetShowMouseCursor(true);
	UE_LOG(LogCotS, Log, TEXT("Player %s: shows %s for %s."), *GetName(), *GameEndWidgetClass->GetName(), *UEnum::GetValueAsString(Outcome));
}

void APlayerCharacter::FailStruggle()
{
	StruggleTimeRemaining = 0.f;
	QTEPrompts->StopPrompts();
	OnCaptureFailed.Broadcast();
	if (AMonsterCharacter* Monster{PickedUpBy.Get()}) Monster->PlayCaughtAnim();
	else if (UCotSObjectiveSubsystem* Objectives{UCotSObjectiveSubsystem::Get(this)}) Objectives->ReportPlayerCaught();
}

void APlayerCharacter::UpdateStruggle(const float DeltaTime)
{
	if (const AMonsterCharacter* Holder{PickedUpBy.Get()})
	{
		SetActorLocation(Holder->GetHoldLocation(), false, nullptr, ETeleportType::TeleportPhysics);
		ApplyBitePose(*Holder);
	}

	if (UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()}; AnimInstance && TwerkAnim && AnimInstance->Montage_IsPlaying(TwerkAnim))
	{
		AnimInstance->Montage_Stop(EmoteBlendSeconds, TwerkAnim);
	}

	PickedUpLogTimer += DeltaTime;
	if (PickedUpLogTimer >= 1.f)
	{
		PickedUpLogTimer = 0.f;
		LogPickedUpTransforms(TEXT("holding"));
	}

	DrainStruggle(DeltaTime);
	if (StruggleTimeRemaining <= 0.f) return;

	StruggleTimeRemaining -= DeltaTime;
	if (StruggleTimeRemaining <= 0.f) FailStruggle();
}

void APlayerCharacter::ApplyBitePose(const AMonsterCharacter& Monster) const
{
	const float Alpha{Monster.GetBiteAlpha()};
	if (Alpha <= 0.f)
	{
		GetMesh()->SetRelativeLocationAndRotation(PickedUpMeshTransform.GetLocation(), PickedUpMeshTransform.GetRotation());
		return;
	}

	const FQuat ActorRotation{GetActorQuat()};
	const FQuat Upright{ActorRotation * PickedUpMeshTransform.GetRotation()};
	const FQuat Target{Monster.GetBiteRotation() * PickedUpMeshTransform.GetRotation()};
	const FQuat Blended{FQuat::Slerp(Upright, Target, Alpha)};
	const FQuat Delta{Blended * Upright.Inverse()};
	const FVector Offset{Delta.RotateVector(ActorRotation.RotateVector(PickedUpMeshTransform.GetLocation()))};
	GetMesh()->SetWorldLocationAndRotation(GetActorLocation() + Offset, Blended);
}

void APlayerCharacter::DrainStruggle(const float DeltaTime)
{
	const float Drained{FMath::Max(0.f, StruggleProgress - QTEPrompts->GetDrainPerSecond() * DeltaTime)};
	if (FMath::IsNearlyEqual(Drained, StruggleProgress)) return;

	StruggleProgress = Drained;
	OnStruggleProgressChanged.Broadcast(StruggleProgress);
}

void APlayerCharacter::PlayPickedUpLoop()
{
	UAnimInstance* AnimInstance{GetMesh()->GetAnimInstance()};
	if (!bPickedUp || !PickedUpAnim || !AnimInstance) return;

	AnimInstance->Montage_Play(PickedUpAnim);
	if (PickedUpAnim->GetNumSections() > 0)
	{
		const FName Section{PickedUpAnim->GetSectionName(0)};
		AnimInstance->Montage_SetNextSection(Section, Section, PickedUpAnim);
	}
	FOnMontageEnded EndDelegate{};
	EndDelegate.BindWeakLambda(this, [this](UAnimMontage*, const bool bInterrupted)
	{
		if (!bInterrupted) PlayPickedUpLoop();
	});
	AnimInstance->Montage_SetEndDelegate(EndDelegate, PickedUpAnim);
}

void APlayerCharacter::LogPickedUpTransforms(const TCHAR* Label) const
{
	const AMonsterCharacter* Monster{PickedUpBy.Get()};
	const USkeletalMeshComponent* MonsterMesh{Monster ? Monster->GetMesh() : nullptr};
	const FTransform Socket{MonsterMesh ? MonsterMesh->GetSocketTransform(Monster->GetHoldSocketName()) : FTransform::Identity};
	const FTransform Actor{GetActorTransform()};
	const FTransform MeshTransform{GetMesh()->GetComponentTransform()};

	UE_LOG(LogCotS, Log, TEXT("Pickup %s | monster actor %s | player actor loc %s rot %s scale %s | player mesh scale %s rot %s | socket loc %s rot %s scale %s | monster mesh scale %s"),
		Label,
		Monster ? *Monster->GetActorLocation().ToCompactString() : TEXT("none"),
		*Actor.GetLocation().ToCompactString(), *Actor.Rotator().ToCompactString(), *Actor.GetScale3D().ToCompactString(),
		*MeshTransform.GetScale3D().ToCompactString(), *MeshTransform.Rotator().ToCompactString(),
		*Socket.GetLocation().ToCompactString(), *Socket.Rotator().ToCompactString(), *Socket.GetScale3D().ToCompactString(),
		MonsterMesh ? *MonsterMesh->GetComponentScale().ToCompactString() : TEXT("none"));
}
