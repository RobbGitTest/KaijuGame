// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "HeavyHUDWidget.generated.h"

class UProgressBar;
class UTextBlock;
class UWidget;
class UHeavyMovementComponent;

/**
 * Base class for Heavy's HUD (WBP_HeavyHUD). Drives the fuel and health bars from the owning pawn's
 * UHeavyMovementComponent and UHealthComponent every frame. Layout and styling live in the Widget Blueprint.
 */
UCLASS(Abstract)
class KAIJUGAME_API UHeavyHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Progress bar named "FuelBar" in the Widget Blueprint. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|HUD", meta = (BindWidget))
	TObjectPtr<UProgressBar> FuelBar;

	/** Optional progress bar named "HealthBar": the owning pawn's UHealthComponent. Its colors come from the Widget Blueprint. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|HUD", meta = (BindWidgetOptional))
	TObjectPtr<UProgressBar> HealthBar;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD")
	FLinearColor FuelColor = FLinearColor(0.1f, 0.6f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD")
	FLinearColor ThrustingColor = FLinearColor(0.4f, 0.9f, 1.f);

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD")
	FLinearColor LowFuelColor = FLinearColor(1.f, 0.25f, 0.1f);

	/** Below this fraction the bar turns LowFuelColor. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD", meta = (ClampMin = "0", ClampMax = "1"))
	float LowFuelThreshold = 0.25f;

	/** Pulses per second while the tank is exhausted (no running, dashing or thrusting until it recovers). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD", meta = (ClampMin = "0"))
	float ExhaustedPulseRate = 4.f;

	/** The fuel bar's background image pulses between its own tint and this color while exhausted. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD")
	FLinearColor ExhaustedBackgroundColor = FLinearColor(1.f, 0.05f, 0.03f);

	/** Optional reticle named "LockOnMarker" (inside a Canvas Panel). Moved over the lock-on target; hidden when unlocked. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|HUD", meta = (BindWidgetOptional))
	TObjectPtr<UWidget> LockOnMarker;

	/** Optional text named "SpeedText": horizontal speed readout, for tuning movement. */
	UPROPERTY(BlueprintReadOnly, Category = "Heavy|HUD", meta = (BindWidgetOptional))
	TObjectPtr<UTextBlock> SpeedText;

	/** Show speed in km/h (true) or m/s (false). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Heavy|HUD")
	bool bSpeedInKmh = true;

	UFUNCTION(BlueprintPure, Category = "Heavy|HUD")
	UHeavyMovementComponent* GetHeavyMovement() const;

protected:
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	void UpdateLockOnMarker();
	void UpdateHealthBar();
	void SetFuelBackgroundTint(const FSlateColor& Tint);

	/** The background tint set in the Widget Blueprint, restored when exhaustion ends. */
	FSlateColor DefaultFuelBackground;
	bool bFuelBackgroundPulsing = false;
};
