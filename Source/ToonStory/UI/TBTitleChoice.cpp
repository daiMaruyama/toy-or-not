// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBTitleChoice.h"
#include "UI/TBGameViewportClient.h"
#include "Engine/World.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UTBTitleChoice::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// マウス用ボタンがフォーカスを取らない WBP では、外側の選択肢が十字キーの移動先になる。
	SetIsFocusable(!Button->GetIsFocusable() && Button->GetIsEnabled());
	// 毎フレーム調べず、Button の状態が変わったときだけ層を切り替える。
	Button->OnHovered.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnUnhovered.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnPressed.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnReleased.AddDynamic(this, &ThisClass::ButtonStateChanged);
	if (auto* Client = GetWorld() ? Cast<UTBGameViewportClient>(GetWorld()->GetGameViewport()) : nullptr)
		Client->OnMenuFocusModeChanged().AddUObject(this, &ThisClass::ShowFace);
	ShowFace();
}

void UTBTitleChoice::SetCaption(const FText& Text)
{
	for (UTextBlock* Caption : {NormalCaption.Get(), HoverCaption.Get(), PressedCaption.Get(), DisabledCaption.Get()})
	{
		Caption->SetText(Text);
	}
}

void UTBTitleChoice::SetIsEnabled(bool bInIsEnabled)
{
	// 押せなくするのは Button だけ。影は部品の外側なので、元どおり普通に見える。層は Button の中身なので、色あせは Button と一緒にかかる。
	Button->SetIsEnabled(bInIsEnabled);
	SetIsFocusable(!Button->GetIsFocusable() && bInIsEnabled);
	ShowFace();
}

void UTBTitleChoice::ButtonStateChanged()
{
	ShowFace();
}

FReply UTBTitleChoice::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
	if (HasKeyboardFocus() && Event.GetKey() == EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
	{
		if (!Event.IsRepeat() && Button->GetIsEnabled()) Button->OnClicked.Broadcast();
		return FReply::Handled();
	}
	return Super::NativeOnKeyDown(Geometry, Event);
}

void UTBTitleChoice::NativeOnAddedToFocusPath(const FFocusEvent& Event)
{
	Super::NativeOnAddedToFocusPath(Event);
	bFocused = true;
	ShowFace();
}

void UTBTitleChoice::NativeOnRemovedFromFocusPath(const FFocusEvent& Event)
{
	Super::NativeOnRemovedFromFocusPath(Event);
	bFocused = false;
	ShowFace();
}

void UTBTitleChoice::ShowFace()
{
	const auto* Client = GetWorld() ? Cast<UTBGameViewportClient>(GetWorld()->GetGameViewport()) : nullptr;
	const bool bSelected = Client && Client->ShowsMenuFocus() ? bFocused : Button->IsHovered();
	Face = !Button->GetIsEnabled() ? EFace::Disabled : Button->IsPressed() ? EFace::Pressed : bSelected ? EFace::Hover : EFace::Normal;
	auto Show = [this](UWidget* Back, UWidget* Layer, EFace Which)
	{
		const ESlateVisibility Visibility = Face == Which ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		Back->SetVisibility(Visibility);
		Layer->SetVisibility(Visibility);
	};
	Show(NormalBack, NormalLayer, EFace::Normal);
	Show(HoverBack, HoverLayer, EFace::Hover);
	Show(PressedBack, PressedLayer, EFace::Pressed);
	Show(DisabledBack, DisabledLayer, EFace::Disabled);
}
