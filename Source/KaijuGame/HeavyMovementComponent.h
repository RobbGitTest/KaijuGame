// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HeavyMovementComponent.generated.h"

/** Custom movement sub-modes used with MOVE_Custom. */
UENUM(BlueprintType)
enum class EHeavyMovementMode : uint8
{
	None  UMETA(Hidden),
	Hover UMETA(DisplayName = "Hover"),
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHeavyMovementEvent);

/**
 * Grounded hover movement for Heavy (GDD 8.2).
 *
 * Runs as MOVE_Custom / EHeavyMovementMode::Hover. Each step:
 *  - a downward sphere sweep finds the ground below the capsule,
 *  - a spring/damper eases the capsule toward HoverHeight above that ground,
 *  - horizontal velocity accelerates toward the camera-relative input direction with a little inertia,
 *  - if no ground is within reach, gravity takes over until the sweep finds ground again.
 *
 * On top of that:
 *  - Sprint: while held, top speed / acceleration switch to the sprint values. Free, no resource.
 *  - Liftoff: a free jet jump from the ground, launching up and along the input direction.
 *  - Thrust: holding the jump button in the air spends fuel to climb gently once Heavy stops rising.
 *    Fuel recharges on its own while grounded.
 */
UCLASS(ClassGroup = (Movement), meta = (BlueprintSpawnableComponent))
class KAIJUGAME_API UHeavyMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UHeavyMovementComponent();

	// --- Horizontal movement ---------------------------------------------------------------

	/** Top hover speed at full stick deflection (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Horizontal", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxHoverSpeed = 1200.f;

	/** How fast velocity moves toward the input direction (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Horizontal", meta = (ClampMin = "0"))
	float HoverAcceleration = 2400.f;

	/** How fast Heavy slows down with no input (cm/s^2). Lower = more drift. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Horizontal", meta = (ClampMin = "0"))
	float HoverBrakingDeceleration = 1800.f;

	/**
	 * Acceleration multiplier when the input points against the current velocity (sharp turns / reversals).
	 * Below 1 = more Armored Core-style slide on direction changes, above 1 = snappier turns.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Horizontal", meta = (ClampMin = "0"))
	float DirectionChangeAccelerationScale = 1.f;

	/** Fraction of horizontal acceleration available while airborne (no ground within reach). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Horizontal", meta = (ClampMin = "0", ClampMax = "1"))
	float HoverAirControl = 0.4f;

	// --- Sprint ----------------------------------------------------------------------------

	/** Top speed while the sprint button is held (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint", meta = (ClampMin = "0", Units = "cm/s"))
	float SprintSpeed = 2000.f;

	/** Acceleration while sprinting (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint", meta = (ClampMin = "0"))
	float SprintAcceleration = 3000.f;

	/**
	 * Grip while running: acceleration used to swing the velocity toward new input (cm/s^2). Higher = sharper turns, less
	 * slide. A 90 degree turn at run speed takes about 2800 / this seconds. Going straight still uses SprintAcceleration.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint", meta = (ClampMin = "0"))
	float SprintTurnAcceleration = 12000.f;

	/** How fast Heavy's body turns toward the input while running, when not locked on (deg/s). Never slower than RotationRate. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint", meta = (ClampMin = "0"))
	float SprintTurnRate = 720.f;

	/**
	 * Running only works over ground. On: jumping or dropping out of a run keeps that speed until landing (it can be lost
	 * but not gained; an air dash ends it). Off: speed above MaxHoverSpeed bleeds off in the air.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint")
	bool bKeepSprintMomentumInAir = true;

	// Run burst: starting a run on the ground kicks Heavy above run speed for a moment, then it settles to SprintSpeed.

	/** How long the kick lasts (s). 0 = no burst, Heavy just accelerates with SprintAcceleration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Burst", meta = (ClampMin = "0", Units = "s"))
	float SprintBurstTime = 0.2f;

	/** Speed the kick aims for (cm/s). Above SprintSpeed = a visible surge; equal to it = just a very fast start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Burst", meta = (ClampMin = "0", Units = "cm/s"))
	float SprintBurstSpeed = 2600.f;

	/** Acceleration during the kick (cm/s^2). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Burst", meta = (ClampMin = "0"))
	float SprintBurstAcceleration = 20000.f;

	/** Turn rate toward the input when a run starts, until Heavy faces it (not locked on; deg/s). After a dash this waits for the dash to finish. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Burst", meta = (ClampMin = "0"))
	float SprintBurstTurnRate = 900.f;

	// Run turn-around: reversing direction at run speed skids to a stop while Heavy whips around, then bursts back.

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Turn Around")
	bool bEnableRunTurn = true;

	/** Input must point at least this far away from the current movement (deg). Gentler turns just steer. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Turn Around", meta = (ClampMin = "90", ClampMax = "180", Units = "deg"))
	float RunTurnMinAngle = 120.f;

	/** Heavy must be moving at least this fast (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Turn Around", meta = (ClampMin = "0", Units = "cm/s"))
	float RunTurnMinSpeed = 1300.f;

	/** Length of the whole move (s). The animation is sped up or slowed down to match. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Turn Around", meta = (ClampMin = "0.1", Units = "s"))
	float RunTurnTime = 0.467f;

	/** Part of the move spent skidding to a stop. After it, Heavy bursts off in the new direction. Lower = shorter skid. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Sprint|Turn Around", meta = (ClampMin = "0.05", ClampMax = "1"))
	float RunTurnSkidPortion = 0.55f;

	/** True during a run turn-around. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Sprint")
	bool IsRunTurning() const { return RunTurnElapsed >= 0.f; }

	// --- Liftoff (jump) --------------------------------------------------------------------

	/** Upward speed given by the liftoff (cm/s). Peak height is roughly v^2 / (2 * gravity). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Liftoff", meta = (ClampMin = "0", Units = "cm/s"))
	float LiftoffVerticalSpeed = 1400.f;

	/** Horizontal speed added along the movement input at liftoff (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Liftoff", meta = (ClampMin = "0", Units = "cm/s"))
	float LiftoffHorizontalBoost = 600.f;

	/** Cap on horizontal speed right after liftoff (cm/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Liftoff", meta = (ClampMin = "0", Units = "cm/s"))
	float LiftoffMaxHorizontalSpeed = 2400.f;

	/**
	 * After a liftoff, the hover spring re-engages once Heavy is falling and the ground is within
	 * this distance below the capsule (cm). Larger = softer, earlier catch.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Liftoff", meta = (ClampMin = "0", Units = "cm"))
	float LandingCatchHeight = 150.f;

	// --- Air thrust / fuel -----------------------------------------------------------------

	/** Vertical speed the thrusters settle at while holding jump in the air (cm/s). Positive = gentle climb. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Thrust", meta = (Units = "cm/s"))
	float ThrustClimbSpeed = 250.f;

	/** How hard the thrusters push vertical speed toward ThrustClimbSpeed (cm/s^2). Higher = catches falls faster. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Thrust", meta = (ClampMin = "0"))
	float ThrustAcceleration = 3000.f;

	/** Horizontal air control while thrusting (replaces HoverAirControl). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Thrust", meta = (ClampMin = "0", ClampMax = "1"))
	float ThrustAirControl = 0.6f;

	// --- Fuel: shared by every move that burns the blue flame -------------------------------

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "1"))
	float MaxFuel = 100.f;

	/** Fuel spent per second of air thrust. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float FuelDrainPerSecond = 25.f;

	/** Fuel spent per second of running. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float SprintFuelPerSecond = 12.f;

	/** Fuel spent by a dash. Any fuel left is enough to dash, but emptying the tank causes exhaustion. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float DashFuelCost = 25.f;

	/** Fuel spent by a liftoff. Heavy can still jump when exhausted: free, and with the red flame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float LiftoffFuelCost = 10.f;

	/** Fuel regained per second while grounded. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float FuelRechargePerSecond = 80.f;

	/** Seconds after the last fuel use before the ground recharge starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0", Units = "s"))
	float FuelRechargeDelay = 0.4f;

	/** Fuel regained per second in the air. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0"))
	float FuelAirRechargePerSecond = 15.f;

	/** Seconds after the last fuel use before the air recharge starts. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0", Units = "s"))
	float FuelAirRechargeDelay = 0.5f;

	/** Seconds before any recharge starts after emptying the tank (replaces the shorter delays above). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0", Units = "s"))
	float FuelExhaustedDelay = 0.8f;

	/** Exhaustion ends once the tank is back to this fraction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Fuel", meta = (ClampMin = "0", ClampMax = "1"))
	float FuelExhaustedRecovery = 0.3f;

	// --- Dash ------------------------------------------------------------------------------

	/** Horizontal speed during the dash (cm/s). Distance is about DashSpeed * DashDuration plus the bleed-off. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "cm/s"))
	float DashSpeed = 3500.f;

	/** How long the dash lunge lasts (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0.01", Units = "s"))
	float DashDuration = 0.2f;

	/** After the lunge, speed above the normal/sprint top speed bleeds off at this rate (cm/s^2). Higher = shorter slide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0"))
	float DashExitDeceleration = 7000.f;

	/** Time from the start of one dash until the next is allowed (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "s"))
	float DashCooldown = 0.6f;

	/** Same, between two air dashes without landing (s). Longer, so each dash animation can read. Never shorter than DashCooldown. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "s"))
	float AirDashCooldown = 0.8f;

	/** Allow dashing while airborne. During an air dash gravity is paused (altitude is held). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash")
	bool bAllowAirDash = true;

	/** Air dashes allowed before touching the ground again. 0 = unlimited (only fuel and the cooldown limit it). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", EditCondition = "bAllowAirDash"))
	int32 MaxAirDashes = 0;

	/**
	 * Invulnerability window from the start of the dash (s). Not used by anything yet:
	 * the future health component should check IsDashInvulnerable().
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "s"))
	float DashInvulnerabilityTime = 0.15f;

	/** Liftoff (jump) is blocked for this long after a dash starts (s). Should be at least DashDuration. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "s"))
	float DashJumpLockout = 0.35f;

	/** Turn-rate multiplier while the dash rotation lock is active (0 = no turning, 1 = normal turning). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", ClampMax = "1"))
	float DashRotationRateScale = 0.1f;

	/** How long the turn-rate limit lasts after the dash itself ends (s), so Heavy doesn't snap around on exit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash", meta = (ClampMin = "0", Units = "s"))
	float DashRotationLockExtraTime = 0.1f;

	/** True while liftoff is blocked by a recent dash. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsDashJumpLocked() const { return IsBackstepTurning() || GetTimeSinceDashStart() < DashJumpLockout; }

	/** True while turning is limited by a recent dash. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsDashRotationLocked() const { return GetTimeSinceDashStart() < DashDuration + DashRotationLockExtraTime; }

	// Back-step: a dash with no input (or, locked on, with input pointing away from the target). Heavy jumps backward
	// while facing where the camera looks, or the target. If it faces elsewhere it first turns, then dashes.

	/** Time a full 180 degree turn takes before a back-step (s). Smaller turns take proportionally less. 0.083 = 5 frames at 60 fps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep", meta = (ClampMin = "0", Units = "s"))
	float BackstepTurnTime = 0.083f;

	/** Upward speed of the small hop when a back-step starts on the ground (cm/s). 0 = no hop, Heavy slides back at hover height. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep", meta = (ClampMin = "0", Units = "cm/s"))
	float BackstepHopSpeed = 450.f;

	/** Gravity multiplier during the hop. Higher = shorter, snappier hop (with the same peak, raise BackstepHopSpeed too). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep", meta = (ClampMin = "0.1"))
	float BackstepHopGravityScale = 1.f;

	/** Also hop when the back-step starts in the air (otherwise an air back-step holds altitude like other air dashes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep")
	bool bBackstepHopInAir = false;

	/** True from the back-step hop until the hover catches Heavy again. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsBackstepHopping() const { return bBackstepHopping; }

	/** Heavy dashes right away if it is already within this angle of the back-step facing (deg). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float BackstepTurnMinAngle = 15.f;

	/** Locked on: input within this angle of straight away from the target back-steps instead of turning and lunging (deg). 0 = only without input. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Dash|Backstep", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float LockedBackstepInputAngle = 30.f;

	/** True during the quick turn before a back-step. The dash itself (OnDashStarted) has not started yet. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsBackstepTurning() const { return BackstepTurnRemaining > 0.f; }

	/** True while a free (not locked on) dash snaps Heavy to face where it lunges, so the forward dash clip always fits. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsFacingDash() const { return bFaceDash && !IsLockedOn() && IsDashRotationLocked(); }

	/** True if the last dash was a back-step (Heavy jumps backward, see above). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool WasLastDashBackstep() const { return bLastDashWasBackstep; }

	// --- Lock-on ---------------------------------------------------------------------------
	// While a lock-on target is set Heavy faces the target and strafes (movement input no longer turns the body).

	/** Turn rate (deg/s) used to keep facing the lock-on target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn", meta = (ClampMin = "0", Units = "deg"))
	float LockOnTurnRate = 540.f;

	/** Max speed multiplier while locked on (strafing). 1 = same as free movement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn", meta = (ClampMin = "0.1", ClampMax = "2"))
	float LockOnSpeedScale = 1.f;

	/** Locked-on dash with input: Heavy snaps to face the dash direction at this turn rate (deg/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn", meta = (ClampMin = "0", Units = "deg"))
	float LockedDashTurnRate = 1800.f;

	/**
	 * Locked-on dash with input: how long Heavy keeps facing the dash direction before turning back to the target (s).
	 * The animation instance overrides this with the forward-dash clip's length when one is assigned.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn", meta = (ClampMin = "0", Units = "s"))
	float LockedDashFacingTime = 0.5f;

	/** If true, sprinting while locked on turns Heavy to run where the input points; releasing sprint turns it back to the target. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn")
	bool bLockedRunFacesInput = true;

	/** Locked-on running: turn rate (deg/s) toward the movement input. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|LockOn", meta = (ClampMin = "0", Units = "deg"))
	float LockedRunTurnRate = 900.f;

	/** True while locked on and running: Heavy faces the movement input instead of the target. */
	UFUNCTION(BlueprintPure, Category = "Heavy|LockOn")
	bool IsLockedRunning() const;

	UFUNCTION(BlueprintCallable, Category = "Heavy|LockOn")
	void SetLockOnTarget(AActor* NewTarget);

	UFUNCTION(BlueprintPure, Category = "Heavy|LockOn")
	AActor* GetLockOnTarget() const { return LockOnTarget.Get(); }

	UFUNCTION(BlueprintPure, Category = "Heavy|LockOn")
	bool IsLockedOn() const { return LockOnTarget.IsValid(); }

	/** Point Heavy turns to face while locked on (set by the character every frame). */
	void SetLockOnFocusLocation(const FVector& Location) { LockOnFocusLocation = Location; }

	/** Keep facing DashDirection for Duration seconds from now (locked-on dash). */
	UFUNCTION(BlueprintCallable, Category = "Heavy|LockOn")
	void HoldDashFacing(float Duration);

	/** True while a locked-on dash is overriding the facing. */
	UFUNCTION(BlueprintPure, Category = "Heavy|LockOn")
	bool IsHoldingDashFacing() const;

	// --- Free aim --------------------------------------------------------------------------
	// Firing without a lock-on: Heavy faces where the camera aims and strafes, until the gun rests again.

	/** Turn rate (deg/s) toward the aim while firing without a lock-on. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|FreeAim", meta = (ClampMin = "0", Units = "deg"))
	float AimTurnRate = 720.f;

	/** Face this direction instead of the movement input. Zero = off. Dashes, runs and lock-on take priority. */
	void SetAimDirection(const FVector& Direction) { AimDirection = Direction.GetSafeNormal2D(); }

	/** True while Heavy faces the free aim and strafes. */
	UFUNCTION(BlueprintPure, Category = "Heavy|FreeAim")
	bool IsFacingAim() const;

	FVector GetAimDirection() const { return AimDirection; }

	// --- Vertical (hover spring) -----------------------------------------------------------

	/** Gap between the bottom of the capsule and the ground (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Spring", meta = (ClampMin = "0", Units = "cm"))
	float HoverHeight = 120.f;

	/** Spring stiffness pulling Heavy to hover height (1/s^2). Higher = tighter terrain following. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Spring", meta = (ClampMin = "0"))
	float HoverStiffness = 120.f;

	/** Spring damping (1/s). About 2*sqrt(Stiffness) is critically damped; lower = bouncier. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Spring", meta = (ClampMin = "0"))
	float HoverDamping = 18.f;

	/** Cap on vertical speed produced by the hover spring (cm/s), so steps and ledges don't launch Heavy. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Spring", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxHoverVerticalSpeed = 1500.f;

	/** How far below hover height the ground sweep still counts as "grounded" (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Ground Trace", meta = (ClampMin = "0", Units = "cm"))
	float HoverTraceExtraDistance = 200.f;

	/** Radius of the downward ground sweep (cm). Larger smooths over small bumps and gaps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Ground Trace", meta = (ClampMin = "1", Units = "cm"))
	float HoverTraceRadius = 40.f;

	/** Steepest surface Heavy hovers over, in degrees. Steeper hits are ignored (Heavy falls / slides). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Ground Trace", meta = (ClampMin = "0", ClampMax = "89"))
	float HoverMaxSlopeAngle = 60.f;

	/** Draw the ground sweep in the world. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|Hover|Debug")
	bool bDrawHoverDebug = false;

	// --- State (read-only) -----------------------------------------------------------------

	/** True when the ground sweep found hoverable ground this step. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Hover")
	bool IsHoverGrounded() const { return bHoverGrounded; }

	/** Distance from capsule bottom to the ground, or -1 when no ground is in reach. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Hover")
	float GetHoverGroundDistance() const { return HoverGroundDistance; }

	UFUNCTION(BlueprintPure, Category = "Heavy|Hover")
	bool IsHovering() const { return MovementMode == MOVE_Custom && CustomMovementMode == static_cast<uint8>(EHeavyMovementMode::Hover); }

	UFUNCTION(BlueprintCallable, Category = "Heavy|Hover")
	void StartHovering();

	// --- Sprint / liftoff / thrust API -----------------------------------------------------

	/** LockedRunDelay: locked on, Heavy only turns into the run after this long (s), so a dash tap doesn't spin it. */
	UFUNCTION(BlueprintCallable, Category = "Heavy|Sprint")
	void SetSprinting(bool bNewSprinting, float LockedRunDelay = 0.f);

	/** True while sprint is held, even if it gives no speed right now (see IsSprintActive). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Sprint")
	bool IsSprinting() const { return bWantsToSprint; }

	/** True while sprint is held and Heavy can run: hovering over ground, with fuel. Never in the air. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Sprint")
	bool IsSprintActive() const;

	/** True while Heavy is actually running: IsSprintActive with movement input, and not dashing. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Sprint")
	bool IsRunning() const;

	/** True during the kick at the start of a run. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Sprint")
	bool IsSprintBursting() const { return SprintBurstRemaining > 0.f; }

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnRunTurnStarted;

	/** The turn-around was cut short (jump, dash, left the ground, or steered back). */
	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnRunTurnCancelled;

	/** Fired when a run starts with a burst or a sharp turn. After a dash, that is once the dash has finished. */
	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnRunKick;

	/** True while a move burns fuel: running, dashing, thrusting or rising from a fuelled liftoff. Matches the blue flame. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Fuel")
	bool IsBurningFuel() const { return bBurningFuel; }

	/** True from running the tank dry until it has refilled to FuelExhaustedRecovery. No running, dashing or thrusting. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Fuel")
	bool IsFuelExhausted() const { return bFuelExhausted; }

	/** Launches Heavy if it is hover-grounded. Returns true if the liftoff happened. */
	UFUNCTION(BlueprintCallable, Category = "Heavy|Liftoff")
	bool TryLiftoff();

	/** Whether the jump button is held (thrust engages in the air while this is true and fuel remains). */
	UFUNCTION(BlueprintCallable, Category = "Heavy|Thrust")
	void SetThrustHeld(bool bHeld) { bThrustHeld = bHeld; }

	/** Stops whatever Heavy is doing and starts over: hovering, standing still, full tank, nothing on cooldown (respawning). */
	UFUNCTION(BlueprintCallable, Category = "Heavy|Hover")
	void ResetMovement();

	UFUNCTION(BlueprintPure, Category = "Heavy|Thrust")
	bool IsThrusting() const { return bIsThrusting; }

	/** True from liftoff until the hover spring catches Heavy again. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Liftoff")
	bool IsInLiftoff() const { return bInLiftoff; }

	UFUNCTION(BlueprintPure, Category = "Heavy|Thrust")
	float GetFuel() const { return Fuel; }

	UFUNCTION(BlueprintPure, Category = "Heavy|Thrust")
	float GetFuelPercent() const { return MaxFuel > 0.f ? Fuel / MaxFuel : 0.f; }

	/** True while fuel is going up (ground or air rate). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Thrust")
	bool IsFuelRecharging() const { return bFuelRecharging; }

	/**
	 * Dash along WorldDirection (flattened). Zero direction = backward relative to FallbackForward.
	 * Returns false if on cooldown, already dashing, or air dashing isn't allowed right now.
	 */
	UFUNCTION(BlueprintCallable, Category = "Heavy|Dash")
	bool TryDash(FVector WorldDirection, FVector FallbackForward);

	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsDashing() const { return DashTimeRemaining > 0.f || IsBackstepTurning(); }

	/** World-space direction of the current / most recent dash (flat, normalised). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	FVector GetDashDirection() const { return DashDirection; }

	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool CanDash() const;

	/** Seconds until the dash is ready (0 = ready). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	float GetDashCooldownRemaining() const;

	/** True during the first DashInvulnerabilityTime of a dash. For the future health/damage system. */
	UFUNCTION(BlueprintPure, Category = "Heavy|Dash")
	bool IsDashInvulnerable() const;

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnDashStarted;

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnDashEnded;

	/** Hooks for VFX / audio / animation. */
	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnLiftoff;

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnHoverLanded;

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnThrustStarted;

	UPROPERTY(BlueprintAssignable, Category = "Heavy|Events")
	FHeavyMovementEvent OnThrustStopped;

	// --- UCharacterMovementComponent -------------------------------------------------------
	virtual float GetMaxSpeed() const override;
	virtual float GetMaxAcceleration() const override;
	virtual float GetMaxBrakingDeceleration() const override;
	virtual FRotator GetDeltaRotation(float DeltaTime) const override;
	virtual FRotator ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const override;
	virtual bool ShouldRemainVertical() const override;

protected:
	virtual void BeginPlay() override;
	virtual void SetDefaultMovementMode() override;
	virtual void PhysCustom(float DeltaTime, int32 Iterations) override;

	void PhysHover(float DeltaTime, int32 Iterations);

	/** Sweeps down for ground; fills HoverGroundDistance and returns true if hoverable ground is in reach. */
	bool TraceHoverGround(float& OutGroundZ);

	float GetCurrentMaxHoverSpeed() const;
	float GetCurrentHoverAcceleration() const { return IsSprintActive() ? SprintAcceleration : HoverAcceleration; }

	/** Starts and times the kick at the start of a run. */
	void UpdateSprintBurst(float DeltaTime);

	/** Starts, times and ends the run turn-around. */
	void UpdateRunTurn(float DeltaTime);
	void CancelRunTurn();
	bool IsRunTurnSkidding() const { return IsRunTurning() && RunTurnElapsed < RunTurnTime * RunTurnSkidPortion; }

	void SetThrusting(bool bNewThrusting);
	void UpdateFuel(float DeltaTime);
	void SpendFuel(float Amount);
	bool CanUseFuel() const { return Fuel > 0.f && !bFuelExhausted; }

	/** Remembers the run speed when Heavy leaves the ground (see bKeepSprintMomentumInAir). Call while still grounded. */
	void CaptureAirMomentum(float HorizontalSpeed);

	/** Seconds since the last dash started (huge if never dashed). */
	float GetTimeSinceDashStart() const;

	/** Starts the dash movement along DashDirection and broadcasts OnDashStarted. */
	void BeginDashLunge();

	/** True while a back-step (turn, lunge, or the rest of its animation) controls the facing. */
	bool IsBackstepFacing() const { return bLastDashWasBackstep && (IsDashing() || IsHoldingDashFacing()); }

private:
	bool bHoverGrounded = false;
	float HoverGroundDistance = -1.f;

	bool bWantsToSprint = false;
	bool bSprintBurstPending = false;
	bool bRunStartTurning = false;
	float SprintBurstRemaining = 0.f;

	float RunTurnElapsed = -1.f; // Negative = not turning.
	float RunTurnStartYaw = 0.f;
	float RunTurnDeltaYaw = 0.f;
	FVector RunTurnStartVelocity = FVector::ZeroVector;
	bool bThrustHeld = false;
	bool bIsThrusting = false;
	bool bInLiftoff = false;

	float Fuel = 100.f;
	float TimeSinceFuelUse = 0.f;
	bool bFuelRecharging = false;
	bool bFuelExhausted = false;
	bool bBurningFuel = false;
	bool bLiftoffFueled = false;
	bool bSprintNeedsRepress = false;
	float AirMomentumSpeed = 0.f;

	FVector DashDirection = FVector::ZeroVector;
	float DashTimeRemaining = 0.f;
	bool bDashRecovering = false;
	double LastDashStartTime = -1.0e9;
	int32 AirDashesUsed = 0;
	bool bFaceDash = false;
	bool bLastDashWasBackstep = false;

	TWeakObjectPtr<AActor> LockOnTarget;
	FVector LockOnFocusLocation = FVector::ZeroVector;
	FVector AimDirection = FVector::ZeroVector;
	double DashFacingEndTime = -1.0e9;
	double LockedRunStartTime = -1.0e9;

	FVector BackstepFaceDirection = FVector::ZeroVector;
	float BackstepTurnRemaining = 0.f;
	bool bBackstepHopping = false;
};
