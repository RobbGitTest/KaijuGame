// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "LightningProjectile.h"
#include "EnemyProjectile.generated.h"

class UPointLightComponent;

/** A big, slow, glowing red ball thrown by enemies. Flies and hits like Heavy's bolts, but is meant to be seen and dodged. */
UCLASS()
class KAIJUGAME_API AEnemyProjectile : public ALightningProjectile
{
	GENERATED_BODY()

public:
	AEnemyProjectile();

	/** Needs a "Color" vector parameter, which gets GlowColor * Glow. Much more glow than this turns the red orange, then yellow. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Look")
	TObjectPtr<UMaterialInterface> GlowMaterial;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Look")
	FLinearColor GlowColor = FLinearColor(1.f, 0.f, 0.f);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile|Look", meta = (ClampMin = "0"))
	float Glow = 0.8f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	TObjectPtr<UPointLightComponent> Light;
};
