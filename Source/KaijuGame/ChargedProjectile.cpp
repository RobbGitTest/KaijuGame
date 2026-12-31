// KaijuGame

#include "ChargedProjectile.h"

#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "HealthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
	constexpr int32 NumRingSegments = 32;
}

AChargedProjectile::AChargedProjectile()
{
	BoltSize = FVector2D(190.f, 110.f);
	HitRadius = 45.f;
	ImpactFlashSize = 260.f;
	ImpactFlashDuration = 0.1f;

	static ConstructorHelpers::FObjectFinder<UNiagaraSystem> Blast(
		TEXT("/Game/_Dev/Characters/Character_Mech/VFX/Impact/NS_LightningImpact_Blue.NS_LightningImpact_Blue"));
	ImpactVFX = Blast.Object;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Bolt);
	Light->SetUsingAbsoluteScale(true);
	Light->SetLightColor(FLinearColor(0.15f, 0.55f, 1.f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(90.f);
	Light->SetAttenuationRadius(1200.f);
	Light->SetCastShadows(false);
}

void AChargedProjectile::SetBlast(float InRadius, float SizeScale)
{
	BlastRadius = FMath::Max(InRadius, 0.f);
	ImpactFlashSize *= SizeScale;
	Bolt->SetWorldScale3D(Bolt->GetComponentScale() * SizeScale);
	BoltVFX->SetWorldScale3D(BoltVFX->GetComponentScale() * SizeScale);
	Light->SetIntensity(Light->Intensity * SizeScale);
}

void AChargedProjectile::Impact(const FHitResult& Hit)
{
	Super::Impact(Hit); // Flash, effect and full damage to whatever it hit.
	SetLifeSpan(FMath::Max(ImpactFlashDuration, RingDuration));
	BlastTime = 0.f;
	BlastLight = Light->Intensity * ImpactLightBoost;
	Light->SetIntensity(BlastLight);
	Light->SetAttenuationRadius(FMath::Max(Light->AttenuationRadius, BlastRadius * 2.f));
	DamageAround(Hit.Location, Hit.GetActor()); // The centre of the bolt, so just outside the surface.
	StartRing(Hit.Location);
}

void AChargedProjectile::StartRing(const FVector& Center)
{
	if (RingThickness <= 0.f || BlastRadius <= 0.f)
	{
		return;
	}
	// On the ground below the blast, or level with it when there is none in reach.
	RingCenter = Center;
	FHitResult Ground;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ChargedBlastRing), false, this);
	if (GetWorld()->LineTraceSingleByObjectType(Ground, Center, Center - FVector(0.f, 0.f, BlastRadius), FCollisionObjectQueryParams(ECC_WorldStatic), Params))
	{
		RingCenter = Ground.ImpactPoint + FVector(0.f, 0.f, RingThickness * 0.5f);
	}
	for (int32 i = 0; i < NumRingSegments; ++i)
	{
		UStaticMeshComponent* Segment = NewObject<UStaticMeshComponent>(this);
		Segment->SetStaticMesh(Bolt->GetStaticMesh());
		Segment->SetMaterial(0, Bolt->GetMaterial(0));
		Segment->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Segment->SetCastShadow(false);
		Segment->SetUsingAbsoluteLocation(true);
		Segment->SetUsingAbsoluteRotation(true);
		Segment->SetUsingAbsoluteScale(true);
		Segment->SetupAttachment(Bolt);
		Segment->SetWorldLocationAndRotation(RingCenter, FRotator(0.f, 360.f * i / NumRingSegments + 90.f, 0.f));
		Segment->SetWorldScale3D(FVector(0.01f));
		Segment->RegisterComponent();
		RingSegments.Add(Segment);
	}
}

void AChargedProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (BlastTime < 0.f)
	{
		return;
	}
	BlastTime += DeltaSeconds;
	if (BlastTime >= ImpactFlashDuration)
	{
		Bolt->SetVisibility(false);
	}

	const float Alpha = FMath::Clamp(BlastTime / FMath::Max(RingDuration, 0.05f), 0.f, 1.f);
	Light->SetIntensity(BlastLight * FMath::Square(1.f - Alpha));

	// Fast at first, slowing down toward the edge. The segments overlap a little, so the ring looks closed.
	const float Radius = BlastRadius * (1.f - FMath::Square(1.f - Alpha));
	const float Length = 2.f * UE_PI * Radius / NumRingSegments * 1.6f;
	const float Thickness = RingThickness * (1.f - Alpha);
	for (UStaticMeshComponent* Segment : RingSegments)
	{
		// The segment's X axis runs along the ring, so its right side points at the centre.
		Segment->SetWorldLocation(RingCenter - Segment->GetRightVector() * Radius);
		Segment->SetWorldScale3D(FVector(FMath::Max(Length, 1.f), FMath::Max(Thickness, 1.f), FMath::Max(Thickness, 1.f)) / 100.f);
	}
}

void AChargedProjectile::DamageAround(const FVector& Center, const AActor* AlreadyHit)
{
	if (BlastRadius <= 0.f)
	{
		return;
	}
	FCollisionObjectQueryParams Objects;
	Objects.AddObjectTypesToQuery(ECC_Pawn);
	Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
	Objects.AddObjectTypesToQuery(ECC_PhysicsBody);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(ChargedBlast), false, this);
	Params.AddIgnoredActor(GetInstigator());
	Params.AddIgnoredActor(AlreadyHit);

	TArray<FOverlapResult> Overlaps;
	GetWorld()->OverlapMultiByObjectType(Overlaps, Center, FQuat::Identity, Objects, FCollisionShape::MakeSphere(BlastRadius), Params);

	// Distance to the nearest part of each actor. Walls (static world geometry) stop the blast, other enemies don't.
	TMap<AActor*, float> Distances;
	TMap<AActor*, FVector> HitPoints;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		AActor* Actor = Overlap.GetActor();
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		if (!Actor || !Component || !Actor->CanBeDamaged())
		{
			continue;
		}
		FCollisionQueryParams WallParams(SCENE_QUERY_STAT(ChargedBlastWall), false, this);
		WallParams.AddIgnoredActor(Actor);
		if (GetWorld()->LineTraceTestByObjectType(Center, Component->Bounds.Origin, FCollisionObjectQueryParams(ECC_WorldStatic), WallParams))
		{
			continue;
		}
		FVector Closest;
		float Distance = Component->GetClosestPointOnCollision(Center, Closest);
		if (Distance <= 0.f) // The centre is inside it, or it has no simple collision to measure to.
		{
			Distance = Distance < 0.f ? FVector::Dist(Center, Component->Bounds.Origin) : 0.f;
			Closest = Component->Bounds.Origin;
		}
		const float* Nearest = Distances.Find(Actor);
		if (!Nearest || Distance < *Nearest)
		{
			Distances.Add(Actor, FMath::Min(Distance, BlastRadius));
			HitPoints.Add(Actor, Closest);
		}
	}

	for (const TPair<AActor*, float>& Entry : Distances)
	{
		if (IsValid(Entry.Key))
		{
			// Only on things that can lose health, not on every loose prop.
			if (ImpactVFX && Entry.Key->FindComponentByClass<UHealthComponent>())
			{
				const FVector Point = HitPoints[Entry.Key];
				UNiagaraFunctionLibrary::SpawnSystemAtLocation(this, ImpactVFX, Point, (Center - Point).Rotation(),
					FVector(ImpactVFXScale), true, true, ENCPoolMethod::AutoRelease);
			}
			const float Fraction = FMath::Lerp(1.f, EdgeDamageFraction, Entry.Value / BlastRadius);
			UGameplayStatics::ApplyDamage(Entry.Key, Damage * Fraction, GetInstigatorController(), this, nullptr);
		}
	}
}
