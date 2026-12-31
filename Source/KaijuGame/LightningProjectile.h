// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "LightningProjectile.generated.h"

class UMaterialInterface;
class UNiagaraComponent;
class UNiagaraSystem;
class UStaticMeshComponent;

/**
 * A glowing bolt that flies straight and damages the first thing it hits (standard Unreal point damage).
 * It has no collision of its own: it sweeps ahead every frame, so fast bolts can't tunnel through targets and never
 * get in the way of Heavy, the camera or each other. Fired by UMachineGunComponent, which sets its speed and damage.
 * Effects and sizes are set in the Blueprint subclass (BP_LightningBolt).
 */
UCLASS()
class KAIJUGAME_API ALightningProjectile : public AActor
{
	GENERATED_BODY()

public:
	ALightningProjectile();

	virtual void Tick(float DeltaSeconds) override;

	/** Call right after spawning. Flies along the actor's forward (X) axis. */
	void Launch(float InSpeed, float InDamage, float InRange, UMaterialInterface* Material);

	/** Length and width of the visible bolt (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	FVector2D BoltSize = FVector2D(170.f, 20.f);

	/** Radius of the collision sweep (cm). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0", Units = "cm"))
	float HitRadius = 15.f;

	/** The bolt swells into a ball this big on impact (cm), for ImpactFlashDuration. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0", Units = "cm"))
	float ImpactFlashSize = 70.f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.01", Units = "s"))
	float ImpactFlashDuration = 0.06f;

	/** Optional extra effect at the hit point, facing away from the surface. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile")
	TObjectPtr<UNiagaraSystem> ImpactVFX;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0"))
	float ImpactVFXScale = 1.f;

protected:
	virtual void OnConstruction(const FTransform& Transform) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UStaticMeshComponent> Bolt;

	/** Optional looping effect that flies with the bolt, pointing along +X. Its scale is independent of the bolt's size. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UNiagaraComponent> BoltVFX;

	/** Hit something: flash, effect and damage to what it hit. */
	virtual void Impact(const FHitResult& Hit);

	float Damage = 0.f;

private:
	float Speed = 0.f;
	bool bImpacted = false;
};
