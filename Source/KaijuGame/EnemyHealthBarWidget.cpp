// KaijuGame

#include "EnemyHealthBarWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"

namespace
{
	UTextBlock* MakeText(UWidgetTree* Tree, int32 FontSize)
	{
		UTextBlock* Text = Tree->ConstructWidget<UTextBlock>();
		FSlateFontInfo Font = Text->GetFont();
		Font.Size = FontSize;
		Text->SetFont(Font);
		Text->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		Text->SetShadowOffset(FVector2D(1.f, 1.f));
		Text->SetShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
		return Text;
	}
}

TSharedRef<SWidget> UEnemyHealthBarWidget::RebuildWidget()
{
	if (WidgetTree && !WidgetTree->RootWidget)
	{
		UVerticalBox* Root = WidgetTree->ConstructWidget<UVerticalBox>();
		WidgetTree->RootWidget = Root;

		NameText = MakeText(WidgetTree, 12);
		Root->AddChildToVerticalBox(NameText)->SetHorizontalAlignment(HAlign_Center);

		USizeBox* BarBox = WidgetTree->ConstructWidget<USizeBox>();
		BarBox->SetWidthOverride(220.f);
		BarBox->SetHeightOverride(20.f);
		Root->AddChildToVerticalBox(BarBox)->SetHorizontalAlignment(HAlign_Center);

		UOverlay* Stack = WidgetTree->ConstructWidget<UOverlay>();
		BarBox->AddChild(Stack);

		HealthBar = WidgetTree->ConstructWidget<UProgressBar>();
		HealthBar->SetFillColorAndOpacity(BarColor);
		UOverlaySlot* BarSlot = Stack->AddChildToOverlay(HealthBar);
		BarSlot->SetHorizontalAlignment(HAlign_Fill);
		BarSlot->SetVerticalAlignment(VAlign_Fill);

		HealthText = MakeText(WidgetTree, 10);
		UOverlaySlot* TextSlot = Stack->AddChildToOverlay(HealthText);
		TextSlot->SetHorizontalAlignment(HAlign_Center);
		TextSlot->SetVerticalAlignment(VAlign_Center);

		Refresh();
	}
	return Super::RebuildWidget();
}

void UEnemyHealthBarWidget::SetEnemyName(const FText& InName)
{
	EnemyName = InName;
	Refresh();
}

void UEnemyHealthBarWidget::SetHealth(float InHealth, float InMaxHealth)
{
	Health = InHealth;
	MaxHealth = InMaxHealth;
	Refresh();
}

void UEnemyHealthBarWidget::Refresh()
{
	if (NameText)
	{
		NameText->SetText(EnemyName);
	}
	if (HealthBar)
	{
		HealthBar->SetPercent(MaxHealth > 0.f ? Health / MaxHealth : 0.f);
	}
	if (HealthText)
	{
		// Round up so a living enemy never reads 0.
		HealthText->SetText(FText::FromString(FString::Printf(TEXT("%d / %d"), FMath::CeilToInt(Health), FMath::CeilToInt(MaxHealth))));
	}
}
