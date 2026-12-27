// KaijuGame

#include "HeavyWreck.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodyInstance.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	const FName GlowParameter = TEXT("EmissionIntensity");
	const FName TorsoBones[] = { TEXT("Hip_Jnt"), TEXT("Spine1_Jnt"), TEXT("Spine2_Jnt") };
	const FName LegBones[][2] = { { TEXT("LeftLeg_Jnt"), TEXT("LeftToe_Jnt") }, { TEXT("RightLeg_Jnt"), TEXT("RightToe_Jnt") } };
	const FName WingBones[] = { TEXT("LeftWing1_Jnt"), TEXT("RightWing1_Jnt") };
	const FName HipBone = TEXT("Hip_Jnt");
	const FName UpperBodyBones[] = { TEXT("Spine2_Jnt"), TEXT("Neck_Jnt1"), TEXT("LeftArm_Jnt"), TEXT("RightArm_Jnt") };

	struct FWreckPoseProxy : public FAnimInstanceProxy
	{
		explicit FWreckPoseProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}

		virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
		{
			FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
			Pose = CastChecked<UHeavyWreckPose>(Instance)->Pose;
		}

		virtual bool Evaluate(FPoseContext& Output) override
		{
			Output.ResetToRefPose();
			const FBoneContainer& Bones = Output.Pose.GetBoneContainer();
			for (const FCompactPoseBoneIndex Bone : Output.Pose.ForEachBoneIndex())
			{
				const int32 MeshBone = Bones.MakeMeshPoseIndex(Bone).GetInt();
				if (Pose.IsValidIndex(MeshBone))
				{
					Output.Pose[Bone] = Pose[MeshBone];
				}
			}
			return true;
		}

		TArray<FTransform> Pose;
	};
}

FAnimInstanceProxy* UHeavyWreckPose::CreateAnimInstanceProxy()
{
	return new FWreckPoseProxy(this);
}

AHeavyWreck::AHeavyWreck()
{
	PrimaryActorTick.bCanEverTick = true;
	Tags.Add(TEXT("Wreck"));

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Body = CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(RootComponent);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision); // Fights go on over it.

	Ragdoll = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Ragdoll"));
	Ragdoll->SetupAttachment(RootComponent);
	Ragdoll->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
	Ragdoll->SetCollisionObjectType(ECC_PhysicsBody);
	Ragdoll->SetCollisionResponseToAllChannels(ECR_Ignore); // Never in the way of the fight.
	Ragdoll->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	Ragdoll->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
	Ragdoll->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Ragdoll->SetHiddenInGame(true);
	LooseBones = { WingBones[0], WingBones[1] };

	static ConstructorHelpers::FObjectFinder<UAnimSequence> Limp(
		TEXT("/Game/_Dev/Characters/Character_Mech/Animations/Heavy_FallToLandingImpact.Heavy_FallToLandingImpact"));
	CollapseAnimation = Limp.Object;
}

void AHeavyWreck::InitFromBody(USkeletalMeshComponent* Source, const FVector& InVelocity, const FVector& HitDirection)
{
	if (!Source || !Source->GetSkeletalMeshAsset())
	{
		return;
	}
	Body->SetSkinnedAssetAndUpdate(Source->GetSkeletalMeshAsset());
	for (int32 i = 0; i < Source->GetNumMaterials(); ++i)
	{
		Body->SetMaterial(i, Source->GetMaterial(i));
		float Glow = 0.f;
		if (Source->GetMaterial(i) && Source->GetMaterial(i)->GetScalarParameterValue(GlowParameter, Glow))
		{
			Materials.Add(Body->CreateDynamicMaterialInstance(i));
			LivingGlow.Add(Glow);
		}
	}
	Body->SetWorldTransform(Source->GetComponentTransform());
	UprightTransform = Body->GetRelativeTransform();

	DeathPose = Source->GetBoneSpaceTransforms();
	if (DeathPose.Num() != Body->BoneSpaceTransforms.Num())
	{
		DeathPose = Body->BoneSpaceTransforms;
	}
	Facing = GetActorQuat();
	Velocity = InVelocity;
	Velocity.Z = FMath::Min(Velocity.Z, MaxUpwardSpeed);
	RestHeight = -UprightTransform.GetLocation().Z; // Feet on the ground.
	UpdatePose();

	if (bRagdoll && Source->GetPhysicsAsset())
	{
		Ragdoll->SetSkeletalMeshAsset(Source->GetSkeletalMeshAsset());
		Ragdoll->SetPhysicsAsset(Source->GetPhysicsAsset());
		StartRagdoll(HitDirection);
	}
}

void AHeavyWreck::StartRagdoll(const FVector& HitDirection)
{
	for (int32 i = 0; i < Body->GetNumMaterials(); ++i)
	{
		Ragdoll->SetMaterial(i, Body->GetMaterial(i));
	}

	// Take the pose it died in, including the physics bodies, before letting go.
	Ragdoll->SetWorldTransform(Body->GetComponentTransform());
	Ragdoll->SetAnimInstanceClass(UHeavyWreckPose::StaticClass());
	UHeavyWreckPose* Anim = Cast<UHeavyWreckPose>(Ragdoll->GetAnimInstance());
	if (!Anim)
	{
		return; // The collapse in code takes over.
	}
	Anim->Pose = DeathPose;
	Ragdoll->TickAnimation(0.f, false);
	Ragdoll->RefreshBoneTransforms();
	Ragdoll->SetCollisionEnabled(ECollisionEnabled::PhysicsOnly);
	Ragdoll->UpdateKinematicBonesToAnim(Ragdoll->GetComponentSpaceTransforms(), ETeleportType::TeleportPhysics, true);

	Ragdoll->DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
	Ragdoll->SetAllUseCCD(true); // Don't fall through thin floors.
	Ragdoll->SetSimulatePhysics(true);
	for (FBodyInstance* Part : Ragdoll->Bodies)
	{
		if (Part)
		{
			Part->AngularDamping = AngularDamping;
			Part->UpdateDampingProperties();
			Part->SetMaxDepenetrationVelocity(300.f); // Parts that start inside a wall are eased out, not shot out.
		}
	}
	for (const FName Bone : LooseBones)
	{
		Ragdoll->BreakConstraint(FVector::ZeroVector, FVector::ZeroVector, Bone);
	}

	const FVector Push = HitDirection * HitPush;
	Ragdoll->SetAllPhysicsLinearVelocity(Velocity + Push * 0.5f);
	for (const FName Bone : UpperBodyBones)
	{
		Ragdoll->SetPhysicsLinearVelocity(Velocity + Push, false, Bone);
	}

	bRagdollActive = true;
	Ragdoll->SetHiddenInGame(false);
	Body->SetHiddenInGame(true);
}

void AHeavyWreck::TickRagdoll(float DeltaSeconds)
{
	const FVector Hip = Ragdoll->GetBoneLocation(HipBone);
	SetActorLocation(Hip);

	// Drag only near the ground: in the air it would make the fall look floaty.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(HeavyWreckGround), false, this);
	const bool bOnGround = GetWorld()->LineTraceTestByObjectType(Hip, Hip - FVector(0.f, 0.f, 80.f), FCollisionObjectQueryParams(ECC_WorldStatic), Params);
	if (bOnGround != bRagdollOnGround)
	{
		bRagdollOnGround = bOnGround;
		for (FBodyInstance* Part : Ragdoll->Bodies)
		{
			if (Part)
			{
				Part->LinearDamping = bOnGround ? GroundDrag : 0.01f;
				Part->UpdateDampingProperties();
			}
		}
	}

	float Fastest = 0.f;
	for (const FBodyInstance* Part : Ragdoll->Bodies)
	{
		if (Part && Part->IsInstanceSimulatingPhysics())
		{
			// 1 rad/s moves the end of a part about as fast as 50 cm/s.
			Fastest = FMath::Max3(Fastest, static_cast<float>(Part->GetUnrealWorldVelocity().Size()),
				static_cast<float>(Part->GetUnrealWorldAngularVelocityInRadians().Size()) * 50.f);
		}
	}
	StillTime = Fastest < 15.f ? StillTime + DeltaSeconds : 0.f;

	const bool bGaveUp = Age > MaxRagdollTime && Fastest < 200.f; // Never freeze in mid-fall.
	if (Age > PowerDownTime && (StillTime > 0.5f || bGaveUp))
	{
		FreezeRagdoll();
	}
}

void AHeavyWreck::FreezeRagdoll()
{
	const TArray<FTransform>& Pose = Ragdoll->GetComponentSpaceTransforms();
	const FReferenceSkeleton& Bones = Ragdoll->GetSkeletalMeshAsset()->GetRefSkeleton();
	for (int32 i = 0; i < Pose.Num() && i < Body->BoneSpaceTransforms.Num(); ++i)
	{
		const int32 Parent = Bones.GetParentIndex(i);
		Body->BoneSpaceTransforms[i] = Parent == INDEX_NONE ? Pose[i] : Pose[i].GetRelativeTransform(Pose[Parent]);
	}
	Body->SetWorldTransform(Ragdoll->GetComponentTransform());
	Body->MarkRefreshTransformDirty();
	Body->RefreshBoneTransforms();
	Body->SetHiddenInGame(false);

	Ragdoll->DestroyComponent();
	Ragdoll = nullptr;
	bRagdollActive = false;
	bSettled = true;
	SetActorTickEnabled(false);
}

void AHeavyWreck::UpdatePose()
{
	USkinnedAsset* Mesh = Body->GetSkinnedAsset();
	USkeleton* Skeleton = Mesh ? Mesh->GetSkeleton() : nullptr;
	if (!Skeleton || DeathPose.Num() != Body->BoneSpaceTransforms.Num())
	{
		return;
	}

	const float Limpness = CollapseAnimation ? FMath::SmoothStep(0.f, 1.f, Age / LimpTime) : 0.f;
	const float Length = CollapseAnimation ? CollapseAnimation->GetPlayLength() : 0.f;
	const FAnimExtractContext Context(static_cast<double>(FMath::Clamp(CollapseStart * Length + Age, 0.f, FMath::Max(CollapseStart, CollapseEnd) * Length)));
	for (int32 i = 0; i < DeathPose.Num(); ++i)
	{
		FTransform Bone = DeathPose[i];
		const int32 SkeletonIndex = Limpness > 0.f ? Skeleton->GetSkeletonBoneIndexFromMeshBoneIndex(Mesh, i) : INDEX_NONE;
		if (SkeletonIndex != INDEX_NONE)
		{
			FTransform Limp = Bone; // Bones the clip doesn't animate keep their pose.
			CollapseAnimation->GetBoneTransform(Limp, FSkeletonPoseBoneIndex(SkeletonIndex), Context, false);
			Bone.BlendWith(Limp, Limpness);
		}
		Body->BoneSpaceTransforms[i] = Bone;
	}

	// Falls slowly at first, then faster, like something tipping over.
	const float Fall = bCollapseInCode ? FMath::Square(FMath::Clamp(Age / ToppleTime, 0.f, 1.f)) : 0.f;
	Body->SetRelativeTransform(UprightTransform * FTransform(FQuat(FVector::RightVector, FMath::DegreesToRadians(ToppleAngle * Fall))));
	Body->MarkRefreshTransformDirty();
	Body->RefreshBoneTransforms();
	if (Fall > 0.f)
	{
		LayPartsDown(Fall);
	}
}

void AHeavyWreck::LayPartsDown(float Alpha)
{
	const FVector Up = GetActorUpVector();
	const FVector Origin = GetActorLocation();
	const auto HeightOf = [&](const FVector& Point) { return static_cast<float>((Point - Origin) | Up); };

	// The torso carries the body...
	float Lowest = TNumericLimits<float>::Max();
	for (const FName Bone : TorsoBones)
	{
		Lowest = FMath::Min(Lowest, HeightOf(Body->GetBoneLocationByName(Bone, EBoneSpaces::WorldSpace)));
	}
	RestHeight = FMath::Lerp(static_cast<float>(-UprightTransform.GetLocation().Z), TorsoThickness - Lowest, Alpha);

	// ...the legs swing at the hip until the feet touch the ground...
	for (const FName (&Leg)[2] : LegBones)
	{
		FTransform Hip = Body->GetBoneTransformByName(Leg[0], EBoneSpaces::WorldSpace);
		const FVector ToFoot = Body->GetBoneLocationByName(Leg[1], EBoneSpaces::WorldSpace) - Hip.GetLocation();
		const FVector Flat = FVector::VectorPlaneProject(ToFoot, Up).GetSafeNormal();
		const double Length = ToFoot.Size();
		if (Length < 1.0 || Flat.IsNearlyZero())
		{
			continue;
		}
		const double Drop = FMath::Clamp(FootThickness - RestHeight - HeightOf(Hip.GetLocation()), -Length, Length);
		const FVector Lying = Flat * FMath::Sqrt(Length * Length - Drop * Drop) + Up * Drop;
		const FQuat Swing = FQuat::Slerp(FQuat::Identity, FQuat::FindBetweenVectors(ToFoot, Lying), Alpha);
		Hip.SetRotation(Swing * Hip.GetRotation());
		Body->SetBoneTransformByName(Leg[0], Hip, EBoneSpaces::WorldSpace);
	}

	// ...and nothing holds the wings up any more.
	for (const FName Bone : WingBones)
	{
		FTransform Wing = Body->GetBoneTransformByName(Bone, EBoneSpaces::WorldSpace);
		const FVector Outward = GetActorRightVector() * FMath::Sign((Wing.GetLocation() - Origin) | GetActorRightVector());
		const float Drop = WingThickness - RestHeight - HeightOf(Wing.GetLocation());
		Wing.AddToTranslation((Up * Drop + Outward * WingSpread) * Alpha);
		Body->SetBoneTransformByName(Bone, Wing, EBoneSpaces::WorldSpace);
	}
	Body->RefreshBoneTransforms();
}

void AHeavyWreck::UpdateGlow()
{
	const float Glow = FMath::Lerp(1.f, DeadGlow, FMath::Clamp(Age / PowerDownTime, 0.f, 1.f));
	for (int32 i = 0; i < Materials.Num(); ++i)
	{
		if (Materials[i])
		{
			Materials[i]->SetScalarParameterValue(GlowParameter, LivingGlow[i] * Glow);
		}
	}
}

void AHeavyWreck::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bSettled || DeathPose.IsEmpty())
	{
		return;
	}
	Age += DeltaSeconds;
	if (bRagdollActive)
	{
		UpdateGlow();
		TickRagdoll(DeltaSeconds);
		return;
	}

	FCollisionQueryParams Params(SCENE_QUERY_STAT(HeavyWreck), false, this);
	const FCollisionObjectQueryParams World(ECC_WorldStatic);
	FVector Location = GetActorLocation();

	// Slide on with the momentum it died with, up to the first wall.
	FHitResult Hit;
	const FVector Slide = FVector(Velocity.X, Velocity.Y, 0.f) * DeltaSeconds;
	if (!Slide.IsNearlyZero())
	{
		if (GetWorld()->SweepSingleByObjectType(Hit, Location, Location + Slide, FQuat::Identity, World, FCollisionShape::MakeSphere(60.f), Params))
		{
			Velocity.X = Velocity.Y = 0.f;
		}
		else
		{
			Location += Slide;
		}
	}

	// Lie along the slope below.
	const bool bGround = GetWorld()->LineTraceSingleByObjectType(Hit, Location + FVector(0.f, 0.f, 50.f), Location - FVector(0.f, 0.f, 50000.f), World, Params);
	const FQuat Tilt = bGround && Age > ToppleTime * 0.3f ? FQuat::FindBetweenNormals(FVector::UpVector, Hit.ImpactNormal) : FQuat::Identity;
	GroundTilt = FMath::QInterpTo(GroundTilt, Tilt, DeltaSeconds, 8.f);
	SetActorRotation(GroundTilt * Facing);

	UpdatePose();
	UpdateGlow();

	Velocity.Z += GetWorld()->GetGravityZ() * GravityScale * DeltaSeconds;
	Location.Z += Velocity.Z * DeltaSeconds;
	bool bOnGround = false;
	if (bGround)
	{
		const float RestZ = Hit.ImpactPoint.Z + RestHeight / FMath::Max(GetActorUpVector().Z, 0.2);
		if (Location.Z <= RestZ)
		{
			Location.Z = RestZ;
			Velocity.Z = 0.f;
			bOnGround = true;
			const FVector Flat = FMath::VInterpConstantTo(FVector(Velocity.X, Velocity.Y, 0.f), FVector::ZeroVector, DeltaSeconds, SlideDeceleration);
			Velocity.X = Flat.X;
			Velocity.Y = Flat.Y;
		}
	}
	SetActorLocation(Location);

	const float ClipTime = CollapseAnimation ? FMath::Max(CollapseEnd - CollapseStart, 0.f) * CollapseAnimation->GetPlayLength() : 0.f;
	if (bOnGround && Velocity.IsNearlyZero() && Age > FMath::Max(FMath::Max3(ToppleTime, LimpTime, ClipTime), PowerDownTime) + 0.5f)
	{
		bSettled = true;
		SetActorTickEnabled(false);
	}
}
