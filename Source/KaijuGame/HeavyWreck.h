// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/Actor.h"
#include "HeavyWreck.generated.h"

class UAnimSequence;
class UMaterialInstanceDynamic;
class UPoseableMeshComponent;
class USkeletalMeshComponent;

/** Holds one fixed pose. The wreck's ragdoll starts from it, and the bones without a physics body keep it. */
UCLASS(Transient, NotBlueprintable)
class UHeavyWreckPose : public UAnimInstance
{
	GENERATED_BODY()

public:
	/** Local transform of every bone of the mesh. */
	TArray<FTransform> Pose;

protected:
	virtual FAnimInstanceProxy* CreateAnimInstanceProxy() override;
};

/**
 * What stays behind when Heavy dies: its body, which falls as a ragdoll from the exact pose it died in and then lies there
 * while the player respawns. This actor is the place for the items the player will be able to retrieve later: it follows
 * the hip, so it is always where the body is.
 *
 * Once the ragdoll lies still it is swapped for a plain posed mesh, so old wrecks cost no physics.
 *
 * Without a physics asset on the mesh (or with bRagdoll off) the collapse is done in code: the joints go limp (toward one frame of
 * CollapseAnimation) while the body drops and topples onto its chest, the legs go flat and the floating wings fall down.
 * With a real death clip: set it as CollapseAnimation in a Blueprint subclass, CollapseStart 0, CollapseEnd 1 and
 * bCollapseInCode off. The clip then plays as it is, standing on the ground.
 */
UCLASS()
class KAIJUGAME_API AHeavyWreck : public AActor
{
	GENERATED_BODY()

public:
	AHeavyWreck();

	virtual void Tick(float DeltaSeconds) override;

	/** Call right after spawning. Takes over the look, pose and momentum of the body that died. HitDirection: where the killing hit pushes, or zero. */
	void InitFromBody(USkeletalMeshComponent* Source, const FVector& InVelocity, const FVector& HitDirection = FVector::ZeroVector);

	/** True once it lies still. */
	UFUNCTION(BlueprintPure, Category = "Wreck")
	bool IsSettled() const { return bSettled; }

	// --- Ragdoll ---------------------------------------------------------------------------

	/** Fall with physics, using the mesh's physics asset. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll")
	bool bRagdoll = true;

	/** Speed the killing hit adds to the upper body, away from the attacker. The rest of the body gets half. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll", meta = (ClampMin = "0", Units = "cm/s"))
	float HitPush = 500.f;

	/** Joints that let go on death, so these parts fall off: the wings, which only float next to the body. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll")
	TArray<FName> LooseBones;

	/** How quickly the parts stop spinning. Higher = heavier, calmer fall. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll", meta = (ClampMin = "0"))
	float AngularDamping = 1.f;

	/** Slows the body down once it is on the ground, so a death at full speed doesn't slide across the map. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll", meta = (ClampMin = "0"))
	float GroundDrag = 2.f;

	/** The ragdoll freezes when it lies still, or after this long if it never quite does. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck|Ragdoll", meta = (ClampMin = "1", Units = "s"))
	float MaxRagdollTime = 8.f;

	// --- Collapse in code ------------------------------------------------------------------

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck")
	TObjectPtr<UAnimSequence> CollapseAnimation;

	/** Part of CollapseAnimation that is played, as fractions of its length. Equal = just one frame, as a limp pose. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0", ClampMax = "1"))
	float CollapseStart = 0.5f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0", ClampMax = "1"))
	float CollapseEnd = 0.5f;

	/** Blend from the pose it died in to CollapseAnimation. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0.01", Units = "s"))
	float LimpTime = 0.5f;

	/** Topple the body and lay its parts on the ground in code. Turn off for a clip that already does this. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck")
	bool bCollapseInCode = true;

	/** How far the body tips forward (deg). 90 = flat on its face, negative = onto its back. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (Units = "deg"))
	float ToppleAngle = 85.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0.01", Units = "s"))
	float ToppleTime = 0.9f;

	/** Height of the parts' joints above the ground when they lie on it, i.e. the thickness of the armor around them. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (Units = "cm"))
	float TorsoThickness = 30.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (Units = "cm"))
	float FootThickness = 10.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (Units = "cm"))
	float WingThickness = 11.f;

	/** How far the wings land from where they floated, away from the body. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (Units = "cm"))
	float WingSpread = 30.f;

	/** Emission of the material once powered down, as a fraction of the living Heavy's. 1 = keeps glowing. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0", ClampMax = "1"))
	float DeadGlow = 0.03f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0.01", Units = "s"))
	float PowerDownTime = 1.5f;

	/** Death in mid-air: the most upward speed it keeps, and how hard it falls. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0", Units = "cm/s"))
	float MaxUpwardSpeed = 200.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "0.1"))
	float GravityScale = 2.f;

	/** How fast it stops sliding (cm/s^2). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Wreck", meta = (ClampMin = "1"))
	float SlideDeceleration = 1800.f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPoseableMeshComponent> Body;

	/** The falling body. Gone once it lies still. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<USkeletalMeshComponent> Ragdoll;

private:
	void StartRagdoll(const FVector& HitDirection);
	void TickRagdoll(float DeltaSeconds);
	void FreezeRagdoll();
	void UpdatePose();
	void LayPartsDown(float Alpha);
	void UpdateGlow();

	/** Distance from the ground to the actor's origin, along the ground's normal, when the body lies on it. */
	float RestHeight = 0.f;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UMaterialInstanceDynamic>> Materials;
	TArray<float> LivingGlow;

	TArray<FTransform> DeathPose;
	FTransform UprightTransform;
	FQuat Facing = FQuat::Identity;
	FQuat GroundTilt = FQuat::Identity;
	FVector Velocity = FVector::ZeroVector;
	float Age = 0.f;
	float StillTime = 0.f;
	bool bRagdollActive = false;
	bool bRagdollOnGround = false;
	bool bSettled = false;
};
