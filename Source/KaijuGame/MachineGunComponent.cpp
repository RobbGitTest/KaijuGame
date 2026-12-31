// KaijuGame

#include "MachineGunComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HeavyCharacter.h"
#include "LightningProjectile.h"
#include "Materials/MaterialInstanceDynamic.h"

UMachineGunComponent::UMachineGunComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics; // After movement and animation, so the muzzle is where the arm is drawn.

	ProjectileClass = ALightningProjectile::StaticClass();
	MuzzleBones = { TEXT("LeftFirstClaw2_Jnt"), TEXT("LeftSecondClaw2_Jnt"), TEXT("LeftThirdClaw2_Jnt"), TEXT("LeftFourthClaw2_Jnt") };
}

void UMachineGunComponent::BeginPlay()
{
	Super::BeginPlay();

	Heavy = Cast<AHeavyCharacter>(GetOwner());
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Heavy || !Sphere)
	{
		return;
	}

	// One material instance shared by every bolt and the muzzle flash.
	BoltMID = UMaterialInstanceDynamic::Create(BoltMaterial ? BoltMaterial.Get() : Sphere->GetMaterial(0), this);
	if (BoltMID)
	{
		BoltMID->SetVectorParameterValue(TEXT("Color"), BoltColor * BoltGlow);
	}

	MuzzleFlash = NewObject<UStaticMeshComponent>(Heavy, TEXT("MuzzleFlash"));
	MuzzleFlash->SetStaticMesh(Sphere);
	MuzzleFlash->SetMaterial(0, BoltMID);
	MuzzleFlash->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MuzzleFlash->SetCastShadow(false);
	MuzzleFlash->SetUsingAbsoluteLocation(true);
	MuzzleFlash->SetUsingAbsoluteRotation(true);
	MuzzleFlash->SetUsingAbsoluteScale(true);
	MuzzleFlash->SetupAttachment(Heavy->GetRootComponent());
	MuzzleFlash->SetVisibility(false);
	MuzzleFlash->RegisterComponent();
}

void UMachineGunComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Heavy)
	{
		return;
	}

	if (FlashTimeLeft > 0.f)
	{
		FlashTimeLeft -= DeltaTime;
		if (FlashTimeLeft <= 0.f && MuzzleFlash)
		{
			MuzzleFlash->SetVisibility(false);
		}
	}

	const bool bCanFire = Heavy->CanFire();
	bFiring = bTriggerHeld && bCanFire && !Heavy->IsChargingShot();
	AimHoldLeft = bFiring ? AimHoldTime : AimHoldLeft - DeltaTime;
	bAiming = bFiring || (bCanFire && AimHoldLeft > 0.f); // A run or dash drops the arm at once.
	if (bAiming)
	{
		CurrentAimPoint = Heavy->GetWeaponAimPoint(GetMuzzleLocation(), ProjectileSpeed, Range);
	}

	ShotCooldown -= DeltaTime;
	if (!bFiring)
	{
		ShotCooldown = FMath::Max(ShotCooldown, 0.f); // Tapping can't beat the fire rate.
	}
	else if (ShotCooldown <= 0.f)
	{
		FireShot();
		// Carry the remainder over so the average rate is right at any frame rate.
		ShotCooldown = FMath::Max(ShotCooldown + 1.f / FMath::Max(FireRate, 0.1f), 0.f);
	}
}

FVector UMachineGunComponent::GetMuzzleLocation() const
{
	return Heavy->GetWeaponMuzzleLocation(MuzzleBones, FVector(60.f, -100.f, 0.f));
}

void UMachineGunComponent::FireShot()
{
	if (!ProjectileClass)
	{
		return;
	}
	FVector Muzzle = GetMuzzleLocation();
	const FVector AimDir = (CurrentAimPoint - Muzzle).GetSafeNormal(UE_SMALL_NUMBER, Heavy->GetActorForwardVector());
	Muzzle += AimDir * MuzzleForwardOffset;

	const FVector ShotDir = FMath::VRandCone(AimDir, FMath::DegreesToRadians(SpreadAngle));
	if (ALightningProjectile* Projectile = Heavy->SpawnWeaponProjectile(ProjectileClass, Muzzle, ShotDir))
	{
		Projectile->Launch(ProjectileSpeed, DamagePerShot, Range, BoltMID);
	}

	++ShotCount;

	if (MuzzleFlash && MuzzleFlashSize > 0.f)
	{
		MuzzleFlash->SetWorldLocation(Muzzle);
		MuzzleFlash->SetWorldScale3D(FVector(MuzzleFlashSize * FMath::FRandRange(0.7f, 1.2f) / 100.f));
		MuzzleFlash->SetVisibility(true);
		FlashTimeLeft = MuzzleFlashDuration;
	}
}
