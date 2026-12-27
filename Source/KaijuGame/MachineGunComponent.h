// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MachineGunComponent.generated.h"

class AHeavyCharacter;
class ALightningProjectile;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMeshComponent;

/**
 * Heavy's lightning machine gun (GDD 9.1): a rapid stream of bolts from the left arm while the trigger is held.
 * Shoots at the lock-on target (leading it when it moves), or at whatever is in the centre of the screen.
 * Follows AHeavyCharacter::CanFire, so it pauses during a run or dash and resumes by itself if still held.
 */
UCLASS(ClassGroup = (Heavy))
class KAIJUGAME_API UMachineGunComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMachineGunComponent();

	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	UFUNCTION(BlueprintCallable, Category = "MachineGun")
	void SetTriggerHeld(bool bHeld) { bTriggerHeld = bHeld; }

	/** True while bolts are actually coming out (trigger held and firing allowed). */
	UFUNCTION(BlueprintPure, Category = "MachineGun")
	bool IsFiring() const { return bFiring; }

	/** True while firing and for AimHoldTime afterwards: the arm stays up and Heavy keeps facing the aim. */
	UFUNCTION(BlueprintPure, Category = "MachineGun")
	bool IsAiming() const { return bAiming; }

	/** World-space point the gun is aiming at. Only up to date while IsAiming. */
	UFUNCTION(BlueprintPure, Category = "MachineGun")
	FVector GetCurrentAimPoint() const { return CurrentAimPoint; }

	/** Total shots fired; the arm kicks back every time it goes up. */
	int32 GetShotCount() const { return ShotCount; }

	const TArray<FName>& GetMuzzleBones() const { return MuzzleBones; }

	/** Shots per second. At most one shot is fired per frame. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "0.1"))
	float FireRate = 18.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "0"))
	float DamagePerShot = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "1", Units = "cm/s"))
	float ProjectileSpeed = 9000.f;

	/** Bolts vanish after this distance; also how far the free aim looks for something to shoot at. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "1", Units = "cm"))
	float Range = 18000.f;

	/** Random deviation of each shot, as a cone half-angle. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "0", ClampMax = "45", Units = "deg"))
	float SpreadAngle = 0.5f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MachineGun")
	TSubclassOf<ALightningProjectile> ProjectileClass;

	/** Bones or sockets on Heavy's mesh. Bolts leave from the middle point between them (default: the left arm's four claws). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MachineGun")
	TArray<FName> MuzzleBones;

	/** Moves the muzzle forward along the shot direction (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (Units = "cm"))
	float MuzzleForwardOffset = 30.f;

	/** Without a lock-on, turn Heavy to face the aim while firing (movement input strafes). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun")
	bool bFaceAimWhileFiring = true;

	/** The arm stays raised (and Heavy keeps facing the aim) this long after the last shot (s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun", meta = (ClampMin = "0", Units = "s"))
	float AimHoldTime = 0.35f;

	// --- Look ------------------------------------------------------------------------------

	/** Material for bolts and flashes. BoltColor * BoltGlow goes into its "Color" parameter. Empty = plain engine material. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MachineGun|Look")
	TObjectPtr<UMaterialInterface> BoltMaterial;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MachineGun|Look")
	FLinearColor BoltColor = FLinearColor(0.15f, 0.55f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "MachineGun|Look", meta = (ClampMin = "0"))
	float BoltGlow = 25.f;

	/** Size of the flash at the muzzle on every shot (cm). 0 = none. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun|Look", meta = (ClampMin = "0", Units = "cm"))
	float MuzzleFlashSize = 45.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "MachineGun|Look", meta = (ClampMin = "0", Units = "s"))
	float MuzzleFlashDuration = 0.025f;

protected:
	virtual void BeginPlay() override;

private:
	void FireShot();
	FVector GetMuzzleLocation() const;
	FVector GetAimPoint(const FVector& Muzzle) const;

	UPROPERTY(Transient)
	TObjectPtr<AHeavyCharacter> Heavy;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> BoltMID;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> MuzzleFlash;

	bool bTriggerHeld = false;
	bool bFiring = false;
	bool bAiming = false;
	float AimHoldLeft = 0.f;
	FVector CurrentAimPoint = FVector::ZeroVector;
	int32 ShotCount = 0;
	float ShotCooldown = 0.f;
	float FlashTimeLeft = 0.f;
};
