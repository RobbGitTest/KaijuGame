// KaijuGame

#include "HeavyMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PhysicsVolume.h"

UHeavyMovementComponent::UHeavyMovementComponent()
{
	// Face the movement input (free-movement scheme, GDD 8.1). Rotation is smoothed by RotationRate.
	bOrientRotationToMovement = true;
	bUseControllerDesiredRotation = false;
	RotationRate = FRotator(0.f, 360.f, 0.f);

	// Used if Heavy ever leaves hover (e.g. falling far off the map).
	MaxWalkSpeed = MaxHoverSpeed;
	AirControl = HoverAirControl;
	GravityScale = 1.5f;
}

void UHeavyMovementComponent::StartHovering()
{
	SetMovementMode(MOVE_Custom, static_cast<uint8>(EHeavyMovementMode::Hover));
}

void UHeavyMovementComponent::SetDefaultMovementMode()
{
	if (!CharacterOwner)
	{
		Super::SetDefaultMovementMode();
		return;
	}
	StartHovering();
}

void UHeavyMovementComponent::BeginPlay()
{
	Super::BeginPlay();
	Fuel = MaxFuel;
}

void UHeavyMovementComponent::ResetMovement()
{
	StopMovementImmediately();
	SetSprinting(false);
	SetThrustHeld(false);
	SetThrusting(false);
	CancelRunTurn();
	SprintBurstRemaining = 0.f;
	bSprintBurstPending = false;
	bRunStartTurning = false;
	bInLiftoff = false;
	bLiftoffFueled = false;
	AirMomentumSpeed = 0.f;

	DashTimeRemaining = 0.f;
	bDashRecovering = false;
	LastDashStartTime = -1.0e9;
	DashFacingEndTime = -1.0e9;
	AirDashesUsed = 0;
	bFaceDash = false;
	bLastDashWasBackstep = false;
	BackstepTurnRemaining = 0.f;
	bBackstepHopping = false;

	Fuel = MaxFuel;
	TimeSinceFuelUse = 0.f;
	bFuelExhausted = false;
	bBurningFuel = false;
	bSprintNeedsRepress = false;
	StartHovering();
}

float UHeavyMovementComponent::GetMaxSpeed() const
{
	return IsHovering() ? GetCurrentMaxHoverSpeed() : Super::GetMaxSpeed();
}

float UHeavyMovementComponent::GetMaxAcceleration() const
{
	return IsHovering() ? GetCurrentHoverAcceleration() : Super::GetMaxAcceleration();
}

bool UHeavyMovementComponent::TryLiftoff()
{
	if (!IsHovering() || !bHoverGrounded || bInLiftoff || IsDashJumpLocked())
	{
		return false;
	}

	// Launch along the current movement input (camera-relative, set by AddMovementInput).
	FVector Horizontal(Velocity.X, Velocity.Y, 0.f);
	const FVector InputDir = Acceleration.GetSafeNormal2D();
	if (!InputDir.IsNearlyZero())
	{
		Horizontal += InputDir * LiftoffHorizontalBoost * FMath::Clamp(AnalogInputModifier, 0.f, 1.f);
		Horizontal = Horizontal.GetClampedToMaxSize(LiftoffMaxHorizontalSpeed);
	}

	CancelRunTurn();
	CaptureAirMomentum(Horizontal.Size());
	bLiftoffFueled = CanUseFuel();
	if (bLiftoffFueled)
	{
		SpendFuel(LiftoffFuelCost);
	}

	Velocity = FVector(Horizontal.X, Horizontal.Y, LiftoffVerticalSpeed);
	if (bLastDashWasBackstep)
	{
		DashFacingEndTime = -1.0e9; // The jump replaces the back-step animation.
	}
	bInLiftoff = true;
	bHoverGrounded = false;
	OnLiftoff.Broadcast();
	return true;
}

void UHeavyMovementComponent::SetThrusting(bool bNewThrusting)
{
	if (bIsThrusting == bNewThrusting)
	{
		return;
	}
	bIsThrusting = bNewThrusting;
	if (bIsThrusting)
	{
		OnThrustStarted.Broadcast();
	}
	else
	{
		OnThrustStopped.Broadcast();
	}
}

void UHeavyMovementComponent::SpendFuel(float Amount)
{
	Fuel = FMath::Max(0.f, Fuel - Amount);
	TimeSinceFuelUse = 0.f;
	if (Fuel <= 0.f)
	{
		bFuelExhausted = true;
		bSprintNeedsRepress = bWantsToSprint; // A held run doesn't restart by itself after exhaustion.
	}
}

void UHeavyMovementComponent::UpdateFuel(float DeltaTime)
{
	bFuelRecharging = false;

	const bool bRunning = IsRunning();
	const bool bRising = bInLiftoff && bLiftoffFueled && Velocity.Z > 0.f;
	bBurningFuel = bIsThrusting || bRunning || bRising || IsDashing();
	if (bBurningFuel)
	{
		// Dashes and liftoffs are paid up front; they only hold back the recharge here.
		TimeSinceFuelUse = 0.f;
		const float Drain = (bIsThrusting ? FuelDrainPerSecond : 0.f) + (bRunning ? SprintFuelPerSecond : 0.f);
		if (Drain > 0.f)
		{
			SpendFuel(Drain * DeltaTime);
		}
		return;
	}
	TimeSinceFuelUse += DeltaTime;

	const float Delay = bFuelExhausted ? FuelExhaustedDelay : (bHoverGrounded ? FuelRechargeDelay : FuelAirRechargeDelay);
	const float Rate = bHoverGrounded ? FuelRechargePerSecond : FuelAirRechargePerSecond;
	if (TimeSinceFuelUse >= Delay && Rate > 0.f && Fuel < MaxFuel)
	{
		Fuel = FMath::Min(MaxFuel, Fuel + Rate * DeltaTime);
		bFuelRecharging = true;
	}
	if (bFuelExhausted && Fuel > 0.f && Fuel >= MaxFuel * FuelExhaustedRecovery)
	{
		bFuelExhausted = false;
	}
}

float UHeavyMovementComponent::GetTimeSinceDashStart() const
{
	const UWorld* World = GetWorld();
	return World ? static_cast<float>(World->GetTimeSeconds() - LastDashStartTime) : UE_BIG_NUMBER;
}

FRotator UHeavyMovementComponent::GetDeltaRotation(float DeltaTime) const
{
	if (IsRunTurning())
	{
		return FRotator(0.f, 180.f, 0.f); // ComputeOrientToMovementRotation already gives the exact yaw for this moment.
	}
	if (IsBackstepFacing() && IsDashing())
	{
		return FRotator(0.f, 180.f / FMath::Max(BackstepTurnTime, 0.001f) * DeltaTime, 0.f);
	}
	if (IsFacingDash())
	{
		return FRotator(0.f, LockedDashTurnRate * DeltaTime, 0.f);
	}
	if (IsLockedOn())
	{
		const float Rate = IsBackstepFacing() ? LockOnTurnRate
			: IsLockedRunning() ? LockedRunTurnRate
			: (IsHoldingDashFacing() ? LockedDashTurnRate : LockOnTurnRate);
		return FRotator(0.f, Rate * DeltaTime, 0.f);
	}

	if (IsFacingAim())
	{
		return FRotator(0.f, AimTurnRate * DeltaTime, 0.f);
	}

	if (bRunStartTurning && !IsDashRotationLocked())
	{
		return FRotator(0.f, FMath::Max(SprintBurstTurnRate, RotationRate.Yaw) * DeltaTime, 0.f);
	}

	if (IsRunning() && !IsDashRotationLocked())
	{
		return FRotator(0.f, FMath::Max(SprintTurnRate, RotationRate.Yaw) * DeltaTime, 0.f);
	}

	// During (and just after) a dash Heavy commits to its heading: turning toward new input is heavily slowed.
	const FRotator Delta = Super::GetDeltaRotation(DeltaTime);
	return IsDashRotationLocked() ? Delta * DashRotationRateScale : Delta;
}

FRotator UHeavyMovementComponent::ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const
{
	if (IsRunTurning())
	{
		// Matches the clip: it twists left on its own first and unwinds at the end, so the body eases through the middle.
		const float Alpha = FMath::Clamp((RunTurnElapsed / RunTurnTime - 0.14f) / 0.86f, 0.f, 1.f);
		return FRotator(0.f, FRotator::NormalizeAxis(RunTurnStartYaw + RunTurnDeltaYaw * FMath::SmoothStep(0.f, 1.f, Alpha)), 0.f);
	}

	// Back-step: hold the facing it started with, or keep tracking the target when locked on (below).
	const bool bBackstepFacing = IsBackstepFacing();
	if (bBackstepFacing && !IsLockedOn() && !BackstepFaceDirection.IsNearlyZero())
	{
		return FRotator(0.f, BackstepFaceDirection.Rotation().Yaw, 0.f);
	}
	if (IsFacingDash())
	{
		return FRotator(0.f, DashDirection.Rotation().Yaw, 0.f);
	}
	if (IsFacingAim())
	{
		return FRotator(0.f, AimDirection.Rotation().Yaw, 0.f);
	}
	if (!IsLockedOn() || !UpdatedComponent)
	{
		return Super::ComputeOrientToMovementRotation(CurrentRotation, DeltaTime, DeltaRotation);
	}

	// Locked on: face the input while running, the dash direction during a locked dash, otherwise the target
	// (where movement input only strafes).
	FVector FaceDir;
	if (!bBackstepFacing && IsLockedRunning())
	{
		FaceDir = Acceleration.GetSafeNormal2D();
	}
	else if (!bBackstepFacing && IsHoldingDashFacing())
	{
		FaceDir = DashDirection;
	}
	else
	{
		FaceDir = (LockOnFocusLocation - UpdatedComponent->GetComponentLocation()).GetSafeNormal2D();
	}
	if (FaceDir.IsNearlyZero())
	{
		return CurrentRotation;
	}
	return FRotator(0.f, FaceDir.Rotation().Yaw, 0.f);
}

void UHeavyMovementComponent::SetSprinting(bool bNewSprinting, float LockedRunDelay)
{
	const UWorld* World = GetWorld();
	if (bNewSprinting && !bWantsToSprint && World)
	{
		LockedRunStartTime = World->GetTimeSeconds() + FMath::Max(0.f, LockedRunDelay);
	}
	if (bNewSprinting != bWantsToSprint)
	{
		bSprintBurstPending = bNewSprinting;
		SprintBurstRemaining = 0.f;
	}
	bWantsToSprint = bNewSprinting;
	if (!bWantsToSprint)
	{
		bSprintNeedsRepress = false;
	}
}

void UHeavyMovementComponent::CaptureAirMomentum(float HorizontalSpeed)
{
	AirMomentumSpeed = (bKeepSprintMomentumInAir && IsSprintActive() && !IsDashing())
		? FMath::Min(HorizontalSpeed, SprintSpeed * (IsLockedOn() ? LockOnSpeedScale : 1.f))
		: 0.f;
}

bool UHeavyMovementComponent::IsSprintActive() const
{
	return bWantsToSprint && bHoverGrounded && CanUseFuel() && !bSprintNeedsRepress;
}

bool UHeavyMovementComponent::IsRunning() const
{
	return IsSprintActive() && !IsDashing() && !Acceleration.GetSafeNormal2D().IsNearlyZero();
}

float UHeavyMovementComponent::GetCurrentMaxHoverSpeed() const
{
	const float LockOnScale = IsLockedOn() ? LockOnSpeedScale : 1.f;
	if (IsSprintActive())
	{
		return SprintSpeed * LockOnScale;
	}
	const float BaseSpeed = MaxHoverSpeed * LockOnScale;
	return bHoverGrounded ? BaseSpeed : FMath::Max(BaseSpeed, AirMomentumSpeed);
}

void UHeavyMovementComponent::UpdateSprintBurst(float DeltaTime)
{
	// Only on the ground, and only once a dash (or the whole back-step flip) is finished: the pending kick waits for it.
	if (!IsSprintActive() || IsDashing() || IsDashRotationLocked() || IsBackstepFacing())
	{
		SprintBurstRemaining = 0.f;
		bRunStartTurning = false;
		return;
	}
	SprintBurstRemaining = FMath::Max(0.f, SprintBurstRemaining - DeltaTime);

	const FVector InputDir = Acceleration.GetSafeNormal2D();
	if (InputDir.IsNearlyZero())
	{
		SprintBurstRemaining = 0.f;
		bRunStartTurning = false;
		if (Velocity.Size2D() < MaxHoverSpeed * 0.5f)
		{
			bSprintBurstPending = true; // Came to a stop with sprint still held: the next push kicks again.
		}
		return;
	}

	const float FacingError = FMath::Abs(FMath::FindDeltaAngleDegrees(UpdatedComponent->GetComponentRotation().Yaw, InputDir.Rotation().Yaw));
	if (FacingError < 3.f)
	{
		bRunStartTurning = false;
	}
	if (bSprintBurstPending)
	{
		bSprintBurstPending = false;
		bRunStartTurning = FacingError >= 3.f;
		DashFacingEndTime = -1.0e9; // The run takes over from a locked-on dash's facing.
		// Already at run speed that way (landing from a running jump, re-pressing sprint): nothing to kick.
		const float RunSpeed = SprintSpeed * (IsLockedOn() ? LockOnSpeedScale : 1.f);
		if (FVector::DotProduct(Velocity, InputDir) < RunSpeed * 0.9f)
		{
			SprintBurstRemaining = SprintBurstTime;
			bDashRecovering = false;
		}
		if (IsSprintBursting() || FacingError > 30.f)
		{
			OnRunKick.Broadcast();
		}
	}
}

void UHeavyMovementComponent::CancelRunTurn()
{
	if (IsRunTurning())
	{
		RunTurnElapsed = -1.f;
		OnRunTurnCancelled.Broadcast();
	}
}

void UHeavyMovementComponent::UpdateRunTurn(float DeltaTime)
{
	const FVector InputDir = Acceleration.GetSafeNormal2D();

	if (!IsRunTurning())
	{
		// A burst or dash has its own way of changing direction.
		if (!bEnableRunTurn || !IsRunning() || IsSprintBursting() || IsDashRotationLocked() || IsBackstepFacing()
			|| Velocity.Size2D() < RunTurnMinSpeed
			|| FVector::DotProduct(Velocity.GetSafeNormal2D(), InputDir) > FMath::Cos(FMath::DegreesToRadians(RunTurnMinAngle)))
		{
			return;
		}
		RunTurnElapsed = 0.f;
		RunTurnStartVelocity = FVector(Velocity.X, Velocity.Y, 0.f);
		RunTurnStartYaw = UpdatedComponent->GetComponentRotation().Yaw;
		// Always turn left (negative yaw), the way the clip twists.
		RunTurnDeltaYaw = FMath::FindDeltaAngleDegrees(RunTurnStartYaw, InputDir.Rotation().Yaw);
		if (RunTurnDeltaYaw > 0.f)
		{
			RunTurnDeltaYaw -= 360.f;
		}
		bRunStartTurning = false;
		bDashRecovering = false;
		OnRunTurnStarted.Broadcast();
		return;
	}

	// Left the ground, or steered back to the old direction while still skidding.
	const bool bSteeredBack = IsRunTurnSkidding() && FVector::DotProduct(RunTurnStartVelocity.GetSafeNormal(), InputDir) > 0.7f;
	if (!bHoverGrounded || bSteeredBack)
	{
		CancelRunTurn();
		return;
	}

	const bool bWasSkidding = IsRunTurnSkidding();
	RunTurnElapsed += DeltaTime;
	if (bWasSkidding && !IsRunTurnSkidding() && IsRunning())
	{
		bSprintBurstPending = false;
		SprintBurstRemaining = SprintBurstTime;
	}
	if (RunTurnElapsed >= RunTurnTime)
	{
		RunTurnElapsed = -1.f;
	}
}

bool UHeavyMovementComponent::IsLockedRunning() const
{
	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() < LockedRunStartTime)
	{
		return false;
	}
	// The dash keeps priority until it is finished; after that, running takes over from the dash facing.
	return bLockedRunFacesInput && IsLockedOn() && IsSprintActive() && !IsDashing() && !IsDashRotationLocked() && !Acceleration.GetSafeNormal2D().IsNearlyZero();
}

bool UHeavyMovementComponent::IsFacingAim() const
{
	return !AimDirection.IsNearlyZero() && !IsLockedOn() && !IsRunning() && !IsRunTurning()
		&& !IsDashing() && !IsDashRotationLocked() && !IsBackstepFacing();
}

void UHeavyMovementComponent::SetLockOnTarget(AActor* NewTarget)
{
	LockOnTarget = NewTarget;
	if (NewTarget)
	{
		LockOnFocusLocation = NewTarget->GetActorLocation();
	}
	else
	{
		DashFacingEndTime = -1.0e9;
	}
}

void UHeavyMovementComponent::HoldDashFacing(float Duration)
{
	if (const UWorld* World = GetWorld())
	{
		DashFacingEndTime = World->GetTimeSeconds() + FMath::Max(0.f, Duration);
	}
}

bool UHeavyMovementComponent::IsHoldingDashFacing() const
{
	const UWorld* World = GetWorld();
	return World && World->GetTimeSeconds() < DashFacingEndTime;
}

bool UHeavyMovementComponent::CanDash() const
{
	if (!IsHovering() || IsDashing() || GetDashCooldownRemaining() > 0.f || !CanUseFuel())
	{
		return false;
	}
	if (!bHoverGrounded)
	{
		if (!bAllowAirDash)
		{
			return false;
		}
		if (MaxAirDashes > 0 && AirDashesUsed >= MaxAirDashes)
		{
			return false;
		}
	}
	return true;
}

float UHeavyMovementComponent::GetDashCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}
	const bool bChainedAirDash = !bHoverGrounded && AirDashesUsed > 0;
	const float Cooldown = bChainedAirDash ? FMath::Max(DashCooldown, AirDashCooldown) : DashCooldown;
	return FMath::Max(0.f, static_cast<float>(LastDashStartTime + Cooldown - World->GetTimeSeconds()));
}

bool UHeavyMovementComponent::IsDashInvulnerable() const
{
	const UWorld* World = GetWorld();
	return World && (World->GetTimeSeconds() - LastDashStartTime) <= DashInvulnerabilityTime;
}

bool UHeavyMovementComponent::TryDash(FVector WorldDirection, FVector FallbackForward)
{
	if (!CanDash())
	{
		return false;
	}

	// Facing for a back-step: the lock-on target, or where the camera looks.
	FVector FaceDir = FallbackForward.GetSafeNormal2D();
	if (IsLockedOn())
	{
		const FVector ToTarget = (LockOnFocusLocation - UpdatedComponent->GetComponentLocation()).GetSafeNormal2D();
		FaceDir = ToTarget.IsNearlyZero() ? FaceDir : ToTarget;
	}

	FVector Dir = WorldDirection.GetSafeNormal2D();
	bool bBackstep = Dir.IsNearlyZero();
	if (bBackstep)
	{
		Dir = -FaceDir;
	}
	else if (IsLockedOn() && LockedBackstepInputAngle > 0.f)
	{
		// Locked on and pulling away from the target: jump backward instead of turning around.
		bBackstep = FVector::DotProduct(Dir, -FaceDir) >= FMath::Cos(FMath::DegreesToRadians(LockedBackstepInputAngle));
	}
	if (Dir.IsNearlyZero())
	{
		return false;
	}
	bLastDashWasBackstep = bBackstep;
	CancelRunTurn();
	bFaceDash = !bBackstep;
	SpendFuel(DashFuelCost);

	if (!bHoverGrounded)
	{
		++AirDashesUsed;
	}

	DashDirection = Dir;
	bDashRecovering = false;
	SetThrusting(false);

	// Locked on: a dash with input turns Heavy to look where it lunges, then it turns back to the target.
	// A back-step keeps facing the target.
	DashFacingEndTime = -1.0e9;
	if (IsLockedOn() && !bBackstep)
	{
		HoldDashFacing(LockedDashFacingTime);
	}

	if (bBackstep)
	{
		// Facing elsewhere: turn first, PhysHover starts the lunge when the turn time is up.
		BackstepFaceDirection = FaceDir;
		const float Angle = FMath::Abs(FMath::FindDeltaAngleDegrees(UpdatedComponent->GetComponentRotation().Yaw, FaceDir.Rotation().Yaw));
		if (Angle > BackstepTurnMinAngle && BackstepTurnTime > 0.f)
		{
			BackstepTurnRemaining = BackstepTurnTime * Angle / 180.f;
			return true;
		}
	}
	BeginDashLunge();
	return true;
}

void UHeavyMovementComponent::BeginDashLunge()
{
	BackstepTurnRemaining = 0.f;
	DashTimeRemaining = DashDuration;
	LastDashStartTime = GetWorld()->GetTimeSeconds();
	AirMomentumSpeed = 0.f; // An air dash ends the momentum of a running jump.

	// Back-step hop: leave the hover spring and arc back down under gravity (no OnLiftoff, so no jump clip).
	if (bLastDashWasBackstep && BackstepHopSpeed > 0.f && (bHoverGrounded || bBackstepHopInAir))
	{
		Velocity.Z = BackstepHopSpeed;
		bInLiftoff = true;
		bHoverGrounded = false;
		bLiftoffFueled = true; // Paid for by the dash.
		bBackstepHopping = true;
	}
	OnDashStarted.Broadcast();
}

float UHeavyMovementComponent::GetMaxBrakingDeceleration() const
{
	return IsHovering() ? HoverBrakingDeceleration : Super::GetMaxBrakingDeceleration();
}

bool UHeavyMovementComponent::ShouldRemainVertical() const
{
	// Keep the capsule upright while hovering; visual banking is done on the mesh, not the capsule.
	return IsHovering() || Super::ShouldRemainVertical();
}

void UHeavyMovementComponent::PhysCustom(float DeltaTime, int32 Iterations)
{
	if (CustomMovementMode == static_cast<uint8>(EHeavyMovementMode::Hover))
	{
		PhysHover(DeltaTime, Iterations);
		return;
	}
	Super::PhysCustom(DeltaTime, Iterations);
}

bool UHeavyMovementComponent::TraceHoverGround(float& OutGroundZ)
{
	bool bGroundInReach = false;
	HoverGroundDistance = -1.f;

	const UCapsuleComponent* Capsule = CharacterOwner ? CharacterOwner->GetCapsuleComponent() : nullptr;
	if (!Capsule)
	{
		return false;
	}

	const float HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
	const FVector Center = UpdatedComponent->GetComponentLocation();
	// Start the sphere inside the capsule so it never begins penetrating the ground.
	const float SphereRadius = FMath::Min(HoverTraceRadius, Capsule->GetScaledCapsuleRadius());
	const FVector Start = Center - FVector(0.f, 0.f, HalfHeight - SphereRadius);
	const float Reach = HoverHeight + HoverTraceExtraDistance;
	const FVector End = Start - FVector(0.f, 0.f, Reach);

	FCollisionQueryParams Params(SCENE_QUERY_STAT(HeavyHoverTrace), false, CharacterOwner);
	FCollisionResponseParams ResponseParams;
	InitCollisionParams(Params, ResponseParams);

	FHitResult Hit;
	const bool bHit = GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, UpdatedComponent->GetCollisionObjectType(),
		FCollisionShape::MakeSphere(SphereRadius), Params, ResponseParams);

	const float MinNormalZ = FMath::Cos(FMath::DegreesToRadians(HoverMaxSlopeAngle));
	if (bHit && !Hit.bStartPenetrating && Hit.ImpactNormal.Z >= MinNormalZ)
	{
		OutGroundZ = Hit.ImpactPoint.Z;
		HoverGroundDistance = FMath::Max(0.f, (Center.Z - HalfHeight) - OutGroundZ);
		bGroundInReach = true;
	}

	if (bDrawHoverDebug)
	{
		const FColor Color = bGroundInReach ? (bInLiftoff ? FColor::Yellow : FColor::Green) : FColor::Red;
		DrawDebugLine(GetWorld(), Start, bHit ? Hit.Location : End, Color, false, -1.f, 0, 2.f);
		if (bHit)
		{
			DrawDebugSphere(GetWorld(), Hit.Location, SphereRadius, 12, Color, false, -1.f);
		}
	}

	return bGroundInReach;
}

void UHeavyMovementComponent::PhysHover(float DeltaTime, int32 Iterations)
{
	if (DeltaTime < MIN_TICK_TIME || !CharacterOwner || !UpdatedComponent)
	{
		return;
	}

	const float HalfHeight = CharacterOwner->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	float RemainingTime = DeltaTime;

	while (RemainingTime >= MIN_TICK_TIME && Iterations < MaxSimulationIterations)
	{
		++Iterations;
		const float Step = GetSimulationTimeStep(RemainingTime, Iterations);
		RemainingTime -= Step;

		float GroundZ = 0.f;
		const bool bGroundInReach = TraceHoverGround(GroundZ);

		// After a liftoff, ignore the spring until Heavy is coming back down close to the ground.
		if (bInLiftoff && bGroundInReach && Velocity.Z <= 0.f && HoverGroundDistance <= LandingCatchHeight)
		{
			bInLiftoff = false;
		}

		const bool bWasGrounded = bHoverGrounded;
		const bool bNowGrounded = bGroundInReach && !bInLiftoff;
		if (bWasGrounded && !bNowGrounded)
		{
			CaptureAirMomentum(Velocity.Size2D()); // Ran off a ledge.
		}
		bHoverGrounded = bNowGrounded;
		if (!bNowGrounded)
		{
			AirMomentumSpeed = FMath::Min(AirMomentumSpeed, static_cast<float>(Velocity.Size2D()));
		}
		const bool bGrounded = bHoverGrounded;
		if (bGrounded && !bWasGrounded)
		{
			OnHoverLanded.Broadcast();
		}
		if (bGrounded)
		{
			AirDashesUsed = 0;
			bBackstepHopping = false;
		}

		// Back-step turn: Heavy brakes and turns in place, then the lunge starts.
		const bool bTurningThisStep = IsBackstepTurning();
		if (bTurningThisStep)
		{
			BackstepTurnRemaining -= Step;
			if (BackstepTurnRemaining <= 0.f)
			{
				BeginDashLunge();
			}
		}

		// Dash timer.
		const bool bDashingThisStep = DashTimeRemaining > 0.f;
		const bool bTurnOnlyThisStep = bTurningThisStep && !bDashingThisStep;
		if (bDashingThisStep)
		{
			DashTimeRemaining -= Step;
			if (DashTimeRemaining <= 0.f)
			{
				DashTimeRemaining = 0.f;
				bDashRecovering = true;
				OnDashEnded.Broadcast();
			}
		}

		// Thrust: holding jump in the air with fuel left, once Heavy is no longer rising faster than the climb speed.
		// Suspended during a dash (the dash holds altitude on its own).
		const bool bCanThrust = !bGrounded && bThrustHeld && CanUseFuel() && !bDashingThisStep && !bTurnOnlyThisStep;
		SetThrusting(bCanThrust && (bIsThrusting || Velocity.Z <= ThrustClimbSpeed));

		UpdateSprintBurst(Step);
		UpdateRunTurn(Step);

		// --- Horizontal: accelerate toward camera-relative input with some inertia ---
		FVector Horizontal(Velocity.X, Velocity.Y, 0.f);

		// After a dash, bleed only the speed above the current top speed so it flows into normal movement.
		if (bDashRecovering && !bDashingThisStep)
		{
			const float MaxSpeedNow = GetCurrentMaxHoverSpeed();
			const float Speed = Horizontal.Size();
			if (Speed > MaxSpeedNow)
			{
				Horizontal = Horizontal.GetSafeNormal() * FMath::FInterpConstantTo(Speed, MaxSpeedNow, Step, DashExitDeceleration);
			}
			else
			{
				bDashRecovering = false;
			}
		}
		FVector InputDir = Acceleration.GetSafeNormal2D();
		if (IsSprintActive() && IsDashRotationLocked() && !InputDir.IsNearlyZero())
		{
			InputDir = DashDirection; // Carry the dash through; the run changes direction only after it.
		}
		const float Control = bGrounded ? 1.f : (bIsThrusting ? ThrustAirControl : HoverAirControl);

		FVector DesiredVelocity = FVector::ZeroVector;
		float Rate = HoverBrakingDeceleration;
		if (!InputDir.IsNearlyZero() && !bTurnOnlyThisStep)
		{
			DesiredVelocity = InputDir * GetCurrentMaxHoverSpeed() * FMath::Clamp(AnalogInputModifier, 0.f, 1.f);
			Rate = GetCurrentHoverAcceleration();
			if (FVector::DotProduct(Horizontal, InputDir) < 0.f)
			{
				Rate *= DirectionChangeAccelerationScale;
			}
			if (IsRunning() && !Horizontal.IsNearlyZero())
			{
				// Grip: the further the velocity points away from the input (full effect from 30 degrees), the harder it swings.
				const float Angle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Horizontal.GetSafeNormal(), InputDir), -1.f, 1.f)));
				Rate = FMath::Max(Rate, FMath::Lerp(Rate, SprintTurnAcceleration, FMath::Min(Angle / 30.f, 1.f)));
			}
			if (IsSprintBursting())
			{
				DesiredVelocity = InputDir * SprintBurstSpeed * (IsLockedOn() ? LockOnSpeedScale : 1.f) * FMath::Clamp(AnalogInputModifier, 0.f, 1.f);
				Rate = SprintBurstAcceleration;
			}
		}
		if (bDashingThisStep)
		{
			// Locked lunge: fixed speed along the dash direction, input ignored.
			Horizontal = DashDirection * DashSpeed;
		}
		else if (IsRunTurnSkidding())
		{
			// Skid straight on, slowing evenly to a stop right when the burst starts.
			const float SkidTime = FMath::Max(RunTurnTime * RunTurnSkidPortion, 0.01f);
			Horizontal = FMath::VInterpConstantTo(Horizontal, FVector::ZeroVector, Step, RunTurnStartVelocity.Size() / SkidTime);
		}
		else
		{
			Horizontal = FMath::VInterpConstantTo(Horizontal, DesiredVelocity, Step, Rate * Control);
		}

		// --- Vertical: spring/damper toward hover height, gravity when nothing is below ---
		float VerticalSpeed = Velocity.Z;
		if (bBackstepHopping && !bHoverGrounded && !bIsThrusting) // Live flag: the lunge may start mid-step.
		{
			VerticalSpeed = FMath::Max(VerticalSpeed + GetGravityZ() * BackstepHopGravityScale * Step, -GetPhysicsVolume()->TerminalVelocity);
		}
		else if ((bDashingThisStep || bTurnOnlyThisStep) && !bGrounded && !bBackstepHopping)
		{
			// Air dash holds altitude.
			VerticalSpeed = 0.f;
		}
		else if (bGrounded)
		{
			const float TargetZ = GroundZ + HoverHeight + HalfHeight;
			const float Error = TargetZ - UpdatedComponent->GetComponentLocation().Z;
			// Implicit damping keeps the spring stable at low frame rates.
			VerticalSpeed = (VerticalSpeed + Error * HoverStiffness * Step) / (1.f + HoverDamping * Step);
			VerticalSpeed = FMath::Clamp(VerticalSpeed, -MaxHoverVerticalSpeed, MaxHoverVerticalSpeed);
		}
		else if (bIsThrusting)
		{
			// Thrusters ease vertical speed toward a gentle climb (also arresting a fall).
			VerticalSpeed = FMath::FInterpConstantTo(VerticalSpeed, ThrustClimbSpeed, Step, ThrustAcceleration);
		}
		else
		{
			VerticalSpeed = FMath::Max(VerticalSpeed + GetGravityZ() * Step, -GetPhysicsVolume()->TerminalVelocity);
		}

		UpdateFuel(Step);

		Velocity = FVector(Horizontal.X, Horizontal.Y, VerticalSpeed);

		// --- Move and slide along anything we bump into ---
		const FVector OldLocation = UpdatedComponent->GetComponentLocation();
		const FVector Delta = Velocity * Step;
		FHitResult Hit(1.f);
		SafeMoveUpdatedComponent(Delta, UpdatedComponent->GetComponentQuat(), true, Hit);

		if (Hit.IsValidBlockingHit())
		{
			HandleImpact(Hit, Step, Delta);
			SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
		}

		// Derive velocity from where we actually ended up, so walls bleed off speed.
		if (!bJustTeleported && Step > UE_KINDA_SMALL_NUMBER)
		{
			Velocity = (UpdatedComponent->GetComponentLocation() - OldLocation) / Step;
		}
	}
}
