// KaijuGame

#include "LightningProjectile.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "UObject/ConstructorHelpers.h"

ALightningProjectile::ALightningProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	Bolt = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bolt"));
	RootComponent = Bolt;
	Bolt->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Bolt->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		Bolt->SetStaticMesh(SphereMesh.Object);
	}

	BoltVFX = CreateDefaultSubobject<UNiagaraComponent>(TEXT("BoltVFX"));
	BoltVFX->SetupAttachment(Bolt);
	BoltVFX->SetUsingAbsoluteScale(true); // The bolt mesh is stretched; the effect shouldn't be.
}

void ALightningProjectile::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	// The basic sphere is 100 cm across.
	Bolt->SetWorldScale3D(FVector(BoltSize.X, BoltSize.Y, BoltSize.Y) / 100.f);
}

void ALightningProjectile::Launch(float InSpeed, float InDamage, float InRange, UMaterialInterface* Material)
{
	Speed = FMath::Max(InSpeed, 1.f);
	Damage = InDamage;
	SetLifeSpan(FMath::Max(InRange / Speed, 0.01f));

	if (Material)
	{
		Bolt->SetMaterial(0, Material);
	}
}

void ALightningProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bImpacted || Speed <= 0.f)
	{
		return;
	}

	const FVector Start = GetActorLocation();
	const FVector End = Start + GetActorForwardVector() * Speed * DeltaSeconds;

	FCollisionQueryParams Params(SCENE_QUERY_STAT(LightningProjectile), false, this);
	Params.AddIgnoredActor(GetInstigator());

	FHitResult Hit;
	if (GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_WorldDynamic, FCollisionShape::MakeSphere(HitRadius), Params))
	{
		Impact(Hit);
	}
	else
	{
		SetActorLocation(End);
	}
}

void ALightningProjectile::Impact(const FHitResult& Hit)
{
	bImpacted = true;
	SetActorLocation(Hit.Location);
	Bolt->SetWorldScale3D(FVector(ImpactFlashSize / 100.f));
	SetLifeSpan(ImpactFlashDuration);
	BoltVFX->DeactivateImmediate();

	if (ImpactVFX)
	{
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, Hit.ImpactPoint, Hit.ImpactNormal.Rotation(),
			FVector(ImpactVFXScale), true, true, ENCPoolMethod::AutoRelease);
	}
	if (AActor* HitActor = Hit.GetActor())
	{
		UGameplayStatics::ApplyPointDamage(HitActor, Damage, GetActorForwardVector(), Hit, GetInstigatorController(), this, nullptr);
	}
}
