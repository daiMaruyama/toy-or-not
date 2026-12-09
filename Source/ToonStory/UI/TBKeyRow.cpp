// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBKeyRow.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Input/TBKeyLabels.h"
#include "TBUIText.h"

void UTBKeyRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	ChangeButton->OnClicked.AddDynamic(this, &ThisClass::Clicked);
	ResetButton->OnClicked.AddDynamic(this, &ThisClass::ResetClicked);
}

void UTBKeyRow::Setup(const FText& Label, FName InMappingName)
{
	MappingName = InMappingName;
	KeyLabel->SetText(Label);
	ResetLabel->SetText(TBText::Get(TEXT("Keys.Reset")));
}

void UTBKeyRow::Refresh()
{
	TB::FKeyboardKey Binding;
	const bool bMapped = TB::FindKeyboardKey(GetOwningPlayer(), MappingName, Binding);
	KeyText->SetText(FText::FromString(bMapped ? TB::FormatKey(Binding.Key) : TB::KeyLabel(GetOwningPlayer(), MappingName)));
	ResetButton->SetIsEnabled(bMapped && Binding.Key != Binding.DefaultKey);
}

void UTBKeyRow::FocusButton()
{
	if (ChangeButton)
	{
		ChangeButton->SetKeyboardFocus();
	}
}

FString UTBKeyRow::GetKeyText() const
{
	return KeyText ? KeyText->GetText().ToString() : FString();
}

void UTBKeyRow::ResetClicked()
{
	if (Reset)
	{
		Reset();
	}
}

void UTBKeyRow::Clicked()
{
	if (Pressed)
	{
		Pressed();
	}
}
