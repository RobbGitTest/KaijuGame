// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "EnemyHealthBarWidget.generated.h"

class UProgressBar;
class UTextBlock;

/**
 * Name, health bar and "72 / 100" readout that floats over an enemy (used through a screen-space UWidgetComponent).
 * The layout is built in code, so it needs no Widget Blueprint.
 */
UCLASS()
class KAIJUGAME_API UEnemyHealthBarWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Enemy|Health")
	void SetEnemyName(const FText& InName);

	UFUNCTION(BlueprintCallable, Category = "Enemy|Health")
	void SetHealth(float InHealth, float InMaxHealth);

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Enemy|Health")
	FLinearColor BarColor = FLinearColor(0.9f, 0.05f, 0.03f);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;

private:
	void Refresh();

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> NameText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> HealthText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> HealthBar;

	FText EnemyName;
	float Health = 100.f;
	float MaxHealth = 100.f;
};
