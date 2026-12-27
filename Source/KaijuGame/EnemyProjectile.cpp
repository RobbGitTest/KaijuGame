// KaijuGame

#include "EnemyProjectile.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

AEnemyProjectile::AEnemyProjectile()
{
	BoltSize = FVector2D(130.f, 100.f);
	HitRadius = 45.f;
	ImpactFlashSize = 180.f;
	ImpactFlashDuration = 0.12f;

	static ConstructorHelpers::FObjectFinder<UMaterialInterface> Material(TEXT("/Game/_Dev/Characters/Character_Mech/VFX/M_LightningBolt.M_LightningBolt"));
	GlowMaterial = Material.Object;

	Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
	Light->SetupAttachment(Bolt);
	Light->SetUsingAbsoluteScale(true);
	Light->SetLightColor(FLinearColor(1.f, 0.05f, 0.03f));
	Light->SetIntensityUnits(ELightUnits::Candelas);
	Light->SetIntensity(400.f);
	Light->SetAttenuationRadius(900.f);
	Light->SetCastShadows(false);
}

void AEnemyProjectile::BeginPlay()
{
	Super::BeginPlay();
	if (GlowMaterial)
	{
		UMaterialInstanceDynamic* MID = Bolt->CreateDynamicMaterialInstance(0, GlowMaterial);
		MID->SetVectorParameterValue(TEXT("Color"), GlowColor * Glow);
	}
}
