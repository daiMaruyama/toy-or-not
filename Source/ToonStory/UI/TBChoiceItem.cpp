// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBChoiceItem.h"
#include "Components/TextBlock.h"

void UTBChoiceItem::SetLabel(const FString& Label)
{
	ChoiceLabel->SetText(FText::FromString(Label));
}
