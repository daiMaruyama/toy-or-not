// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBChoiceItem.h"
#include "Components/TextBlock.h"

void UTBChoiceItem::SetLabel(const FString& Label)
{
	ChoiceLabel->SetText(FText::FromString(Label));
}
