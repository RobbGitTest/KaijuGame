// KaijuGame

#include "HeavyAnimInstanceProxy.h"

#include "BonePose.h"

namespace
{
	FCompactPoseBoneIndex FindBone(const FBoneContainer& Bones, FName Name)
	{
		const int32 MeshIndex = Bones.GetPoseBoneIndexForBoneName(Name);
		return MeshIndex == INDEX_NONE ? FCompactPoseBoneIndex(INDEX_NONE) : Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(MeshIndex));
	}
}

bool FHeavyAnimInstanceProxy::Evaluate_WithRoot(FPoseContext& Output, FAnimNode_Base* InRootNode)
{
	EvaluateAnimationNode_WithRoot(Output, InRootNode);
	for (const FHeavyArmPose* Arm : { &LeftArm, &RightArm })
	{
		if (Arm->Weight > UE_KINDA_SMALL_NUMBER)
		{
			AimArm(Output.Pose, *Arm);
		}
	}
	return true;
}

void FHeavyAnimInstanceProxy::AimArm(FCompactPose& Pose, const FHeavyArmPose& Arm) const
{
	const FBoneContainer& Bones = Pose.GetBoneContainer();
	const FCompactPoseBoneIndex UpperArm = FindBone(Bones, Arm.UpperArmBone);
	const FCompactPoseBoneIndex Forearm = FindBone(Bones, Arm.ForearmBone);
	if (!UpperArm.IsValid() || !Forearm.IsValid() || Pose.GetParentBoneIndex(Forearm) != UpperArm)
	{
		return; // Missing at this LOD, or a different skeleton.
	}
	const FCompactPoseBoneIndex ArmParent = Pose.GetParentBoneIndex(UpperArm);
	if (!ArmParent.IsValid())
	{
		return;
	}

	FCSPose<FCompactPose> ComponentPose;
	ComponentPose.InitPose(Pose);
	const FTransform ParentCS = ComponentPose.GetComponentSpaceTransform(ArmParent);
	const FTransform UpperCS = ComponentPose.GetComponentSpaceTransform(UpperArm);
	const FTransform ForearmCS = ComponentPose.GetComponentSpaceTransform(Forearm);

	FVector Hand = FVector::ZeroVector;
	int32 HandCount = 0;
	for (const FName Name : Arm.HandBones)
	{
		const FCompactPoseBoneIndex Bone = FindBone(Bones, Name);
		if (Bone.IsValid())
		{
			Hand += ComponentPose.GetComponentSpaceTransform(Bone).GetLocation();
			++HandCount;
		}
	}

	const FVector Aim = GetComponentTransform().InverseTransformVectorNoScale(Arm.Direction).GetSafeNormal();
	const FVector UpperDir = (ForearmCS.GetLocation() - UpperCS.GetLocation()).GetSafeNormal();
	if (HandCount == 0 || Aim.IsNearlyZero() || UpperDir.IsNearlyZero())
	{
		return;
	}
	const FVector ForearmDir = (Hand / HandCount - ForearmCS.GetLocation()).GetSafeNormal();

	// Swing the upper arm onto the aim, then the forearm (which has moved along with it).
	const FQuat UpperSwing = FQuat::FindBetweenNormals(UpperDir, Aim);
	const FQuat UpperTarget = UpperSwing * UpperCS.GetRotation();
	const FQuat ForearmSwing = FQuat::FindBetweenNormals(UpperSwing.RotateVector(ForearmDir), Aim);
	const FQuat ForearmTarget = ForearmSwing * UpperSwing * ForearmCS.GetRotation();

	// Blend in each bone's local space, so the arm moves in an arc and never changes length.
	FTransform& UpperLocal = Pose[UpperArm];
	FTransform& ForearmLocal = Pose[Forearm];
	UpperLocal.SetRotation(FQuat::Slerp(UpperLocal.GetRotation(), ParentCS.GetRotation().Inverse() * UpperTarget, Arm.Weight).GetNormalized());
	ForearmLocal.SetRotation(FQuat::Slerp(ForearmLocal.GetRotation(), UpperTarget.Inverse() * ForearmTarget, Arm.Weight).GetNormalized());
	UpperLocal.AddToTranslation(ParentCS.InverseTransformVector(-Aim * Arm.Recoil * Arm.Weight));
}
