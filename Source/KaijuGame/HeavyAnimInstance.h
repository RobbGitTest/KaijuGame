// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "HeavyAnimInstance.generated.h"

class ACharacter;
class UAnimSequenceBase;
class UHeavyMovementComponent;
class UChargedShotComponent;
class UMachineGunComponent;
struct FHeavyArmPose;

/**
 * C++ base for Heavy's Animation Blueprint (ABP_Heavy).
 *
 * Reads UHeavyMovementComponent each frame and exposes simple values for the AnimGraph.
 * Drives the 2D blend space BS_Heavy_Movement:
 *  - X = LocomotionAlpha: 0 idle, 1 walk at normal top speed, 2 run at sprint speed. Normalised against the
 *    movement component's speeds, so retuning MaxHoverSpeed / SprintSpeed never requires editing the blend space.
 *  - Y = AirAlpha: -1 falling, 0 grounded, +1 thrusting / rising.
 *
 * One-shots (jump, forward dash, landing impact) are played from C++ as dynamic montages on OneShotSlotName,
 * so the AnimGraph only needs a Slot node after the blend space - no montage assets.
 *
 * Steering lean: SpineBoneRotation / HeadBoneRotation turn the chest and head toward the direction Heavy is
 * steering (the head leads), lean the chest forward with speed and thrust, and bank into turns. Both are already
 * converted to component space: use them on Transform (Modify) Bone nodes set to
 * Rotation Mode = Add to Existing, Rotation Space = Component Space.
 */
UCLASS(Transient, Blueprintable)
class KAIJUGAME_API UHeavyAnimInstance : public UAnimInstance
{
	GENERATED_BODY()

public:
	// --- Tuning: blend space ---------------------------------------------------------------

	/** How quickly LocomotionAlpha follows the real speed (higher = snappier transitions). 0 = no smoothing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (ClampMin = "0"))
	float LocomotionInterpSpeed = 8.f;

	/** Used instead of LocomotionInterpSpeed while speeding up into a run, so the run pose snaps in with the burst. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (ClampMin = "0"))
	float RunStartInterpSpeed = 25.f;

	/** Below this horizontal speed (cm/s) Heavy counts as standing still. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (ClampMin = "0", Units = "cm/s"))
	float IdleSpeedThreshold = 20.f;

	/** Cap for LocomotionAlpha. 2 = full run; the dash and liftoff boosts can exceed sprint speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (ClampMin = "0"))
	float MaxLocomotionAlpha = 2.f;

	/** How quickly AirAlpha moves between ground (0), thrust/rise (+1) and fall (-1). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (ClampMin = "0"))
	float AirInterpSpeed = 6.f;

	/**
	 * If true, rising without thrust (e.g. still carrying the jump's momentum after Heavy_Jump ends) shows the
	 * thrust pose. If false, only real thrust shows the thrust pose and everything else in the air is the fall pose.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim")
	bool bRisingUsesThrustPose = false;

	/** With bRisingUsesThrustPose, Heavy shows the thrust pose while rising faster than this (cm/s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim", meta = (Units = "cm/s", EditCondition = "bRisingUsesThrustPose"))
	float RisingSpeedThreshold = 100.f;

	/** If true, an air dash shows the ground row (run pose) instead of the air poses. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim")
	bool bAirDashUsesGroundPose = true;

	// --- Tuning: lock-on strafe ------------------------------------------------------------

	/** How quickly the graph blends between free locomotion and the strafe blend space when locking / unlocking. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|LockOn", meta = (ClampMin = "0"))
	float LockOnBlendSpeed = 6.f;

	/** How quickly StrafeX / StrafeY follow the real local velocity. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|LockOn", meta = (ClampMin = "0"))
	float StrafeInterpSpeed = 8.f;

	// --- Tuning: one-shots -----------------------------------------------------------------

	/** Slot the one-shots play on. ABP_Heavy's AnimGraph needs a Slot node with this name. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	FName OneShotSlotName = TEXT("DefaultSlot");

	/** Played on liftoff (jump). Empty = none. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	TObjectPtr<UAnimSequenceBase> JumpAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0.05"))
	float JumpAnimPlayRate = 1.f;

	/** Played when a dash points roughly where Heavy faces. Other directions wait for lock-on dash anims. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	TObjectPtr<UAnimSequenceBase> ForwardDashAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0.05"))
	float ForwardDashAnimPlayRate = 1.f;

	/** Dash counts as "forward" when the cosine between dash direction and facing is at least this (0.5 = within 60 deg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "-1", ClampMax = "1"))
	float ForwardDashMinDot = 0.5f;

	/** When a run with a burst or sharp turn follows a forward dash, blend its clip out into the run instead of playing it to the end. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	bool bRunCutsForwardDashAnim = true;

	/** Played on a back-step (Heavy jumps backward, facing the camera's view direction or the lock-on target). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	TObjectPtr<UAnimSequenceBase> BackwardDashAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0.05"))
	float BackwardDashAnimPlayRate = 1.f;

	/** Played when Heavy reverses direction while running. Its speed is matched to the movement component's RunTurnTime. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	TObjectPtr<UAnimSequenceBase> RunTurnAnim;

	/** Blend in and out of the turn-around (s). Short: the clip is quick, and starts and ends in the run pose. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0", Units = "s"))
	float RunTurnBlendTime = 0.06f;

	/** Played when the hover catches Heavy after a fall. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots")
	TObjectPtr<UAnimSequenceBase> LandingAnim;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0.05"))
	float LandingAnimPlayRate = 1.f;

	/** Landing impact only plays if Heavy was falling at least this fast (cm/s), so small drops stay smooth. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0", Units = "cm/s"))
	float MinLandingImpactSpeed = 400.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0"))
	float OneShotBlendIn = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|OneShots", meta = (ClampMin = "0"))
	float OneShotBlendOut = 0.2f;

	// --- Tuning: steering lean (chest + head) ----------------------------------------------

	/** Share of the steering angle the chest turns (0.3 = turns 30% of the way toward the steering direction). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float SpineYawShare = 0.3f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxSpineYaw = 20.f;

	/** Share of the steering angle the head turns (on top of the chest). The head leads the turn. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadYawShare = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float MaxHeadYaw = 35.f;

	/** Chest forward lean at full run (scales with LocomotionAlpha). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float RunForwardLean = 8.f;

	/** Extra chest forward lean while thrusting with steering input. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float ThrustForwardLean = 10.f;

	/** Chest bank into a turn, at a 90 degree steering angle and full speed. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float MaxSpineBank = 8.f;

	/** How much of the chest's forward lean the head undoes, to keep the gaze level (0 = none, 1 = fully level). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0", ClampMax = "1"))
	float HeadLevelling = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean", meta = (ClampMin = "0"))
	float SteerLeanInterpSpeed = 6.f;

	/** Flip if the chest leans backward instead of forward. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean")
	bool bInvertSteerPitch = false;

	/** Flip if the chest banks out of turns instead of into them. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean")
	bool bInvertSteerBank = false;

	/** Master switch for the steering lean. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|Lean")
	bool bEnableSteerLean = true;

	// --- Tuning: arm aim ---------------------------------------------------------------------
	// While the machine gun (left arm) or charged shot (right arm) aims, that arm straightens toward the aim on top of the finished pose
	// (FHeavyAnimInstanceProxy). It needs no AnimGraph nodes.

	/** Master switch for the arm aim. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim")
	bool bEnableArmAim = true;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim")
	FName UpperArmBone = TEXT("LeftArm_Jnt");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim")
	FName ForearmBone = TEXT("LeftElbow_Jnt");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim")
	FName RightUpperArmBone = TEXT("RightArm_Jnt");

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim")
	FName RightForearmBone = TEXT("RightElbow_Jnt");

	/** Time for the arm to rise into the aim / drop back (s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0.01", Units = "s"))
	float ArmRaiseTime = 0.1f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0.01", Units = "s"))
	float ArmLowerTime = 0.3f;

	/** How quickly the raised arm follows the aim. 0 = instantly. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0"))
	float ArmAimInterpSpeed = 25.f;

	/** How far the arm can reach from Heavy's facing: outward, across the body, up and down (deg). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float ArmMaxYawOut = 100.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float ArmMaxYawAcross = 40.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0", ClampMax = "90", Units = "deg"))
	float ArmMaxPitch = 75.f;

	/** The left arm kicks back this far on every machine gun shot (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0", Units = "cm"))
	float ArmRecoilDistance = 4.f;

	/** Time for the arm to recover from one kick (s). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0.01", Units = "s"))
	float ArmRecoilTime = 0.05f;

	/** The same for the right arm and the charged shot. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0", Units = "cm"))
	float ChargedRecoilDistance = 18.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Heavy|Anim|ArmAim", meta = (ClampMin = "0.01", Units = "s"))
	float ChargedRecoilTime = 0.25f;

	// --- Values for the AnimGraph ----------------------------------------------------------

	/** Blend space X: 0 idle, 1 walk, 2 run. Smoothed. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float LocomotionAlpha = 0.f;

	/** Blend space Y: -1 falling, 0 on the ground, +1 thrusting / rising. Smoothed. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float AirAlpha = 0.f;

	/** Strafe blend space X: sideways speed, -1 full strafe left .. +1 full strafe right (normal top speed). */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float StrafeX = 0.f;

	/** Strafe blend space Y: -1 walking backwards, 0 idle, 1 walk forward, 2 run forward. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float StrafeY = 0.f;

	/**
	 * Blend weight for the strafe blend space (Blend node alpha: 0 = BS_Heavy_Movement, 1 = BS_Heavy_Strafe).
	 * Rises when locked on or facing the free aim; fades out while airborne (air poses) and while running locked on (normal run).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float StrafeAlpha = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsLockedOn = false;

	/** Chest (Spine2_Jnt) rotation, component space, for Transform (Modify) Bone "Add to Existing". */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	FRotator SpineBoneRotation = FRotator::ZeroRotator;

	/** Head (Neck_Jnt) rotation, component space, for Transform (Modify) Bone "Add to Existing". */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	FRotator HeadBoneRotation = FRotator::ZeroRotator;

	/** Signed angle (deg) from Heavy's facing to the steering input. + = right. 0 without input. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float SteerAngle = 0.f;

	/** Horizontal speed (cm/s). */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float GroundSpeed = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	float VerticalSpeed = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsMoving = false;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsSprinting = false;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsDashing = false;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsGrounded = true;

	UPROPERTY(BlueprintReadOnly, Category = "Heavy|Anim")
	bool bIsThrusting = false;

	/** True while the jump one-shot is playing (not counting its blend-out). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Anim")
	bool IsPlayingJumpAnim() const;

	/** True while a forward or backward dash one-shot is playing (not counting its blend-out). */
	UFUNCTION(BlueprintPure, Category = "Heavy|Anim")
	bool IsPlayingDashAnim() const;

protected:
	virtual void NativeInitializeAnimation() override;
	virtual void NativeUpdateAnimation(float DeltaSeconds) override;
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;

	UFUNCTION()
	void HandleLiftoff();

	UFUNCTION()
	void HandleDashStarted();

	UFUNCTION()
	void HandleHoverLanded();

	UFUNCTION()
	void HandleRunKick();

	UFUNCTION()
	void HandleRunTurnStarted();

	UFUNCTION()
	void HandleRunTurnCancelled();

private:
	void UpdateSteerLean(float DeltaSeconds);
	void UpdateArmAim(float DeltaSeconds);

	struct FArmState
	{
		/** 0..1, linear; eased before use. */
		float Raise = 0.f;
		FVector Direction = FVector::ForwardVector;
		/** 1 right after a shot, down to 0. */
		float Recoil = 0.f;
		int32 LastShotCount = 0;
	};

	/** Yaw limits are relative to Heavy's facing, positive = right. */
	void UpdateArm(FArmState& Arm, FHeavyArmPose& Pose, const TArray<FName>& HandBones, bool bWeaponAiming, const FVector& AimPoint,
		int32 ShotCount, float RecoilDistance, float RecoilTime, float MinYaw, float MaxYaw, float DeltaSeconds) const;
	UAnimMontage* PlayOneShot(UAnimSequenceBase* Anim, float PlayRate);

	/** Dynamic montage created for the current/last jump. */
	TWeakObjectPtr<UAnimMontage> JumpMontage;

	/** Dynamic montage created for the current/last run turn-around. */
	TWeakObjectPtr<UAnimMontage> RunTurnMontage;

	/** Dynamic montage created for the current/last dash. */
	TWeakObjectPtr<UAnimMontage> DashMontage;

	UPROPERTY(Transient)
	TObjectPtr<ACharacter> OwnerCharacter;

	UPROPERTY(Transient)
	TObjectPtr<UHeavyMovementComponent> HeavyMovement;

	UPROPERTY(Transient)
	TObjectPtr<UMachineGunComponent> MachineGun;

	UPROPERTY(Transient)
	TObjectPtr<UChargedShotComponent> ChargedShot;

	FArmState LeftArm;
	FArmState RightArm;

	/** Actor-space lean (pitch/yaw/roll), smoothed, before conversion to component space. */
	FRotator SpineLeanActor = FRotator::ZeroRotator;
	FRotator HeadLeanActor = FRotator::ZeroRotator;

	/** Vertical speed from the previous update, used to judge landing impact. */
	float LastAirVerticalSpeed = 0.f;

	/** Smoothed 0..1 lock-on weight (before the airborne fade). */
	float LockOnAlpha = 0.f;
};
