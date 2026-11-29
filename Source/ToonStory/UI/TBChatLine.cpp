// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBChatLine.h"
#include "Components/TextBlock.h"

void UTBChatLine::SetLine(const FString& Name, const FString& Message)
{
	if (NameText)
	{
		NameText->SetText(FText::FromString(Name));
	}
	MessageText->SetText(FText::FromString(Message));
}
