// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBPaperButtonWidget.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UTBPaperButton::SetCaption(const FText& Text)
{
	Caption->SetText(Text);
	if (SelectedCaption)
	{
		SelectedCaption->SetText(Text);
	}
	if (SelectedDisabledCaption)
	{
		SelectedDisabledCaption->SetText(Text);
	}
}

FText UTBPaperButton::GetCaption() const
{
	return Caption->GetText();
}

void UTBPaperButton::SetSelected(bool bSelected)
{
	bSelectedState = bSelected;
	const bool bEnabled = Button->GetIsEnabled();
	if (SelectedLayer)
	{
		SelectedLayer->SetVisibility(bSelected && bEnabled ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (SelectedDisabledLayer)
	{
		SelectedDisabledLayer->SetVisibility(bSelected && !bEnabled ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
}
