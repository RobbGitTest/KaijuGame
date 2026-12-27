// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstanceProxy.h"
#include "HeavyAnimInstanceProxy.generated.h"

/**
 * Runs ABP_Heavy as usual, then straightens the left arm toward the machine gun's aim on top of the finished pose.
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

	/** 0 = animated pose, 1 = arm fully on the aim direction. */
	float ArmAimWeight = 0.f;

	/** World-space direction the arm points in. */
	FVector ArmAimDirection = FVector::ForwardVector;

	/** How far the arm is pushed back along the aim (cm). */
	float ArmRecoil = 0.f;

	FName UpperArmBone;
	FName ForearmBone;

	/** The forearm points at the middle point between these. */
	TArray<FName> HandBones;

private:
	void AimArm(FCompactPose& Pose) const;
};
