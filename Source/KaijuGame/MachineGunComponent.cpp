// KaijuGame

#include "MachineGunComponent.h"

#include "Camera/CameraComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HeavyCharacter.h"
#include "HeavyMovementComponent.h"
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
	bFiring = bTriggerHeld && bCanFire;
	AimHoldLeft = bFiring ? AimHoldTime : AimHoldLeft - DeltaTime;
	bAiming = bFiring || (bCanFire && AimHoldLeft > 0.f); // A run or dash drops the arm at once.
	if (bAiming)
	{
		CurrentAimPoint = GetAimPoint(GetMuzzleLocation());
	}
	if (UHeavyMovementComponent* Movement = Heavy->GetHeavyMovement())
	{
		const bool bFaceAim = bAiming && bFaceAimWhileFiring && !Heavy->IsLockedOn();
		Movement->SetAimDirection(bFaceAim ? FRotator(0.f, Heavy->GetControlRotation().Yaw, 0.f).Vector() : FVector::ZeroVector);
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
	const USkeletalMeshComponent* Mesh = Heavy->GetMesh();
	FVector Sum = FVector::ZeroVector;
	int32 Count = 0;
	for (const FName Bone : MuzzleBones)
	{
		if (Mesh && Mesh->DoesSocketExist(Bone)) // Also true for bones.
		{
			Sum += Mesh->GetSocketLocation(Bone);
			++Count;
		}
	}
	// Fallback without matching bones: roughly where the left arm is.
	return Count > 0 ? Sum / Count : Heavy->GetActorTransform().TransformPositionNoScale(FVector(60.f, -100.f, 0.f));
}

FVector UMachineGunComponent::GetAimPoint(const FVector& Muzzle) const
{
	if (const AActor* Target = Heavy->GetLockOnTarget())
	{
		// Lead a moving target: refine the flight time a few times.
		const FVector TargetPoint = Heavy->GetLockOnTargetLocation();
		const FVector TargetVelocity = Target->GetVelocity();
		FVector AimPoint = TargetPoint;
		for (int32 i = 0; i < 3; ++i)
		{
			AimPoint = TargetPoint + TargetVelocity * (FVector::Dist(Muzzle, AimPoint) / FMath::Max(ProjectileSpeed, 1.f));
		}
		return AimPoint;
	}

	// Free aim: whatever is at the centre of the screen. Start level with Heavy so things between it and the camera don't count.
	const UCameraComponent* Camera = Heavy->GetFollowCamera();
	const FVector ViewDir = Camera->GetForwardVector();
	const FVector ViewStart = Camera->GetComponentLocation()
		+ ViewDir * FMath::Max(FVector::DotProduct(Heavy->GetActorLocation() - Camera->GetComponentLocation(), ViewDir), 0.f);
	const FVector ViewEnd = ViewStart + ViewDir * Range;

	FHitResult Hit;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MachineGunAim), false, Heavy);
	return GetWorld()->LineTraceSingleByChannel(Hit, ViewStart, ViewEnd, ECC_WorldDynamic, Params) ? Hit.ImpactPoint : ViewEnd;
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

	// If the arm pokes through a wall, shoot from the body so the bolt hits that wall.
	FHitResult Blocked;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(MachineGunMuzzle), false, Heavy);
	const bool bMuzzleBlocked = GetWorld()->LineTraceSingleByChannel(Blocked, Heavy->GetActorLocation(), Muzzle, ECC_WorldDynamic, Params);

	const FVector ShotDir = FMath::VRandCone(AimDir, FMath::DegreesToRadians(SpreadAngle));
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = Heavy;
	SpawnParams.Instigator = Heavy;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (ALightningProjectile* Projectile = GetWorld()->SpawnActor<ALightningProjectile>(
		ProjectileClass, bMuzzleBlocked ? Heavy->GetActorLocation() : Muzzle, ShotDir.Rotation(), SpawnParams))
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
