// KaijuGame

#include "HealthComponent.h"

#include "GameFramework/Actor.h"

UHealthComponent::UHealthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHealthComponent::BeginPlay()
{
	Super::BeginPlay();
	Health = MaxHealth;
	if (AActor* Owner = GetOwner())
	{
		Owner->OnTakeAnyDamage.AddUniqueDynamic(this, &UHealthComponent::HandleAnyDamage);
	}
}

void UHealthComponent::ChangeHealth(float Delta)
{
	if (IsDepleted())
	{
		return;
	}
	const float OldHealth = Health;
	Health = FMath::Clamp(Health + Delta, 0.f, MaxHealth);
	if (Health == OldHealth)
	{
		return;
	}
	OnHealthChanged.Broadcast(Health, Health - OldHealth);
	if (IsDepleted())
	{
		OnHealthDepleted.Broadcast();
	}
}

void UHealthComponent::ResetHealth()
{
	const float OldHealth = Health;
	Health = MaxHealth;
	OnHealthChanged.Broadcast(Health, Health - OldHealth);
}

void UHealthComponent::HandleAnyDamage(AActor* DamagedActor, float Damage, const UDamageType* DamageType, AController* InstigatedBy, AActor* DamageCauser)
{
	if (Damage > 0.f)
	{
		ChangeHealth(-Damage);
	}
}
