// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHelpBadge.h"
#include "Components/TextBlock.h"

void UTBHelpBadge::SetNumber(int32 Number)
{
	NumberText->SetText(FText::AsCultureInvariant(FString::Printf(TEXT("%02d"), Number)));
}

void UTBHelpBadge::SetCaption(const FText& Text)
{
	CaptionText->SetText(Text);
}
