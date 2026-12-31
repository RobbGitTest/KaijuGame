// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "ChargedShotComponent.generated.h"

class AChargedProjectile;
class AHeavyCharacter;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

/**
 * Heavy's charged shot (GDD 9.2), from the right arm: hold to charge, release to fire one big bolt with an area blast.
 * Damage and blast radius grow with the charge; a full charge can be held. Meant for groups: the blast hits everyone near it,
 * but against a single enemy the machine gun, which pauses while charging, isn't far behind.
 * Running or dashing loses the charge (GDD 9.6). If the button is still held afterwards, it starts again from zero.
 */
UCLASS(ClassGroup = (Heavy))
class KAIJUGAME_API UChargedShotComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UChargedShotComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Releasing fires, if charged for at least MinChargeTime. */
	UFUNCTION(BlueprintCallable, Category = "ChargedShot")
	void SetTriggerHeld(bool bHeld) { bTriggerHeld = bHeld; }

	/** Lets go without firing. */
	UFUNCTION(BlueprintCallable, Category = "ChargedShot")
	void CancelCharge();

	UFUNCTION(BlueprintPure, Category = "ChargedShot")
	bool IsCharging() const { return bCharging; }

	/** 0..1, 0 while not charging. */
	UFUNCTION(BlueprintPure, Category = "ChargedShot")
	float GetChargeFraction() const;

	/** True while charging and for AimHoldTime after the shot: the arm stays up and Heavy keeps facing the aim. */
	UFUNCTION(BlueprintPure, Category = "ChargedShot")
	bool IsAiming() const { return bCharging || AimHoldLeft > 0.f; }

	/** World-space aim point. Only up to date while IsAiming. */
	UFUNCTION(BlueprintPure, Category = "ChargedShot")
	FVector GetCurrentAimPoint() const { return CurrentAimPoint; }

	/** Total shots fired; the arm kicks back every time it goes up. */
	int32 GetShotCount() const { return ShotCount; }

	const TArray<FName>& GetMuzzleBones() const { return MuzzleBones; }

	/** Time to a full charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0.05", Units = "s"))
	float FullChargeTime = 1.f;

	/** Letting go sooner than this fires nothing. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0", Units = "s"))
	float MinChargeTime = 0.25f;

	/** Pause after a shot before the next charge can start. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0", Units = "s"))
	float Cooldown = 0.4f;

	/** Damage to the enemy it hits, at the weakest and at a full charge. The blast falls off to the projectile's EdgeDamageFraction. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0"))
	float MinDamage = 15.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0"))
	float MaxDamage = 60.f;

	/** Blast radius at the weakest and at a full charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0", Units = "cm"))
	float MinBlastRadius = 250.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0", Units = "cm"))
	float MaxBlastRadius = 700.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "1", Units = "cm/s"))
	float ProjectileSpeed = 6000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "1", Units = "cm"))
	float Range = 18000.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ChargedShot")
	TSubclassOf<AChargedProjectile> ProjectileClass;

	/** Bones or sockets on Heavy's mesh. The charge gathers at the middle point between them (default: the right arm's four claws). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ChargedShot")
	TArray<FName> MuzzleBones;

	/** Moves the muzzle forward along the shot direction (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (Units = "cm"))
	float MuzzleForwardOffset = 45.f;

	/** Without a lock-on, turn Heavy to face the aim while charging (movement input strafes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot")
	bool bFaceAimWhileCharging = true;

	/** The arm stays raised this long after the shot (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot", meta = (ClampMin = "0", Units = "s"))
	float AimHoldTime = 0.35f;

	// --- Look ------------------------------------------------------------------------------

	/** Material for the ball and the bolt. BoltColor * BoltGlow goes into its "Color" parameter. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ChargedShot|Look")
	TObjectPtr<UMaterialInterface> BoltMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ChargedShot|Look")
	FLinearColor BoltColor = FLinearColor(0.15f, 0.55f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "ChargedShot|Look", meta = (ClampMin = "0"))
	float BoltGlow = 25.f;

	/** Size of the ball in the claws at a full charge (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot|Look", meta = (ClampMin = "0", Units = "cm"))
	float ChargeBallSize = 75.f;

	/** At a full charge the ball pulses by this fraction of its size, to show that it's ready. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot|Look", meta = (ClampMin = "0", ClampMax = "1"))
	float FullChargePulse = 0.2f;

	/** Brightness of the ball's light at a full charge (candela). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot|Look", meta = (ClampMin = "0"))
	float ChargeLightIntensity = 25.f;

	/** Size of the bolt after the shortest charge, compared with a full one. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "ChargedShot|Look", meta = (ClampMin = "0.05", ClampMax = "1"))
	float MinBoltScale = 0.45f;

protected:
	virtual void BeginPlay() override;

private:
	void FireShot();
	FVector GetMuzzleLocation() const;
	void UpdateChargeBall();

	UPROPERTY(Transient)
	TObjectPtr<AHeavyCharacter> Heavy;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoltMID;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> ChargeBall;

	UPROPERTY(Transient)
	TObjectPtr<UPointLightComponent> ChargeLight;

	bool bTriggerHeld = false;
	bool bCharging = false;
	float ChargeTime = 0.f;
	float CooldownLeft = 0.f;
	float AimHoldLeft = 0.f;
	FVector CurrentAimPoint = FVector::ZeroVector;
	int32 ShotCount = 0;
};
