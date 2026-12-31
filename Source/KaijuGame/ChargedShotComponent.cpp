// KaijuGame

#include "ChargedShotComponent.h"

#include "ChargedProjectile.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "HeavyCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

UChargedShotComponent::UChargedShotComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics; // After movement and animation, so the muzzle is where the arm is drawn.

	ProjectileClass = AChargedProjectile::StaticClass();
	MuzzleBones = { TEXT("RightFirstClaw2_Jnt"), TEXT("RightSecondClaw2_Jnt"), TEXT("RightThirdClaw2_Jnt"), TEXT("RightFourthClaw2_Jnt") };

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/_Dev/Characters/Character_Mech/VFX/M_LightningBolt.M_LightningBolt"));
	BoltMaterial = Material.Object;
}

void UChargedShotComponent::BeginPlay()
{
	Super::BeginPlay();

	Heavy = Cast<AHeavyCharacter>(GetOwner());
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (!Heavy || !Sphere)
	{
		return;
	}

	BoltMID = UMaterialInstanceDynamic::Create(BoltMaterial ? BoltMaterial.Get() : Sphere->GetMaterial(0), this);
	if (BoltMID)
	{
		BoltMID->SetVectorParameterValue(TEXT("Color"), BoltColor * BoltGlow);
	}

	ChargeBall = NewObject<UStaticMeshComponent>(Heavy, TEXT("ChargeBall"));
	ChargeBall->SetStaticMesh(Sphere);
	ChargeBall->SetMaterial(0, BoltMID);
	ChargeBall->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ChargeBall->SetCastShadow(false);
	ChargeBall->SetUsingAbsoluteLocation(true);
	ChargeBall->SetUsingAbsoluteRotation(true);
	ChargeBall->SetUsingAbsoluteScale(true);
	ChargeBall->SetupAttachment(Heavy->GetRootComponent());
	ChargeBall->SetVisibility(false);
	ChargeBall->RegisterComponent();

	ChargeLight = NewObject<UPointLightComponent>(Heavy, TEXT("ChargeLight"));
	ChargeLight->SetUsingAbsoluteScale(true);
	ChargeLight->SetLightColor(BoltColor);
	ChargeLight->SetIntensityUnits(ELightUnits::Candelas);
	ChargeLight->SetIntensity(0.f);
	ChargeLight->SetAttenuationRadius(900.f);
	ChargeLight->SetCastShadows(false);
	ChargeLight->SetupAttachment(ChargeBall);
	ChargeLight->SetVisibility(false);
	ChargeLight->RegisterComponent();
}

float UChargedShotComponent::GetChargeFraction() const
{
	return bCharging ? FMath::Clamp(ChargeTime / FMath::Max(FullChargeTime, 0.05f), 0.f, 1.f) : 0.f;
}

void UChargedShotComponent::CancelCharge()
{
	bTriggerHeld = false;
	bCharging = false;
	AimHoldLeft = 0.f;
	UpdateChargeBall();
}

void UChargedShotComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Heavy)
	{
		return;
	}

	CooldownLeft = FMath::Max(CooldownLeft - DeltaTime, 0.f);
	AimHoldLeft = FMath::Max(AimHoldLeft - DeltaTime, 0.f);
	if (!Heavy->CanFire())
	{
		bCharging = false; // A run or dash loses the charge and drops the arm at once.
		AimHoldLeft = 0.f;
	}
	else if (bCharging)
	{
		ChargeTime += DeltaTime;
	}
	else if (bTriggerHeld && CooldownLeft <= 0.f)
	{
		bCharging = true;
		ChargeTime = 0.f;
	}

	if (IsAiming())
	{
		CurrentAimPoint = Heavy->GetWeaponAimPoint(GetMuzzleLocation(), ProjectileSpeed, Range);
	}
	if (bCharging && !bTriggerHeld)
	{
		if (ChargeTime >= MinChargeTime)
		{
			FireShot();
		}
		bCharging = false;
	}
	UpdateChargeBall();
}

FVector UChargedShotComponent::GetMuzzleLocation() const
{
	return Heavy->GetWeaponMuzzleLocation(MuzzleBones, FVector(60.f, 100.f, 0.f));
}

void UChargedShotComponent::UpdateChargeBall()
{
	if (!Heavy || !ChargeBall || !ChargeLight)
	{
		return;
	}
	ChargeBall->SetVisibility(bCharging);
	ChargeLight->SetVisibility(bCharging);
	if (!bCharging)
	{
		return;
	}
	const float Charge = GetChargeFraction();
	const float Pulse = Charge >= 1.f ? 1.f + FullChargePulse * FMath::Sin((ChargeTime - FullChargeTime) * 30.f) : 1.f;
	const FVector Muzzle = GetMuzzleLocation();
	const FVector AimDir = (CurrentAimPoint - Muzzle).GetSafeNormal(UE_SMALL_NUMBER, Heavy->GetActorForwardVector());
	ChargeBall->SetWorldLocation(Muzzle + AimDir * MuzzleForwardOffset);
	ChargeBall->SetWorldScale3D(FVector(FMath::Max(ChargeBallSize * FMath::Lerp(0.15f, 1.f, Charge) * Pulse, 1.f) / 100.f));
	ChargeLight->SetIntensity(ChargeLightIntensity * Charge * Pulse);
}

void UChargedShotComponent::FireShot()
{
	// 0 at the shortest charge that fires, 1 at a full one.
	const float Power = FullChargeTime > MinChargeTime
		? FMath::Clamp((ChargeTime - MinChargeTime) / (FullChargeTime - MinChargeTime), 0.f, 1.f) : 1.f;

	FVector Muzzle = GetMuzzleLocation();
	const FVector AimDir = (CurrentAimPoint - Muzzle).GetSafeNormal(UE_SMALL_NUMBER, Heavy->GetActorForwardVector());
	Muzzle += AimDir * MuzzleForwardOffset;

	if (AChargedProjectile* Projectile = Cast<AChargedProjectile>(Heavy->SpawnWeaponProjectile(ProjectileClass, Muzzle, AimDir)))
	{
		Projectile->SetBlast(FMath::Lerp(MinBlastRadius, MaxBlastRadius, Power), FMath::Lerp(MinBoltScale, 1.f, Power));
		Projectile->Launch(ProjectileSpeed, FMath::Lerp(MinDamage, MaxDamage, Power), Range, BoltMID);
	}
	++ShotCount;
	CooldownLeft = Cooldown;
	AimHoldLeft = AimHoldTime;
}
