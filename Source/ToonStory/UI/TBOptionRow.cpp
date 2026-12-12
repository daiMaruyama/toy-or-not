// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBOptionRow.h"
#include "Components/Button.h"
#include "Components/ComboBoxString.h"
#include "Components/ProgressBar.h"
#include "Components/Slider.h"
#include "Components/TextBlock.h"
#include "ToonStory.h"
#include "UI/TBChoiceItem.h"

void UTBOptionRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (MinusButton) MinusButton->OnClicked.AddDynamic(this, &ThisClass::Decrease);
	if (PlusButton) PlusButton->OnClicked.AddDynamic(this, &ThisClass::Increase);
	if (Slider)
	{
		Slider->OnValueChanged.AddDynamic(this, &ThisClass::SliderMoved);
		Slider->OnMouseCaptureBegin.AddDynamic(this, &ThisClass::SliderGrabbed);
		Slider->OnMouseCaptureEnd.AddDynamic(this, &ThisClass::SliderReleased);
	}
	if (Picker)
	{
		Picker->OnGenerateWidgetEvent.BindDynamic(this, &ThisClass::ChoiceText);
		Picker->OnSelectionChanged.AddDynamic(this, &ThisClass::SelectChoice);
	}
}

void UTBOptionRow::SetLabel(const FText& Label)
{
	if (!OptionLabel->GetText().EqualTo(Label)) OptionLabel->SetText(Label);
}

UWidget* UTBOptionRow::ChoiceText(FString Choice)
{
	if (!ChoiceItemClass)
	{
		// 一覧の行の WBP が未指定。見た目は無いが、文字だけは出す。
		UE_LOG(LogToonStory, Error, TEXT("%s の ChoiceItemClass が未設定"), *GetClass()->GetName());
		auto* Plain = NewObject<UTextBlock>(this);
		Plain->SetText(FText::FromString(Choice));
		return Plain;
	}
	auto* Item = CreateWidget<UTBChoiceItem>(this, ChoiceItemClass);
	Item->SetLabel(Choice);
	return Item;
}

bool UTBOptionRow::IsChoiceOpen() const
{
	return Picker && Picker->IsOpen();
}

void UTBOptionRow::SelectChoice(FString Choice, ESelectInfo::Type)
{
	// Slate also reports a controller's Accept as Direct. Suppress only our own refreshes.
	if (bRefreshing || !Choices || !Select || !Value || Choice == Value()) return;
	const int32 Index = Choices().IndexOfByKey(Choice);
	if (Index != INDEX_NONE)
	{
		Select(Index);
		if (Changed) Changed();
	}
}

void UTBOptionRow::Refresh()
{
	if (VisibleFor) SetVisibility(VisibleFor() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	TGuardValue<bool> Guard(bRefreshing, true);
	if (Picker && Choices && Value)
	{
		const FString Current = Value();
		TArray<FString> Items = Choices();
		// Keep a custom or unsupported current value readable without making it a new selectable setting.
		Items.AddUnique(Current);
		bool bSame = Picker->GetOptionCount() == Items.Num();
		for (int32 I = 0; bSame && I < Items.Num(); ++I) bSame = Picker->GetOptionAtIndex(I) == Items[I];
		if (!bSame)
		{
			Picker->ClearOptions();
			for (const FString& Item : Items) Picker->AddOption(Item);
		}
		Picker->SetIsEnabled(Items.Num() > 1);
		if (Picker->GetSelectedOption() != Current) Picker->SetSelectedOption(Current);
	}
	if (Slider && Fill && !bDragging)
	{
		Slider->SetStepSize(SliderStep > 0.f ? SliderStep : .01f);
		Slider->SetValue(FMath::Clamp(Fill(), 0.f, 1.f));
	}
	RefreshText();
}

void UTBOptionRow::RefreshText()
{
	if (ValueText && Value) ValueText->SetText(FText::FromString(Value()));
	if (TrackFill && Fill)
	{
		const float Fraction = FMath::Clamp(Fill(), 0.f, 1.f);
		if (MinusButton) MinusButton->SetIsEnabled(Fraction > KINDA_SMALL_NUMBER);
		if (PlusButton) PlusButton->SetIsEnabled(Fraction < 1.f - KINDA_SMALL_NUMBER);
		TrackFill->SetPercent(Fraction);
	}
}

void UTBOptionRow::Decrease()
{
	if (Fill) SliderMoved(FMath::Clamp(Fill() - SliderStep, 0.f, 1.f));
}

void UTBOptionRow::Increase()
{
	if (Fill) SliderMoved(FMath::Clamp(Fill() + SliderStep, 0.f, 1.f));
}

void UTBOptionRow::SliderMoved(float Fraction)
{
	if (bRefreshing)
	{
		return;
	}
	if (Slide)
	{
		Slide(Fraction);
	}
	RefreshText();
	// キー操作など、つまんでいないときの変化は、その場で確定する。
	if (!bDragging)
	{
		SliderReleased();
	}
}

void UTBOptionRow::SliderGrabbed()
{
	bDragging = true;
}

void UTBOptionRow::SliderReleased()
{
	bDragging = false;
	if (Released)
	{
		Released();
	}
	if (Changed)
	{
		Changed();
	}
	Refresh();
}
