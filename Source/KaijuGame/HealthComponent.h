// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "HealthComponent.generated.h"

class AController;
class UDamageType;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FHealthChangedEvent, float, NewHealth, float, Delta);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FHealthDepletedEvent);

/**
 * Hit points for any actor (Heavy, target dummies, kaiju later). Listens to the owner's standard Unreal damage
 * (UGameplayStatics::ApplyDamage and friends), so attackers don't need to know about this component.
 */
UCLASS(ClassGroup = (Heavy), meta = (BlueprintSpawnableComponent))
class KAIJUGAME_API UHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UHealthComponent();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Health", meta = (ClampMin = "1"))
	float MaxHealth = 100.f;

	/** Adds Delta hit points (negative = damage), clamped to 0..MaxHealth. Does nothing once health is depleted. */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void ChangeHealth(float Delta);

	/** Back to full health, also after it was depleted (respawning). */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void ResetHealth();

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealth() const { return Health; }

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const { return MaxHealth > 0.f ? Health / MaxHealth : 0.f; }

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDepleted() const { return Health <= 0.f; }

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FHealthChangedEvent OnHealthChanged;

	/** Fired once when health reaches 0. */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FHealthDepletedEvent OnHealthDepleted;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION()
	void HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser);

	float Health = 100.f;
};
