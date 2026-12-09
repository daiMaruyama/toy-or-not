// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBTitleChoice.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"

void UTBTitleChoice::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	// 毎フレーム調べず、Button の状態が変わったときだけ層を切り替える。
	Button->OnHovered.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnUnhovered.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnPressed.AddDynamic(this, &ThisClass::ButtonStateChanged);
	Button->OnReleased.AddDynamic(this, &ThisClass::ButtonStateChanged);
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
	ShowFace();
}

void UTBTitleChoice::ButtonStateChanged()
{
	ShowFace();
}

void UTBTitleChoice::ShowFace()
{
	// Slate のボタンと同じ優先順位: 押せない、押している、カーソルが乗っている、の順。
	Face = !Button->GetIsEnabled() ? EFace::Disabled : Button->IsPressed() ? EFace::Pressed : Button->IsHovered() ? EFace::Hover : EFace::Normal;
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
