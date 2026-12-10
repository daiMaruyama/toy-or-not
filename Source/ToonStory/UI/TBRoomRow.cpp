// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBRoomRow.h"
#include "Components/TextBlock.h"

void UTBRoomRow::SetLabel(const FText& Text)
{
	Caption->SetText(Text);
}
