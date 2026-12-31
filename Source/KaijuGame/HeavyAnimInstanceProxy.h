// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "HeavyAnimInstanceProxy.generated.h"

/** One arm pointed at a weapon's aim. */
struct FHeavyArmPose
{
	/** 0 = animated pose, 1 = arm fully on the aim direction. */
	float Weight = 0.f;

	/** World-space direction the arm points in. */
	FVector Direction = FVector::ForwardVector;

	/** How far the arm is pushed back along the aim (cm). */
	float Recoil = 0.f;

	FName UpperArmBone;
	FName ForearmBone;

	/** The forearm points at the middle point between these. */
	TArray<FName> HandBones;
};

/**
 * Runs ABP_Heavy as usual, then straightens each arm whose weapon is aiming toward that aim, on top of the finished pose.
 * Done here instead of with AnimGraph nodes because the correction needs the arm's final direction for this frame.
 * UHeavyAnimInstance fills in the values on the game thread.
 */
USTRUCT()
struct FHeavyAnimInstanceProxy : public FAnimInstanceProxy
{
	GENERATED_BODY()

	FHeavyAnimInstanceProxy() = default;
	explicit FHeavyAnimInstanceProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

	virtual bool Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode) override;

	FHeavyArmPose LeftArm;
	FHeavyArmPose RightArm;

private:
	void AimArm(FCompactPose& Pose, const FHeavyArmPose& Arm) const;
};
