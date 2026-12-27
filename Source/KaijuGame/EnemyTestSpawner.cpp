// KaijuGame

#include "EnemyTestSpawner.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/TextBlock.h"
#include "EnemyBull.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"

namespace
{
	const FLinearColor BackgroundColor(0.f, 0.f, 0.f, 0.5f);
	constexpr float FlashDuration = 0.25f;
}

// --- HUD line ------------------------------------------------------------------------------

TSharedRef<SWidget> UEnemyTestSpawnerWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		Background = WidgetTree->ConstructWidget<UBorder>();
		Background->SetPadding(FMargin(14.f, 8.f));
		Background->SetBrushColor(BackgroundColor);
		WidgetTree->RootWidget = Background;

		Text = WidgetTree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = 16;
		Text->SetFont(Font);
		Text->SetText(FText::FromString(CurrentLine));
		Background->SetContent(Text);
	}
	return Super::RebuildWidget();
}

void UEnemyTestSpawnerWidget::SetLine(const FString& Line)
{
	if (Line != CurrentLine)
	{
		CurrentLine = Line;
		if (Text)
		{
			Text->SetText(FText::FromString(Line));
		}
	}
}

void UEnemyTestSpawnerWidget::Flash(bool bSpawned)
{
	FlashColor = bSpawned ? FLinearColor(0.1f, 0.8f, 0.2f, 0.9f) : FLinearColor(0.9f, 0.05f, 0.03f, 0.9f);
	FlashLeft = FlashDuration;
}

void UEnemyTestSpawnerWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (Background && FlashLeft > 0.f)
	{
		FlashLeft = FMath::Max(FlashLeft - InDeltaTime, 0.f);
		Background->SetBrushColor(FMath::Lerp(BackgroundColor, FlashColor, FlashLeft / FlashDuration));
	}
}

// --- Spawner -------------------------------------------------------------------------------

UEnemyTestSpawner::UEnemyTestSpawner()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false; // Until a player controls the owner.
	EnemyClass = AEnemyBull::StaticClass();
}

void UEnemyTestSpawner::SetupInput(UInputComponent* Input)
{
#if !UE_BUILD_SHIPPING
	const APawn* Pawn = Cast<APawn>(GetOwner());
	APlayerController* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
	if (!Input || !PC || !PC->IsLocalController())
	{
		return;
	}
	Input->BindKey(EKeys::One, IE_Pressed, this, &UEnemyTestSpawner::SpawnPressed);
	Input->BindKey(EKeys::Gamepad_LeftTrigger, IE_Pressed, this, &UEnemyTestSpawner::SpawnPressed);

	if (!Widget)
	{
		Widget = CreateWidget<UEnemyTestSpawnerWidget>(PC, UEnemyTestSpawnerWidget::StaticClass());
		Widget->SetVisibility(ESlateVisibility::HitTestInvisible);
		Widget->AddToViewport();
		// Top right corner. The position has to come first: setting it resets the anchors.
		Widget->SetPositionInViewport(FVector2D(-30.f, 30.f), false);
		Widget->SetAnchorsInViewport(FAnchors(1.f, 0.f));
		Widget->SetAlignmentInViewport(FVector2D(1.f, 0.f));
	}
	SetComponentTickEnabled(true);
#endif
}

void UEnemyTestSpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Widget)
	{
		Widget->RemoveFromParent();
		Widget = nullptr;
	}
	Super::EndPlay(EndPlayReason);
}

void UEnemyTestSpawner::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (Widget)
	{
		const FString Name = EnemyClass ? EnemyClass.GetDefaultObject()->DisplayName.ToString() : FString(TEXT("ENEMY"));
		Widget->SetLine(FString::Printf(TEXT("[1 / LT]  SPAWN %s   %d / %d"), *Name, CountAlive(), MaxAlive));
	}
}

int32 UEnemyTestSpawner::CountAlive()
{
	Spawned.RemoveAllSwap([](const TWeakObjectPtr<AEnemyCharacter>& Enemy)
	{
		return !Enemy.IsValid() || Enemy->GetState() == EEnemyState::Dead;
	});
	return Spawned.Num();
}

void UEnemyTestSpawner::SpawnPressed()
{
	const bool bSpawned = SpawnEnemy() != nullptr;
	if (Widget)
	{
		Widget->Flash(bSpawned);
	}
}

AEnemyCharacter* UEnemyTestSpawner::SpawnEnemy()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn || !EnemyClass || CountAlive() >= MaxAlive)
	{
		return nullptr;
	}

	const FVector Origin = Pawn->GetActorLocation();
	const float ViewYaw = Pawn->GetControlRotation().Yaw;
	const float HalfHeight = EnemyClass.GetDefaultObject()->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();

	FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(EnemyTestSpawn), false, Pawn);
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;

	// Try random spots until one has ground and room.
	for (int32 Try = 0; Try < 20; ++Try)
	{
		const FRotator Direction(0.f, ViewYaw + FMath::FRandRange(-HalfAngle, HalfAngle), 0.f);
		const FVector Spot = Origin + Direction.Vector() * FMath::FRandRange(MinDistance, FMath::Max(MinDistance, MaxDistance));

		FHitResult Ground;
		if (!GetWorld()->LineTraceSingleByObjectType(Ground, Spot + FVector(0.f, 0.f, 1000.f), Spot - FVector(0.f, 0.f, 5000.f),
				FCollisionObjectQueryParams(ECC_WorldStatic), TraceParams)
			|| Ground.ImpactNormal.Z < 0.8f)
		{
			continue;
		}

		const FVector Location = Ground.ImpactPoint + FVector(0.f, 0.f, HalfHeight + 5.f);
		const FRotator FacePlayer(0.f, (Origin - Location).Rotation().Yaw, 0.f);
		if (AEnemyCharacter* Enemy = GetWorld()->SpawnActor<AEnemyCharacter>(EnemyClass, Location, FacePlayer, SpawnParams))
		{
			Spawned.Add(Enemy);
			return Enemy;
		}
	}
	return nullptr;
}
