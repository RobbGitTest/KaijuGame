// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "LightningProjectile.h"
#include "ChargedProjectile.generated.h"

class UPointLightComponent;
class UStaticMeshComponent;

/**
 * The charged shot's big bolt. Whatever it hits takes the full damage, and the blast hurts everything else around it that
 * isn't behind a wall. Enemies don't shield each other. A ring races along the ground to the exact edge of the blast, and
 * everyone caught in it gets their own ImpactVFX. Fired by UChargedShotComponent, which sets damage and radius.
 */
UCLASS()
class KAIJUGAME_API AChargedProjectile : public ALightningProjectile
{
	GENERATED_BODY()

public:
	AChargedProjectile();

	virtual void Tick(float DeltaSeconds) override;

	/** Call before Launch. SizeScale scales the visible bolt, its light and the flash. */
	void SetBlast(float InRadius, float SizeScale);

	/** Damage at the very edge of the blast, as a fraction of the full damage. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Blast", meta = (ClampMin = "0", ClampMax = "1"))
	float EdgeDamageFraction = 0.5f;

	/** Time for the ring to reach the edge of the blast, thinning out on the way. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Blast", meta = (ClampMin = "0.05", Units = "s"))
	float RingDuration = 0.35f;

	/** Thickness of the ring as it starts. 0 = no ring. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Blast", meta = (ClampMin = "0", Units = "cm"))
	float RingThickness = 45.f;

	/** The light gets this much brighter on impact, then fades with the ring. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Blast", meta = (ClampMin = "0"))
	float ImpactLightBoost = 8.f;

protected:
	virtual void Impact(const FHitResult& Hit) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> Light;

private:
	void DamageAround(const FVector& Center, const AActor* AlreadyHit);

	void StartRing(const FVector& Center);

	float BlastRadius = 600.f;
	/** Seconds since the impact, negative while flying. */
	float BlastTime = -1.f;
	float BlastLight = 0.f;
	FVector RingCenter = FVector::ZeroVector;

	/** Stretched spheres that together make up the ring. */
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> RingSegments;
};
