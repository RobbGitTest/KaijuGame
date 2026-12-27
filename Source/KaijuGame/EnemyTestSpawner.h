// KaijuGame

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/ActorComponent.h"
#include "EnemyTestSpawner.generated.h"

class AEnemyCharacter;
class UBorder;
class UInputComponent;
class UTextBlock;

/** HUD line for UEnemyTestSpawner: "[1 / LT]  SPAWN BULL   3 / 20". Lights up on every press. Built in code, no Widget Blueprint. */
UCLASS()
class KAIJUGAME_API UEnemyTestSpawnerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetLine(const FString& Line);

	/** Green for a spawn, red if nothing could be spawned. */
	void Flash(bool bSpawned);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UBorder> Background;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> Text;

	FString CurrentLine;
	FLinearColor FlashColor = FLinearColor::Black;
	float FlashLeft = 0.f;
};

/**
 * TESTING ONLY: every press of 1 or the left trigger drops another enemy in front of the player. Also works in Shipping builds, so shared demos have something to fight.
 * To get rid of it, delete this file pair and the EnemySpawner lines in AHeavyCharacter.
 */
UCLASS(ClassGroup = (Heavy))
class KAIJUGAME_API UEnemyTestSpawner : public UActorComponent
{
	GENERATED_BODY()

public:
	UEnemyTestSpawner();

	/** Called by the owner when it gets its input. */
	void SetupInput(UInputComponent* Input);

	/** Spawns one enemy on free ground in front of the player. Returns null if there is no room or MaxAlive is reached. */
	UFUNCTION(BlueprintCallable, Category = "Testing")
	AEnemyCharacter* SpawnEnemy();

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Testing")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	/** Living enemies from this spawner at the same time. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Testing", meta = (ClampMin = "1"))
	int32 MaxAlive = 20;

	/** They appear between these distances from the player... */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Testing", meta = (ClampMin = "0", Units = "cm"))
	float MinDistance = 1500.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Testing", meta = (ClampMin = "0", Units = "cm"))
	float MaxDistance = 3000.f;

	/** ...and up to this angle to either side of where the camera looks. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Testing", meta = (ClampMin = "0", ClampMax = "180", Units = "deg"))
	float HalfAngle = 40.f;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void SpawnPressed();
	int32 CountAlive();

	TArray<TWeakObjectPtr<AEnemyCharacter>> Spawned;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyTestSpawnerWidget> Widget;
};
