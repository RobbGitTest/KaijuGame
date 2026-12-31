// KaijuGame

#include "HeavyAnimInstance.h"

#include "Animation/AnimSequenceBase.h"
#include "ChargedShotComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "HeavyAnimInstanceProxy.h"
#include "HeavyMovementComponent.h"
#include "MachineGunComponent.h"

void UHeavyAnimInstance::NativeInitializeAnimation()
{
	Super::NativeInitializeAnimation();

	OwnerCharacter = Cast<ACharacter>(TryGetPawnOwner());
	HeavyMovement = OwnerCharacter ? Cast<UHeavyMovementComponent>(OwnerCharacter->GetCharacterMovement()) : nullptr;
	MachineGun = OwnerCharacter ? OwnerCharacter->FindComponentByClass<UMachineGunComponent>() : nullptr;
	ChargedShot = OwnerCharacter ? OwnerCharacter->FindComponentByClass<UChargedShotComponent>() : nullptr;

	if (HeavyMovement)
	{
		HeavyMovement->OnLiftoff.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleLiftoff);
		HeavyMovement->OnDashStarted.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleDashStarted);
		HeavyMovement->OnHoverLanded.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleHoverLanded);
		HeavyMovement->OnRunKick.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleRunKick);
		HeavyMovement->OnRunTurnStarted.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleRunTurnStarted);
		HeavyMovement->OnRunTurnCancelled.AddUniqueDynamic(this, &UHeavyAnimInstance::HandleRunTurnCancelled);
	}
}

void UHeavyAnimInstance::NativeUpdateAnimation(float DeltaSeconds)
{
	Super::NativeUpdateAnimation(DeltaSeconds);

	if (!OwnerCharacter || !HeavyMovement)
	{
		// The editor preview has no pawn; also covers late possession.
		NativeInitializeAnimation();
		if (!OwnerCharacter || !HeavyMovement)
		{
			return;
		}
	}

	const FVector Velocity = OwnerCharacter->GetVelocity();
	GroundSpeed = Velocity.Size2D();
	VerticalSpeed = Velocity.Z;
	bIsMoving = GroundSpeed > IdleSpeedThreshold;
	bIsSprinting = HeavyMovement->IsSprinting();
	bIsDashing = HeavyMovement->IsDashing();
	bIsGrounded = HeavyMovement->IsHoverGrounded();
	bIsThrusting = HeavyMovement->IsThrusting();

	if (!bIsGrounded)
	{
		LastAirVerticalSpeed = VerticalSpeed;
	}

	// Map speed onto the blend space: 0..MaxHoverSpeed -> 0..1 (idle->walk), MaxHoverSpeed..SprintSpeed -> 1..2 (walk->run).
	const float WalkSpeed = FMath::Max(1.f, HeavyMovement->MaxHoverSpeed);
	const float RunSpeed = FMath::Max(WalkSpeed + 1.f, HeavyMovement->SprintSpeed);
	float TargetAlpha = 0.f;
	if (bIsMoving)
	{
		TargetAlpha = GroundSpeed <= WalkSpeed
			? GroundSpeed / WalkSpeed
			: 1.f + (GroundSpeed - WalkSpeed) / (RunSpeed - WalkSpeed);
	}
	TargetAlpha = FMath::Clamp(TargetAlpha, 0.f, MaxLocomotionAlpha);

	const bool bStartingRun = HeavyMovement->IsSprintActive() && TargetAlpha > LocomotionAlpha;
	const float LocomotionInterp = bStartingRun ? FMath::Max(LocomotionInterpSpeed, RunStartInterpSpeed) : LocomotionInterpSpeed;
	LocomotionAlpha = LocomotionInterpSpeed > 0.f
		? FMath::FInterpTo(LocomotionAlpha, TargetAlpha, DeltaSeconds, LocomotionInterp)
		: TargetAlpha;

	// Air axis: thrusting (or, optionally, rising) -> +1, otherwise in the air -> -1, grounded (or an air dash lunge) -> 0.
	float TargetAir = 0.f;
	if (!bIsGrounded && !(bIsDashing && bAirDashUsesGroundPose))
	{
		const bool bRisingPose = bRisingUsesThrustPose && VerticalSpeed > RisingSpeedThreshold;
		TargetAir = (bIsThrusting || bRisingPose) ? 1.f : -1.f;
	}

	AirAlpha = AirInterpSpeed > 0.f
		? FMath::FInterpTo(AirAlpha, TargetAir, DeltaSeconds, AirInterpSpeed)
		: TargetAir;

	// Lock-on strafe: velocity in Heavy's local frame, normalised like LocomotionAlpha.
	bIsLockedOn = HeavyMovement->IsLockedOn();
	const FVector LocalVel = OwnerCharacter->GetActorQuat().UnrotateVector(FVector(Velocity.X, Velocity.Y, 0.f));
	const float TargetStrafeX = FMath::Clamp(LocalVel.Y / WalkSpeed, -1.f, 1.f);
	float TargetStrafeY = LocalVel.X <= WalkSpeed
		? LocalVel.X / WalkSpeed
		: 1.f + (LocalVel.X - WalkSpeed) / (RunSpeed - WalkSpeed);
	TargetStrafeY = FMath::Clamp(TargetStrafeY, -1.f, FMath::Min(2.f, MaxLocomotionAlpha));
	if (StrafeInterpSpeed > 0.f)
	{
		StrafeX = FMath::FInterpTo(StrafeX, TargetStrafeX, DeltaSeconds, StrafeInterpSpeed);
		StrafeY = FMath::FInterpTo(StrafeY, TargetStrafeY, DeltaSeconds, StrafeInterpSpeed);
	}
	else
	{
		StrafeX = TargetStrafeX;
		StrafeY = TargetStrafeY;
	}

	// Running while locked on faces the input, so it uses the normal run instead of the strafe set.
	// Firing without a lock-on faces the aim and strafes too.
	const bool bStrafing = (bIsLockedOn && !HeavyMovement->IsLockedRunning()) || HeavyMovement->IsFacingAim();
	const float TargetLockOnAlpha = bStrafing ? 1.f : 0.f;
	LockOnAlpha = LockOnBlendSpeed > 0.f
		? FMath::FInterpTo(LockOnAlpha, TargetLockOnAlpha, DeltaSeconds, LockOnBlendSpeed)
		: TargetLockOnAlpha;
	StrafeAlpha = LockOnAlpha * (1.f - FMath::Clamp(FMath::Abs(AirAlpha), 0.f, 1.f));

	UpdateSteerLean(DeltaSeconds);
	UpdateArmAim(DeltaSeconds);
}

FAnimInstanceProxy* UHeavyAnimInstance::CreateAnimInstanceProxy()
{
	return new FHeavyAnimInstanceProxy(this);
}

void UHeavyAnimInstance::UpdateArmAim(float DeltaSeconds)
{
	FHeavyAnimInstanceProxy& Proxy = GetProxyOnGameThread<FHeavyAnimInstanceProxy>();
	Proxy.LeftArm.UpperArmBone = UpperArmBone;
	Proxy.LeftArm.ForearmBone = ForearmBone;
	Proxy.RightArm.UpperArmBone = RightUpperArmBone;
	Proxy.RightArm.ForearmBone = RightForearmBone;
	if (MachineGun)
	{
		UpdateArm(LeftArm, Proxy.LeftArm, MachineGun->GetMuzzleBones(), MachineGun->IsAiming(), MachineGun->GetCurrentAimPoint(),
			MachineGun->GetShotCount(), ArmRecoilDistance, ArmRecoilTime, -ArmMaxYawOut, ArmMaxYawAcross, DeltaSeconds);
	}
	if (ChargedShot)
	{
		UpdateArm(RightArm, Proxy.RightArm, ChargedShot->GetMuzzleBones(), ChargedShot->IsAiming(), ChargedShot->GetCurrentAimPoint(),
			ChargedShot->GetShotCount(), ChargedRecoilDistance, ChargedRecoilTime, -ArmMaxYawAcross, ArmMaxYawOut, DeltaSeconds);
	}
}

void UHeavyAnimInstance::UpdateArm(FArmState& Arm, FHeavyArmPose& Pose, const TArray<FName>& HandBones, bool bWeaponAiming,
	const FVector& AimPoint, int32 ShotCount, float RecoilDistance, float RecoilTime, float MinYaw, float MaxYaw, float DeltaSeconds) const
{
	const bool bAim = bEnableArmAim && bWeaponAiming;
	if (bAim)
	{
		// From the shoulder to the aim point, kept within the arm's reach. The shots themselves always go to the aim point.
		const FVector Shoulder = GetSkelMeshComponent()->GetBoneLocation(Pose.UpperArmBone);
		const FVector Local = OwnerCharacter->GetActorQuat().UnrotateVector(AimPoint - Shoulder);
		FRotator Reach = Local.Rotation();
		Reach.Yaw = FMath::Clamp(Reach.Yaw, MinYaw, MaxYaw);
		Reach.Pitch = FMath::Clamp(Reach.Pitch, -ArmMaxPitch, ArmMaxPitch);
		const FVector Target = OwnerCharacter->GetActorQuat().RotateVector(Reach.Vector());

		const bool bSnap = Arm.Raise <= 0.f || ArmAimInterpSpeed <= 0.f;
		Arm.Direction = bSnap ? Target
			: FMath::VInterpTo(Arm.Direction, Target, DeltaSeconds, ArmAimInterpSpeed).GetSafeNormal(UE_SMALL_NUMBER, Target);
	}
	Arm.Raise = FMath::FInterpConstantTo(Arm.Raise, bAim ? 1.f : 0.f, DeltaSeconds, 1.f / FMath::Max(bAim ? ArmRaiseTime : ArmLowerTime, 0.01f));

	Arm.Recoil = FMath::Max(Arm.Recoil - DeltaSeconds / FMath::Max(RecoilTime, 0.01f), 0.f);
	if (ShotCount != Arm.LastShotCount)
	{
		Arm.LastShotCount = ShotCount;
		Arm.Recoil = 1.f;
	}

	Pose.Weight = FMath::SmoothStep(0.f, 1.f, Arm.Raise);
	Pose.Direction = Arm.Direction;
	Pose.Recoil = Arm.Recoil * RecoilDistance;
	if (Pose.HandBones != HandBones)
	{
		Pose.HandBones = HandBones;
	}
}

void UHeavyAnimInstance::UpdateSteerLean(float DeltaSeconds)
{
	// Steering direction = movement input (camera-relative acceleration), compared with where Heavy faces.
	// Heavy turns toward input at a limited rate, so during a turn the chest and head lead the body.
	const FVector InputAccel = HeavyMovement->GetCurrentAcceleration();
	const float InputStrength = FMath::Clamp(InputAccel.Size2D() / FMath::Max(1.f, HeavyMovement->GetMaxAcceleration()), 0.f, 1.f);

	// Locked on (and not mid locked-dash or running): the head and chest lead toward the target instead of the input,
	// since input only strafes.
	const bool bTrackTarget = bIsLockedOn && !HeavyMovement->IsHoldingDashFacing() && !HeavyMovement->IsLockedRunning()
		&& HeavyMovement->GetLockOnTarget();
	const bool bFacingAim = HeavyMovement->IsFacingAim(); // Same idea for firing without a lock-on.
	FVector LookDir = FVector::ZeroVector;
	if (bTrackTarget)
	{
		LookDir = (HeavyMovement->GetLockOnTarget()->GetActorLocation() - OwnerCharacter->GetActorLocation()).GetSafeNormal2D();
	}
	else if (bFacingAim)
	{
		LookDir = HeavyMovement->GetAimDirection();
	}
	else if (InputStrength > KINDA_SMALL_NUMBER)
	{
		LookDir = InputAccel.GetSafeNormal2D();
	}

	float TargetSteer = 0.f;
	if (!LookDir.IsNearlyZero())
	{
		const FVector Local = OwnerCharacter->GetActorQuat().UnrotateVector(LookDir);
		TargetSteer = FMath::RadiansToDegrees(FMath::Atan2(Local.Y, Local.X));
	}
	SteerAngle = TargetSteer;

	FRotator TargetSpine = FRotator::ZeroRotator;
	FRotator TargetHead = FRotator::ZeroRotator;

	// The back-step is a full flip: a chest/head twist on top of it would point the wrong way while upside down.
	const bool bFlipping = HeavyMovement->WasLastDashBackstep() && IsPlayingDashAnim();
	// The run turn-around clip has its own twist and lean.
	if (bEnableSteerLean && !bFlipping && !HeavyMovement->IsRunTurning())
	{
		// Beyond 90 degrees (steering backwards) twisting further looks broken; cap the look-ahead there.
		const float Steer = FMath::Clamp(TargetSteer, -90.f, 90.f);
		const float SpeedFactor = FMath::Clamp(LocomotionAlpha / FMath::Max(MaxLocomotionAlpha, 0.01f), 0.f, 1.f);

		TargetSpine.Yaw = FMath::Clamp(Steer * SpineYawShare, -MaxSpineYaw, MaxSpineYaw);
		TargetHead.Yaw = FMath::Clamp(Steer * HeadYawShare, -MaxHeadYaw, MaxHeadYaw);

		// Forward lean (negative pitch = nose down): grows with speed, more while thrusting with input.
		float ForwardLean = RunForwardLean * SpeedFactor;
		if (bIsThrusting)
		{
			ForwardLean += ThrustForwardLean * InputStrength;
		}
		TargetSpine.Pitch = -ForwardLean * (bInvertSteerPitch ? -1.f : 1.f);
		TargetHead.Pitch = -TargetSpine.Pitch * HeadLevelling;

		// Bank into the turn: steering right drops the right shoulder. Not while strafing (no turn to bank into).
		if (!bTrackTarget && !bFacingAim)
		{
			TargetSpine.Roll = (Steer / 90.f) * MaxSpineBank * SpeedFactor * (bInvertSteerBank ? -1.f : 1.f);
		}
	}

	if (SteerLeanInterpSpeed > 0.f)
	{
		SpineLeanActor = FMath::RInterpTo(SpineLeanActor, TargetSpine, DeltaSeconds, SteerLeanInterpSpeed);
		HeadLeanActor = FMath::RInterpTo(HeadLeanActor, TargetHead, DeltaSeconds, SteerLeanInterpSpeed);
	}
	else
	{
		SpineLeanActor = TargetSpine;
		HeadLeanActor = TargetHead;
	}

	// The lean is authored in actor space (X forward, Y right, Z up). The mesh is rotated relative to the actor
	// (e.g. yaw -90 for a +Y-facing mesh), so convert into the mesh's component space for the Modify Bone nodes.
	const USkeletalMeshComponent* Mesh = GetSkelMeshComponent();
	const FQuat MeshRel = Mesh ? Mesh->GetRelativeRotation().Quaternion() : FQuat::Identity;
	const FQuat MeshRelInv = MeshRel.Inverse();
	SpineBoneRotation = (MeshRelInv * SpineLeanActor.Quaternion() * MeshRel).Rotator();
	HeadBoneRotation = (MeshRelInv * HeadLeanActor.Quaternion() * MeshRel).Rotator();
}

UAnimMontage* UHeavyAnimInstance::PlayOneShot(UAnimSequenceBase* Anim, float PlayRate)
{
	return Anim ? PlaySlotAnimationAsDynamicMontage(Anim, OneShotSlotName, OneShotBlendIn, OneShotBlendOut, PlayRate) : nullptr;
}

void UHeavyAnimInstance::HandleLiftoff()
{
	JumpMontage = PlayOneShot(JumpAnim, JumpAnimPlayRate);
}

bool UHeavyAnimInstance::IsPlayingJumpAnim() const
{
	// Montage_IsPlaying is false once the montage is blending out or was interrupted (dash / landing).
	return JumpMontage.IsValid() && Montage_IsPlaying(JumpMontage.Get());
}

bool UHeavyAnimInstance::IsPlayingDashAnim() const
{
	return DashMontage.IsValid() && Montage_IsPlaying(DashMontage.Get());
}

void UHeavyAnimInstance::HandleDashStarted()
{
	if (!OwnerCharacter || !HeavyMovement)
	{
		return;
	}
	if (HeavyMovement->WasLastDashBackstep() && BackwardDashAnim)
	{
		// Keep the facing until the flip (minus its blend-out) is done, so held input can't spin Heavy mid-air.
		const float Rate = FMath::Max(BackwardDashAnimPlayRate, 0.05f);
		HeavyMovement->HoldDashFacing(FMath::Max(0.f, BackwardDashAnim->GetPlayLength() / Rate - OneShotBlendOut));
		DashMontage = PlayOneShot(BackwardDashAnim, BackwardDashAnimPlayRate);
		return;
	}

	// Locked on with input: Heavy snaps to face the dash direction, so the forward dash always fits. Keep facing it
	// until the clip (minus its blend-out) is done, then the movement component turns Heavy back to the target.
	if (HeavyMovement->IsLockedOn() && !HeavyMovement->WasLastDashBackstep())
	{
		if (ForwardDashAnim)
		{
			const float Rate = FMath::Max(ForwardDashAnimPlayRate, 0.05f);
			HeavyMovement->HoldDashFacing(FMath::Max(0.f, ForwardDashAnim->GetPlayLength() / Rate - OneShotBlendOut));
			DashMontage = PlayOneShot(ForwardDashAnim, ForwardDashAnimPlayRate);
		}
		return;
	}

	const FVector Facing = OwnerCharacter->GetActorForwardVector().GetSafeNormal2D();
	if (HeavyMovement->IsFacingDash() // Turning into it right now.
		|| FVector::DotProduct(Facing, HeavyMovement->GetDashDirection()) >= ForwardDashMinDot)
	{
		DashMontage = PlayOneShot(ForwardDashAnim, ForwardDashAnimPlayRate);
	}
	else
	{
		// Dash that doesn't match Heavy's facing: no clip. Cut any jump/landing one-shot so the run pose shows.
		StopSlotAnimation(OneShotBlendOut, OneShotSlotName);
	}
}

void UHeavyAnimInstance::HandleRunTurnStarted()
{
	if (RunTurnAnim && HeavyMovement)
	{
		const float Rate = RunTurnAnim->GetPlayLength() / FMath::Max(HeavyMovement->RunTurnTime, 0.1f);
		RunTurnMontage = PlaySlotAnimationAsDynamicMontage(RunTurnAnim, OneShotSlotName, RunTurnBlendTime, RunTurnBlendTime, Rate);
	}
}

void UHeavyAnimInstance::HandleRunTurnCancelled()
{
	if (RunTurnMontage.IsValid() && Montage_IsPlaying(RunTurnMontage.Get()))
	{
		StopSlotAnimation(OneShotBlendIn, OneShotSlotName);
	}
}

void UHeavyAnimInstance::HandleRunKick()
{
	if (bRunCutsForwardDashAnim && HeavyMovement && !HeavyMovement->WasLastDashBackstep() && IsPlayingDashAnim())
	{
		StopSlotAnimation(OneShotBlendOut, OneShotSlotName);
	}
}

void UHeavyAnimInstance::HandleHoverLanded()
{
	// Don't cut a dash clip short (the back-step hop lands mid-flip).
	if (-LastAirVerticalSpeed >= MinLandingImpactSpeed && !IsPlayingDashAnim())
	{
		PlayOneShot(LandingAnim, LandingAnimPlayRate);
	}
	LastAirVerticalSpeed = 0.f;
}
