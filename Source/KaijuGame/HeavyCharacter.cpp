// KaijuGame

#include "HeavyCharacter.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "ChargedShotComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "EnemyTestSpawner.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HealthComponent.h"
#include "HeavyAnimInstance.h"
#include "HeavyHUDWidget.h"
#include "HeavyMovementComponent.h"
#include "HeavyWreck.h"
#include "InputActionValue.h"
#include "Kismet/GameplayStatics.h"
#include "LightningProjectile.h"
#include "MachineGunComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraDataInterfaceArrayFunctionLibrary.h"
#include "NiagaraFunctionLibrary.h"
#include "TimerManager.h"

AHeavyCharacter::AHeavyCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UHeavyMovementComponent>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;

	HeavyMovement = Cast<UHeavyMovementComponent>(GetCharacterMovement());
	Health = CreateDefaultSubobject<UHealthComponent>(TEXT("Health"));
	MachineGun = CreateDefaultSubobject<UMachineGunComponent>(TEXT("MachineGun"));
	ChargedShot = CreateDefaultSubobject<UChargedShotComponent>(TEXT("ChargedShot"));
	EnemySpawner = CreateDefaultSubobject<UEnemyTestSpawner>(TEXT("EnemySpawner"));
	WreckClass = AHeavyWreck::StaticClass();

	// Capsule sized to the Heavy_Base mesh (~240 wide, ~230 tall). The capsule floats HoverHeight above the ground.
	GetCapsuleComponent()->InitCapsuleSize(80.f, 115.f);

	// Free-movement scheme: the camera does not turn the body, movement input does.
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	VisualRoot = CreateDefaultSubobject<USceneComponent>(TEXT("VisualRoot"));
	VisualRoot->SetupAttachment(GetCapsuleComponent());

	// Heavy_Base is authored facing +Y with its pivot at the feet.
	GetMesh()->SetupAttachment(VisualRoot);
	GetMesh()->SetRelativeLocationAndRotation(FVector(0.f, 0.f, -115.f), FRotator(0.f, -90.f, 0.f));

	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));
	CameraBoom->SetupAttachment(GetCapsuleComponent());
	CameraBoom->SetRelativeLocation(FVector(0.f, 0.f, 80.f));
	CameraBoom->TargetArmLength = 900.f;          // Pulled back to sell Heavy's size (GDD 6).
	CameraBoom->SocketOffset = FVector(0.f, 0.f, 150.f);
	CameraBoom->bUsePawnControlRotation = true;
	CameraBoom->bEnableCameraLag = true;
	CameraBoom->CameraLagSpeed = 10.f;
	CameraBoom->CameraLagMaxDistance = 300.f;
	CameraBoom->bEnableCameraRotationLag = false;
	CameraBoom->ProbeSize = 20.f;

	FollowCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("FollowCamera"));
	FollowCamera->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	FollowCamera->bUsePawnControlRotation = false;
	FollowCamera->SetFieldOfView(90.f);
}

void AHeavyCharacter::HeavyDamage(float Amount)
{
	if (Health)
	{
		Health->ChangeHealth(-Amount);
	}
}

void AHeavyCharacter::BeginPlay()
{
	Super::BeginPlay();
	GetMesh()->SetCollisionEnabled(ECollisionEnabled::NoCollision); // The physics asset is for the wreck. Alive, only the capsule gets hit.
	PreviousVelocity = GetVelocity();
	SetRespawnPoint(GetActorLocation(), GetActorRotation());
	Health->OnHealthDepleted.AddUniqueDynamic(this, &AHeavyCharacter::HandleHealthDepleted);
	BaseFOV = FollowCamera->FieldOfView;
	BaseArmLength = CameraBoom->TargetArmLength;
	InitWingBeams();
	InitThrusters();

	if (HeavyMovement)
	{
		HeavyMovement->OnDashStarted.AddUniqueDynamic(this, &AHeavyCharacter::HandleDashStarted);
	}
}

void AHeavyCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveHUD();
	Super::EndPlay(EndPlayReason);
}

void AHeavyCharacter::CreateHUD(APlayerController* PC)
{
	if (HUDWidget || !HUDWidgetClass || !PC || !PC->IsLocalController())
	{
		return;
	}
	HUDWidget = CreateWidget<UHeavyHUDWidget>(PC, HUDWidgetClass);
	if (HUDWidget)
	{
		HUDWidget->AddToViewport();
	}
}

void AHeavyCharacter::RemoveHUD()
{
	if (HUDWidget)
	{
		HUDWidget->RemoveFromParent();
		HUDWidget = nullptr;
	}
}

void AHeavyCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();

	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		if (UEnhancedInputLocalPlayerSubsystem* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()))
		{
			if (DefaultMappingContext)
			{
				Subsystem->AddMappingContext(DefaultMappingContext, MappingContextPriority);
			}
		}

		if (PC->PlayerCameraManager)
		{
			PC->PlayerCameraManager->ViewPitchMin = CameraPitchMin;
			PC->PlayerCameraManager->ViewPitchMax = CameraPitchMax;
		}

		CreateHUD(PC);
	}
	else
	{
		StopWeapons();
		RemoveHUD();
	}
}

void AHeavyCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);

	UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
	if (!Input)
	{
		UE_LOG(LogTemp, Error, TEXT("%s: expected an EnhancedInputComponent (check DefaultInputComponentClass)."), *GetNameSafe(this));
		return;
	}

	if (EnemySpawner)
	{
		EnemySpawner->SetupInput(Input);
	}
	if (MoveAction)
	{
		Input->BindAction(MoveAction, ETriggerEvent::Triggered, this, &AHeavyCharacter::Move);
	}
	if (LookAction)
	{
		Input->BindAction(LookAction, ETriggerEvent::Triggered, this, &AHeavyCharacter::Look);
	}
	if (LookStickAction)
	{
		Input->BindAction(LookStickAction, ETriggerEvent::Triggered, this, &AHeavyCharacter::LookStick);
		Input->BindAction(LookStickAction, ETriggerEvent::Completed, this, &AHeavyCharacter::LookStick); // Zero: the stick is back at rest.
	}
	if (JumpAction)
	{
		Input->BindAction(JumpAction, ETriggerEvent::Started, this, &AHeavyCharacter::JumpPressed);
		Input->BindAction(JumpAction, ETriggerEvent::Completed, this, &AHeavyCharacter::JumpReleased);
		Input->BindAction(JumpAction, ETriggerEvent::Canceled, this, &AHeavyCharacter::JumpReleased);
	}
	if (BoostAction)
	{
		Input->BindAction(BoostAction, ETriggerEvent::Started, this, &AHeavyCharacter::BoostPressed);
		Input->BindAction(BoostAction, ETriggerEvent::Completed, this, &AHeavyCharacter::BoostReleased);
		Input->BindAction(BoostAction, ETriggerEvent::Canceled, this, &AHeavyCharacter::BoostReleased);
	}
	if (LockOnAction)
	{
		Input->BindAction(LockOnAction, ETriggerEvent::Started, this, &AHeavyCharacter::LockOnPressed);
	}
	if (FireAction)
	{
		Input->BindAction(FireAction, ETriggerEvent::Started, this, &AHeavyCharacter::FirePressed);
		Input->BindAction(FireAction, ETriggerEvent::Completed, this, &AHeavyCharacter::FireReleased);
		Input->BindAction(FireAction, ETriggerEvent::Canceled, this, &AHeavyCharacter::FireReleased);
	}
	if (ChargedShotAction)
	{
		Input->BindAction(ChargedShotAction, ETriggerEvent::Started, this, &AHeavyCharacter::ChargedShotPressed);
		Input->BindAction(ChargedShotAction, ETriggerEvent::Completed, this, &AHeavyCharacter::ChargedShotReleased);
		Input->BindAction(ChargedShotAction, ETriggerEvent::Canceled, this, &AHeavyCharacter::ChargedShotReleased);
	}
}

void AHeavyCharacter::FirePressed()
{
	if (MachineGun)
	{
		MachineGun->SetTriggerHeld(true);
	}
}

void AHeavyCharacter::FireReleased()
{
	if (MachineGun)
	{
		MachineGun->SetTriggerHeld(false);
	}
}

void AHeavyCharacter::ChargedShotPressed()
{
	if (ChargedShot)
	{
		ChargedShot->SetTriggerHeld(true);
	}
}

void AHeavyCharacter::ChargedShotReleased()
{
	if (ChargedShot)
	{
		ChargedShot->SetTriggerHeld(false);
	}
}

void AHeavyCharacter::StopWeapons()
{
	FireReleased();
	if (ChargedShot)
	{
		ChargedShot->CancelCharge();
	}
}

void AHeavyCharacter::LockOnPressed()
{
	ToggleLockOn();
}

void AHeavyCharacter::ToggleLockOn()
{
	if (IsLockedOn())
	{
		ClearLockOn();
		return;
	}

	if (AActor* Target = FindBestLockOnTarget())
	{
		SetLockOn(Target);
	}
}

void AHeavyCharacter::SetLockOn(AActor* Target)
{
	LockOnTarget = Target;
	if (HeavyMovement)
	{
		HeavyMovement->SetLockOnTarget(Target);
		HeavyMovement->SetLockOnFocusLocation(GetTargetAimPoint(Target));
	}
}

void AHeavyCharacter::ClearLockOn()
{
	LockOnTarget.Reset();
	if (HeavyMovement)
	{
		HeavyMovement->SetLockOnTarget(nullptr);
	}
}

FVector AHeavyCharacter::GetTargetAimPoint(const AActor* Target) const
{
	if (!Target)
	{
		return FVector::ZeroVector;
	}
	TArray<USceneComponent*> Points;
	Target->GetComponents<USceneComponent>(Points);
	for (const USceneComponent* Point : Points)
	{
		if (Point && Point->ComponentHasTag(LockOnPointTag))
		{
			return Point->GetComponentLocation();
		}
	}
	FVector Origin, Extent;
	Target->GetActorBounds(true, Origin, Extent);
	return Origin;
}

FVector AHeavyCharacter::GetLockOnTargetLocation() const
{
	return GetTargetAimPoint(LockOnTarget.Get());
}

TArray<AActor*> AHeavyCharacter::GetLockOnCandidates() const
{
	TArray<AActor*> Candidates;
	UGameplayStatics::GetAllActorsWithTag(this, LockOnTargetTag, Candidates);
	Candidates.RemoveAll([this](const AActor* Candidate)
	{
		return !Candidate || Candidate == this || Candidate->IsHidden()
			|| FVector::Dist(GetTargetAimPoint(Candidate), GetActorLocation()) > LockOnMaxDistance;
	});
	return Candidates;
}

bool AHeavyCharacter::SwitchLockOnTarget(FVector2D ScreenDirection)
{
	const FVector2D Wanted = ScreenDirection.GetSafeNormal();
	if (!IsLockedOn() || Wanted.IsZero())
	{
		return false;
	}

	// Compare directions as seen from the camera, as yaw/pitch so targets behind it still count as left or right.
	const FVector ViewOrigin = FollowCamera->GetComponentLocation();
	const FVector ViewDir = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
	const float CosView = FMath::Cos(FMath::DegreesToRadians(LockOnViewAngle));
	const FRotator CurrentDir = (GetLockOnTargetLocation() - ViewOrigin).Rotation();

	AActor* Best = nullptr;
	float BestScore = TNumericLimits<float>::Max();
	for (AActor* Candidate : GetLockOnCandidates())
	{
		if (Candidate == LockOnTarget.Get())
		{
			continue;
		}
		const FVector AimPoint = GetTargetAimPoint(Candidate);
		if (!bLockOnAllowOutsideView && FVector::DotProduct((AimPoint - GetActorLocation()).GetSafeNormal(), ViewDir) < CosView)
		{
			continue;
		}
		const FRotator Dir = (AimPoint - ViewOrigin).Rotation();
		const FVector2D Offset(FMath::FindDeltaAngleDegrees(CurrentDir.Yaw, Dir.Yaw), Dir.Pitch - CurrentDir.Pitch);
		const float Alignment = FVector2D::DotProduct(Offset.GetSafeNormal(), Wanted);
		if (Alignment < 0.5f) // More than 60 degrees off the wanted direction.
		{
			continue;
		}
		// The nearest one on screen, preferring those straight along the wanted direction.
		const float Score = Offset.Size() * (2.f - Alignment);
		if (Score < BestScore)
		{
			BestScore = Score;
			Best = Candidate;
		}
	}
	if (!Best)
	{
		return false;
	}
	SetLockOn(Best);
	return true;
}

void AHeavyCharacter::HandleSwitchFlick(const FVector2D& Flick, float Threshold, bool& bReady)
{
	// Also tracked while not locked on, so turning the camera as the lock starts doesn't switch right away.
	const float Size = Flick.Size();
	if (Size <= Threshold * 0.5f)
	{
		bReady = true;
	}
	else if (bReady && Threshold > 0.f && Size >= Threshold)
	{
		bReady = false;
		SwitchLockOnTarget(Flick);
	}
}

AActor* AHeavyCharacter::FindBestLockOnTarget() const
{
	const FVector ViewOrigin = GetActorLocation();
	const FVector ViewDir = Controller ? Controller->GetControlRotation().Vector() : GetActorForwardVector();
	const float CosView = FMath::Cos(FMath::DegreesToRadians(LockOnViewAngle));

	AActor* BestInView = nullptr;
	float BestInViewScore = TNumericLimits<float>::Max();
	AActor* Nearest = nullptr;
	float NearestDist = TNumericLimits<float>::Max();

	for (AActor* Candidate : GetLockOnCandidates())
	{
		const FVector ToTarget = GetTargetAimPoint(Candidate) - ViewOrigin;
		const float Dist = ToTarget.Size();
		if (Dist < KINDA_SMALL_NUMBER)
		{
			continue;
		}
		if (Dist < NearestDist)
		{
			NearestDist = Dist;
			Nearest = Candidate;
		}
		const float Cos = FVector::DotProduct(ToTarget / Dist, ViewDir);
		if (Cos >= CosView)
		{
			// Prefer what's closest to the centre of view; distance is a light tie-breaker.
			const float Score = (1.f - Cos) + 0.25f * (Dist / LockOnMaxDistance);
			if (Score < BestInViewScore)
			{
				BestInViewScore = Score;
				BestInView = Candidate;
			}
		}
	}
	return BestInView ? BestInView : (bLockOnAllowOutsideView ? Nearest : nullptr);
}

void AHeavyCharacter::UpdateLockOn(float DeltaSeconds)
{
	MouseFlick *= FMath::Exp(-DeltaSeconds / FMath::Max(SwitchMouseMemory, 0.01f));
	HandleSwitchFlick(MouseFlick, SwitchMouseThreshold, bMouseSwitchReady);

	// Dead: destroyed, hidden (target dummies) or no longer tagged as a target (enemies).
	const bool bTargetDied = LockOnTarget.IsStale()
		|| (LockOnTarget.IsValid() && (LockOnTarget->IsHidden() || !LockOnTarget->ActorHasTag(LockOnTargetTag)));
	if (bTargetDied)
	{
		ClearLockOn();
		if (AActor* Next = bLockOnNextTargetOnDeath ? FindBestLockOnTarget() : nullptr)
		{
			SetLockOn(Next);
		}
	}
	if (!LockOnTarget.IsValid())
	{
		return;
	}

	const FVector AimPoint = GetLockOnTargetLocation();
	if (FVector::Dist(AimPoint, GetActorLocation()) > LockOnBreakDistance)
	{
		ClearLockOn();
		return;
	}
	if (HeavyMovement)
	{
		HeavyMovement->SetLockOnFocusLocation(AimPoint);
	}

	// Camera: sit behind Heavy on the Heavy->target line and look at a point between them, so both stay framed.
	if (Controller)
	{
		const FVector Pivot = CameraBoom->GetComponentLocation();
		const FVector Focus = FMath::Lerp(Pivot, AimPoint, LockOnCameraFocusBias);
		const FVector Flat = (AimPoint - Pivot).GetSafeNormal2D();
		if (!Flat.IsNearlyZero())
		{
			FRotator Desired = Flat.Rotation();
			const FVector ToFocus = Focus - Pivot;
			const float FlatDist = FMath::Max(ToFocus.Size2D(), 1.f);
			Desired.Pitch = FMath::Clamp(FMath::RadiansToDegrees(FMath::Atan2(ToFocus.Z, FlatDist)) + LockOnCameraPitchOffset,
				LockOnCameraPitchMin, LockOnCameraPitchMax);
			const FRotator Current = Controller->GetControlRotation();
			const FRotator NewRot = LockOnCameraInterpSpeed > 0.f
				? FMath::RInterpTo(Current, Desired, DeltaSeconds, LockOnCameraInterpSpeed)
				: Desired;
			Controller->SetControlRotation(NewRot);
		}
	}
}

void AHeavyCharacter::UpdateArmLength(float DeltaSeconds)
{
	if (!CameraBoom)
	{
		return;
	}
	const float Target = BaseArmLength + (IsLockedOn() ? LockOnExtraArmLength : 0.f);
	CameraBoom->TargetArmLength = ArmLengthInterpSpeed > 0.f
		? FMath::FInterpTo(CameraBoom->TargetArmLength, Target, DeltaSeconds, ArmLengthInterpSpeed)
		: Target;
}

// --- Death ---------------------------------------------------------------------------------

void AHeavyCharacter::SetRespawnPoint(const FVector& Location, const FRotator& Rotation)
{
	RespawnPoint = FTransform(FRotator(0.f, Rotation.Yaw, 0.f), Location);
}

void AHeavyCharacter::HandleHealthDepleted()
{
	Die(true);
}

float AHeavyCharacter::TakeDamage(float Damage, const FDamageEvent& DamageEvent, AController* EventInstigator, AActor* DamageCauser)
{
	const AActor* Attacker = EventInstigator && EventInstigator->GetPawn() ? EventInstigator->GetPawn() : DamageCauser;
	HitDirection = Attacker && Attacker != this ? (GetActorLocation() - Attacker->GetActorLocation()).GetSafeNormal2D() : FVector::ZeroVector;
	const float Taken = Super::TakeDamage(Damage, DamageEvent, EventInstigator, DamageCauser); // May kill: the wreck uses the direction.
	HitDirection = FVector::ZeroVector;
	return Taken;
}

void AHeavyCharacter::FellOutOfWorld(const UDamageType& DmgType)
{
	Die(false); // Instead of being destroyed. No wreck: nobody could reach it.
}

void AHeavyCharacter::Die(bool bLeaveWreck)
{
	if (bDead)
	{
		return;
	}
	bDead = true;
	CurrentWreck.Reset();
	if (bLeaveWreck)
	{
		SpawnWreck();
	}

	// Heavy itself is only hidden: the same actor comes back later, so the HUD, camera and settings live on.
	StopWeapons();
	ClearLockOn();
	MouseFlick = FVector2D::ZeroVector;
	bMouseSwitchReady = bStickSwitchReady = true;
	BoostPressTime = -1.f;
	SetWingBeamsOn(false);
	SetActorHiddenInGame(true);
	SetActorEnableCollision(false);
	HeavyMovement->ResetMovement();
	HeavyMovement->DisableMovement();
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		DisableInput(PC);
	}

	FTimerManager& Timers = GetWorldTimerManager();
	const float Delay = FMath::Max(RespawnDelay, 0.1f);
	Timers.SetTimer(RespawnTimer, this, &AHeavyCharacter::Respawn, Delay, false);
	if (RespawnFadeTime > 0.f && Delay > RespawnFadeTime)
	{
		Timers.SetTimer(FadeTimer, FTimerDelegate::CreateWeakLambda(this, [this] { FadeCamera(0.f, 1.f); }), Delay - RespawnFadeTime, false);
	}
}

void AHeavyCharacter::SpawnWreck()
{
	if (!WreckClass)
	{
		return;
	}
	if (MaxWrecks > 0)
	{
		TArray<AHeavyWreck*> Wrecks;
		for (TActorIterator<AHeavyWreck> It(GetWorld()); It; ++It)
		{
			Wrecks.Add(*It);
		}
		Wrecks.Sort([](const AHeavyWreck& A, const AHeavyWreck& B) { return A.CreationTime < B.CreationTime; });
		for (int32 i = 0; i <= Wrecks.Num() - MaxWrecks; ++i)
		{
			Wrecks[i]->Destroy();
		}
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	CurrentWreck = GetWorld()->SpawnActor<AHeavyWreck>(WreckClass, GetActorLocation(), GetActorRotation(), Params);
	if (CurrentWreck.IsValid())
	{
		CurrentWreck->InitFromBody(GetMesh(), GetVelocity(), HitDirection);
	}
}

void AHeavyCharacter::Respawn()
{
	SetActorEnableCollision(true);
	const FVector Location = RespawnPoint.GetLocation();
	const FRotator Rotation = RespawnPoint.Rotator();
	if (!TeleportTo(Location, Rotation)) // Moves aside a little if something stands there...
	{
		TeleportTo(Location, Rotation, false, true); // ...but always comes back.
	}

	bDead = false;
	CurrentWreck.Reset();
	HeavyMovement->ResetMovement();
	PreviousVelocity = FVector::ZeroVector;
	SmoothedAcceleration = FVector::ZeroVector;
	Health->ResetHealth();
	SetActorHiddenInGame(false);
	if (APlayerController* PC = Cast<APlayerController>(Controller))
	{
		EnableInput(PC);
		PC->SetControlRotation(Rotation);
	}
	if (RespawnFadeTime > 0.f)
	{
		FadeCamera(1.f, 0.f);
	}
	if (RespawnProtection > 0.f)
	{
		SetCanBeDamaged(false);
		GetWorldTimerManager().SetTimer(ProtectionTimer, this, &AHeavyCharacter::EndRespawnProtection, RespawnProtection, false);
	}
}

void AHeavyCharacter::EndRespawnProtection()
{
	SetCanBeDamaged(true);
}

void AHeavyCharacter::FadeCamera(float From, float To) const
{
	const APlayerController* PC = Cast<APlayerController>(Controller);
	if (PC && PC->PlayerCameraManager)
	{
		PC->PlayerCameraManager->StartCameraFade(From, To, RespawnFadeTime, FLinearColor::Black, false, To > 0.f);
	}
}

void AHeavyCharacter::HandleDashStarted()
{
	if (!DashVFX || !HeavyMovement)
	{
		return;
	}
	const FVector DashDir = HeavyMovement->GetDashDirection();
	const FQuat DashQuat = (DashDir.IsNearlyZero() ? GetActorForwardVector() : DashDir).ToOrientationQuat();
	const FRotator SpawnRot = (DashQuat * DashVFXRotation.Quaternion()).Rotator();
	const FVector SpawnLoc = GetActorLocation() + GetActorQuat().RotateVector(DashVFXOffset);

	if (bAttachDashVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAttached(DashVFX, GetRootComponent(), NAME_None, SpawnLoc, SpawnRot,
			DashVFXScale, EAttachLocation::KeepWorldPosition, true, ENCPoolMethod::None);
	}
	else
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, DashVFX, SpawnLoc, SpawnRot, DashVFXScale);
	}
}

void AHeavyCharacter::JumpPressed()
{
	if (HeavyMovement)
	{
		HeavyMovement->TryLiftoff();      // Only launches when hover-grounded.
		HeavyMovement->SetThrustHeld(true); // Thrust kicks in once airborne and no longer rising fast.
	}
}

void AHeavyCharacter::JumpReleased()
{
	if (HeavyMovement)
	{
		HeavyMovement->SetThrustHeld(false);
	}
}

void AHeavyCharacter::BoostPressed()
{
	BoostPressTime = GetWorld()->GetTimeSeconds();
	if (HeavyMovement)
	{
		HeavyMovement->SetSprinting(true, DashTapMaxDuration); // Might still be a dash tap.
	}
}

void AHeavyCharacter::BoostReleased()
{
	if (HeavyMovement)
	{
		HeavyMovement->SetSprinting(false);
	}
	if (BoostPressTime >= 0.f && GetWorld()->GetTimeSeconds() - BoostPressTime <= DashTapMaxDuration)
	{
		OnBoostTapped();
	}
	BoostPressTime = -1.f;
}

void AHeavyCharacter::OnBoostTapped_Implementation()
{
	if (!HeavyMovement)
	{
		return;
	}
	// Dash along the current movement input; with no input, back-step away from the camera's facing.
	const FVector CameraForward = Controller ? FRotator(0.f, Controller->GetControlRotation().Yaw, 0.f).Vector() : GetActorForwardVector();
	HeavyMovement->TryDash(HeavyMovement->GetCurrentAcceleration(), CameraForward);
}

void AHeavyCharacter::Move(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	if (!Controller)
	{
		return;
	}

	// Camera-relative, flattened to the ground plane.
	const FRotator YawRotation(0.f, Controller->GetControlRotation().Yaw, 0.f);
	const FRotationMatrix YawMatrix(YawRotation);
	AddMovementInput(YawMatrix.GetUnitAxis(EAxis::X), Axis.Y);
	AddMovementInput(YawMatrix.GetUnitAxis(EAxis::Y), Axis.X);
}

void AHeavyCharacter::Look(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>() * MouseLookSensitivity;
	MouseFlick += Axis; // Switches lock-on targets, see UpdateLockOn.
	if (IsLockedOn() && !bAllowLookWhileLockedOn)
	{
		return;
	}
	AddControllerYawInput(Axis.X);
	AddControllerPitchInput(bInvertMouseY ? Axis.Y : -Axis.Y);
}

void AHeavyCharacter::LookStick(const FInputActionValue& Value)
{
	const FVector2D Axis = Value.Get<FVector2D>();
	HandleSwitchFlick(Axis, SwitchStickThreshold, bStickSwitchReady);
	if (IsLockedOn() && !bAllowLookWhileLockedOn)
	{
		return;
	}
	const float DeltaSeconds = GetWorld() ? GetWorld()->GetDeltaSeconds() : 0.f;
	AddControllerYawInput(Axis.X * GamepadLookRate.X * DeltaSeconds);
	const float Pitch = Axis.Y * GamepadLookRate.Y * DeltaSeconds;
	AddControllerPitchInput(bInvertGamepadY ? Pitch : -Pitch);
}

void AHeavyCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bDead)
	{
		if (CurrentWreck.IsValid())
		{
			SetActorLocation(CurrentWreck->GetActorLocation()); // The camera watches the wreck.
		}
		return;
	}
	UpdateLockOn(DeltaSeconds);
	UpdateArmLength(DeltaSeconds);
	UpdateLean(DeltaSeconds);
	UpdateCameraFOV(DeltaSeconds);
	UpdateThrusters();
	UpdateWingBeams(DeltaSeconds);

	if (IsFireBlockedByMovement())
	{
		LastFireBlockedTime = GetWorld()->GetTimeSeconds();
	}
	UpdateWeaponFacing();
}

void AHeavyCharacter::UpdateWeaponFacing()
{
	if (HeavyMovement)
	{
		const bool bGunFaces = MachineGun && MachineGun->bFaceAimWhileFiring && MachineGun->IsAiming();
		const bool bChargeFaces = ChargedShot && ChargedShot->bFaceAimWhileCharging && ChargedShot->IsAiming();
		const bool bFaceAim = (bGunFaces || bChargeFaces) && !IsLockedOn();
		HeavyMovement->SetAimDirection(bFaceAim ? FRotator(0.f, GetControlRotation().Yaw, 0.f).Vector() : FVector::ZeroVector);
	}
}

bool AHeavyCharacter::IsChargingShot() const
{
	return ChargedShot && ChargedShot->IsCharging();
}

FVector AHeavyCharacter::GetWeaponMuzzleLocation(const TArray<FName>& Bones, const FVector& FallbackOffset) const
{
	const USkeletalMeshComponent* Body = GetMesh();
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const FName Bone : Bones)
	{
		if (Body && Body->DoesSocketExist(Bone)) // Also true for bones.
		{
			Sum += Body->GetSocketLocation(Bone);
			++Count;
		}
	}
	return Count > 0 ? Sum / Count : GetActorTransform().TransformPositionNoScale(FallbackOffset);
}

FVector AHeavyCharacter::GetWeaponAimPoint(const FVector& Muzzle, float ProjectileSpeed, float Range) const
{
	if (const AActor* Target = GetLockOnTarget())
	{
		// Lead a moving target: refine the flight time a few times.
		const FVector TargetPoint = GetLockOnTargetLocation();
		const FVector TargetVelocity = Target->GetVelocity();
		FVector AimPoint = TargetPoint;
		for (int32 i = 0; i < 3; ++i)
		{
			AimPoint = TargetPoint + TargetVelocity * (FVector::Dist(Muzzle, AimPoint) / FMath::Max(ProjectileSpeed, 1.f));
		}
		return AimPoint;
	}

	// Free aim: whatever is at the centre of the screen. Start level with Heavy so things between it and the camera don't count.
	const FVector ViewDir = FollowCamera->GetForwardVector();
	const FVector CameraLocation = FollowCamera->GetComponentLocation();
	const FVector ViewStart = CameraLocation + ViewDir * FMath::Max(FVector::DotProduct(GetActorLocation() - CameraLocation, ViewDir), 0.f);
	const FVector ViewEnd = ViewStart + ViewDir * Range;

	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WeaponAim), false, this);
	return GetWorld()->LineTraceSingleByChannel(Hit, ViewStart, ViewEnd, ECC_WorldDynamic, Params) ? Hit.ImpactPoint : ViewEnd;
}

ALightningProjectile* AHeavyCharacter::SpawnWeaponProjectile(TSubclassOf<ALightningProjectile> ProjectileClass, const FVector& Muzzle, const FVector& Direction)
{
	if (!ProjectileClass)
	{
		return nullptr;
	}
	FHitResult Blocked;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(WeaponMuzzle), false, this);
	const bool bMuzzleBlocked = GetWorld()->LineTraceSingleByChannel(Blocked, GetActorLocation(), Muzzle, ECC_WorldDynamic, Params);

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	return GetWorld()->SpawnActor<ALightningProjectile>(ProjectileClass, bMuzzleBlocked ? GetActorLocation() : Muzzle, Direction.Rotation(), SpawnParams);
}

bool AHeavyCharacter::IsFireBlockedByMovement() const
{
	if (!HeavyMovement || HeavyMovement->IsRunning() || HeavyMovement->IsDashing())
	{
		return true;
	}
	const UHeavyAnimInstance* Anim = GetMesh() ? Cast<UHeavyAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
	return Anim && Anim->IsPlayingDashAnim();
}

bool AHeavyCharacter::CanFire() const
{
	const UWorld* World = GetWorld();
	return World && !bDead && !IsFireBlockedByMovement() && World->GetTimeSeconds() - LastFireBlockedTime >= FireResumeDelay;
}

void AHeavyCharacter::InitWingBeams()
{
	WingBeamComponents.Reset();
	TArray<UNiagaraComponent*> NiagaraComponents;
	GetComponents<UNiagaraComponent>(NiagaraComponents);
	for (UNiagaraComponent* Comp : NiagaraComponents)
	{
		if (Comp && ((!WingBeamNamePrefix.IsEmpty() && Comp->GetName().StartsWith(WingBeamNamePrefix))
			|| Comp->ComponentHasTag(WingBeamTag)))
		{
			WingBeamComponents.Add(Comp);
		}
	}

	// Start off regardless of the components' Auto Activate setting.
	bWingBeamsOn = false;
	WingBeamOffTimer = 0.f;
	for (UNiagaraComponent* Comp : WingBeamComponents)
	{
		Comp->DeactivateImmediate();
	}
}

void AHeavyCharacter::UpdateWingBeams(float DeltaSeconds)
{
	if (!HeavyMovement || WingBeamComponents.IsEmpty())
	{
		return;
	}

	const bool bDashTrigger = bWingBeamsOnDash && HeavyMovement->IsDashing();
	const bool bSprintTrigger = bWingBeamsOnSprint && HeavyMovement->IsSprintActive()
		&& GetVelocity().Size2D() > WingBeamMinSprintSpeed;

	bool bJumpTrigger = false;
	if (bWingBeamsOnJump)
	{
		const UHeavyAnimInstance* Anim = GetMesh() ? Cast<UHeavyAnimInstance>(GetMesh()->GetAnimInstance()) : nullptr;
		bJumpTrigger = (Anim && Anim->JumpAnim)
			? Anim->IsPlayingJumpAnim()
			: HeavyMovement->IsInLiftoff() && GetVelocity().Z > 0.f;
	}

	if (bDashTrigger || bSprintTrigger || bJumpTrigger)
	{
		WingBeamOffTimer = WingBeamOffDelay;
		if (!bWingBeamsOn)
		{
			SetWingBeamsOn(true);
		}
	}
	else if (bWingBeamsOn)
	{
		WingBeamOffTimer -= DeltaSeconds;
		if (WingBeamOffTimer <= 0.f)
		{
			SetWingBeamsOn(false);
		}
	}
}

void AHeavyCharacter::SetWingBeamsOn(bool bOn)
{
	bWingBeamsOn = bOn;
	for (UNiagaraComponent* Comp : WingBeamComponents)
	{
		if (!Comp)
		{
			continue;
		}
		if (bOn)
		{
			Comp->Activate(true); // Reset so the beams restart cleanly.
		}
		else if (bWingBeamsInstantOff)
		{
			Comp->DeactivateImmediate();
		}
		else
		{
			Comp->Deactivate();
		}
	}
}

void AHeavyCharacter::InitThrusters()
{
	ThrusterComponents.Reset();
	HotThrusterColors.Reset();
	CoolThrusterColors.Reset();

	TArray<UNiagaraComponent*> NiagaraComponents;
	GetComponents<UNiagaraComponent>(NiagaraComponents);
	for (UNiagaraComponent* Comp : NiagaraComponents)
	{
		if (WingBeamComponents.Contains(Comp))
		{
			continue; // Wing beams are switched on/off separately.
		}
		const TArray<FLinearColor> Red = UNiagaraDataInterfaceArrayFunctionLibrary::GetNiagaraArrayColor(Comp, RedColorArrayParam);
		if (Red.IsEmpty())
		{
			continue; // Not a thruster system.
		}
		if (HotThrusterColors.IsEmpty())
		{
			// All thrusters share one system, so read the source palettes once.
			CoolThrusterColors = Red;
			HotThrusterColors = UNiagaraDataInterfaceArrayFunctionLibrary::GetNiagaraArrayColor(Comp, BlueColorArrayParam);
		}
		ThrusterComponents.Add(Comp);
	}

	// Start cool, and force the write even though bThrustersHot already defaults to false.
	bThrustersHot = false;
	ApplyThrusterState(false);
}

void AHeavyCharacter::UpdateThrusters()
{
	if (!HeavyMovement || ThrusterComponents.IsEmpty())
	{
		return;
	}

	// Blue flame = burning fuel, always.
	const bool bHot = HeavyMovement->IsBurningFuel();
	if (bHot != bThrustersHot)
	{
		bThrustersHot = bHot;
		ApplyThrusterState(bHot);
	}
}

void AHeavyCharacter::ApplyThrusterState(bool bHot)
{
	const TArray<FLinearColor>& Colors = bHot ? HotThrusterColors : CoolThrusterColors;
	const float Emissive = bHot ? HotThrusterEmissive : CoolThrusterEmissive;

	for (UNiagaraComponent* Comp : ThrusterComponents)
	{
		if (!Comp)
		{
			continue;
		}
		UNiagaraDataInterfaceArrayFunctionLibrary::SetNiagaraArrayColor(Comp, ActiveColorArrayParam, Colors);
		Comp->SetVariableFloat(EmissiveParam, Emissive);
	}
}

void AHeavyCharacter::UpdateCameraFOV(float DeltaSeconds)
{
	if (!FollowCamera || !HeavyMovement)
	{
		return;
	}
	// Running only: the button must be held longer than a dash tap, Heavy must be moving fast, and a dash never widens it.
	const bool bHeldPastTap = BoostPressTime >= 0.f && GetWorld()->GetTimeSeconds() - BoostPressTime > DashTapMaxDuration;
	const bool bFastSprint = bHeldPastTap && !HeavyMovement->IsDashing() && HeavyMovement->IsSprintActive()
		&& (HeavyMovement->IsRunTurning() || GetVelocity().Size2D() > HeavyMovement->MaxHoverSpeed * 0.9f); // Don't pump during a turn-around.
	const float TargetFOV = BaseFOV + (bFastSprint ? SprintFOVIncrease : 0.f);
	FollowCamera->SetFieldOfView(FMath::FInterpTo(FollowCamera->FieldOfView, TargetFOV, DeltaSeconds, FOVInterpSpeed));
}

void AHeavyCharacter::UpdateLean(float DeltaSeconds)
{
	if (DeltaSeconds <= UE_KINDA_SMALL_NUMBER || !VisualRoot)
	{
		return;
	}

	// Horizontal acceleration in Heavy's local frame (X forward, Y right).
	const FVector Velocity = GetVelocity();
	FVector Accel = (Velocity - PreviousVelocity) / DeltaSeconds;
	Accel.Z = 0.f;
	PreviousVelocity = Velocity;

	// Smooth the raw acceleration a little so frame-time noise doesn't jitter the mesh.
	SmoothedAcceleration = FMath::VInterpTo(SmoothedAcceleration, Accel, DeltaSeconds, 15.f);
	const FVector LocalAccel = GetActorQuat().UnrotateVector(SmoothedAcceleration);

	const float ForwardAlpha = FMath::Clamp(LocalAccel.X / LeanReferenceAcceleration, -1.f, 1.f);
	const float RightAlpha = FMath::Clamp(LocalAccel.Y / LeanReferenceAcceleration, -1.f, 1.f);

	// Accelerating forward dips the nose; lateral acceleration (incl. turning) banks into the turn.
	FRotator TargetLean;
	TargetLean.Pitch = -ForwardAlpha * MaxPitchAngle * (bInvertPitch ? -1.f : 1.f);
	TargetLean.Roll = RightAlpha * MaxBankAngle * (bInvertBank ? -1.f : 1.f);
	TargetLean.Yaw = 0.f;

	CurrentLean = FMath::RInterpTo(CurrentLean, TargetLean, DeltaSeconds, LeanInterpSpeed);
	VisualRoot->SetRelativeRotation(CurrentLean);
}
