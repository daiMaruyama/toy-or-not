// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "Components/Border.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/TextBlock.h"
#include "Engine/Font.h"
#include "Misc/Paths.h"

// 操作ガイド専用。設定欄やキー割り当ての値は、元のキー名のまま使う。
struct FTBKeyCap
{
	bool Set(UTextBlock* Text, const FString& Key, bool bGamepad, bool bMovement = false)
	{
		Text->SetText(FText::FromString(Key));
		const FGlyph* Glyph = bGamepad ? Lookup(bMovement ? FString(TEXT("LS")) : Key) : nullptr;
		const auto Font = Glyph ? Typeface(Glyph->Family) : nullptr;
		if (!Font) Glyph = nullptr;
		if (!Icon.IsValid())
		{
			if (!Glyph) return false;
			Cap = Cast<UBorder>(Text->GetParent());
			if (!Cap.IsValid()) return false;
			Padding = Cap->GetPadding();
			Tint = Cap->GetBrushColor();
			auto* Layers = NewObject<UOverlay>(Cap.Get());
			Icon = NewObject<UTextBlock>(Layers);
			auto* Layer = Layers->AddChildToOverlay(Icon.Get());
			Layer->SetHorizontalAlignment(HAlign_Center);
			Layer->SetVerticalAlignment(VAlign_Center);
			auto* Caption = Layers->AddChildToOverlay(Text);
			Caption->SetHorizontalAlignment(HAlign_Center);
			Caption->SetVerticalAlignment(VAlign_Center);
			Cap->SetContent(Layers);
		}
		Cap->SetBrushColor(Glyph ? FLinearColor::Transparent : Tint);
		Cap->SetPadding(Glyph ? FMargin(0.f) : Padding);
		// フォントの十字キーは単色なので、方向を示す矢印は WBP の文字を重ねる。
		const bool bArrow = Key.Len() == 1 && FCString::Strchr(TEXT("↑↓←→"), Key[0]);
		Text->SetVisibility(Glyph && !bArrow ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
		Icon->SetVisibility(Glyph ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (!Glyph) return false;
		// LB・RB は図柄が横長。上下の余白を除き、拡大描画せずに行の高さまでフォントを大きくする。
		const float Size = Text->GetFont().Size;
		const bool bBumper = Key == TEXT("LB") || Key == TEXT("RB");
		const FMargin Inset = bBumper ? FMargin(0.f, -2.70f * Size, 0.f, -1.69f * Size)
		                               : FMargin(0.f, -1.52f * Size, 0.f, -1.10f * Size);
		CastChecked<UOverlaySlot>(Icon->Slot)->SetPadding(Inset);
		Icon->SetFont(FSlateFontInfo(Font, Size * (bBumper ? 4.33f : 3.15f)));
		Icon->SetColorAndOpacity(Cap->Background.TintColor);
		Icon->SetText(FText::AsCultureInvariant(FString::Chr(Glyph->Code)));
		return true;
	}

private:
	static TSharedPtr<const FCompositeFont> Typeface(const TCHAR* Family)
	{
		static TMap<FString, TSharedPtr<FCompositeFont>> Fonts;
		if (const auto* Cached = Fonts.Find(Family)) return *Cached;
		auto& Font = Fonts.Add(Family);
		const FString Path = FPaths::ProjectDir() / TEXT("Resources/InputPrompts") / FString::Printf(TEXT("kenney_input_%s.ttf"), Family);
		if (!FPaths::FileExists(Path)) return nullptr;
		Font = MakeShared<FCompositeFont>();
		Font->DefaultTypeface.Fonts.Emplace(TEXT("Regular"), Path, EFontHinting::Default, EFontLoadingPolicy::LazyLoad);
		return Font;
	}

	// Kenney Input Prompts 1.5A の各フォントに付属する *_map.txt の符号位置。
	struct FGlyph { const TCHAR* Family; TCHAR Code; };
	static const FGlyph* Lookup(const FString& Key)
	{
		constexpr auto Xbox = TEXT("xbox_series");
		constexpr auto PS = TEXT("playstation_series");
		constexpr auto Switch = TEXT("nintendo_switch");
		static const TMap<FString, FGlyph> Table = {
		    {TEXT("A"), {Xbox, 0xE004}}, {TEXT("B"), {Xbox, 0xE006}}, {TEXT("X"), {Xbox, 0xE01E}}, {TEXT("Y"), {Xbox, 0xE020}},
		    {TEXT("LB"), {Xbox, 0xE043}}, {TEXT("LT"), {Xbox, 0xE047}}, {TEXT("RB"), {Xbox, 0xE049}}, {TEXT("RT"), {Xbox, 0xE04D}},
		    {TEXT("↑"), {Xbox, 0xE035}}, {TEXT("↓"), {Xbox, 0xE024}}, {TEXT("←"), {Xbox, 0xE028}}, {TEXT("→"), {Xbox, 0xE02B}},
		    {TEXT("LS"), {Xbox, 0xE04F}}, {TEXT("RS"), {Xbox, 0xE057}}, {TEXT("LSB"), {Xbox, 0xE053}}, {TEXT("RSB"), {Xbox, 0xE05B}},
		    {TEXT("−"), {Switch, 0xE00C}}, {TEXT("+"), {Switch, 0xE00E}},
		    {TEXT("L"), {Switch, 0xE00A}}, {TEXT("R"), {Switch, 0xE010}}, {TEXT("ZL"), {Switch, 0xE01C}}, {TEXT("ZR"), {Switch, 0xE01E}},
		    {TEXT("L1"), {PS, 0xE078}}, {TEXT("L2"), {PS, 0xE07C}}, {TEXT("R1"), {PS, 0xE080}}, {TEXT("R2"), {PS, 0xE084}},
		    {TEXT("×"), {PS, 0xE04B}}, {TEXT("○"), {PS, 0xE041}}, {TEXT("△"), {PS, 0xE053}}, {TEXT("□"), {PS, 0xE051}},
		    {TEXT("L3"), {PS, 0xE04D}}, {TEXT("R3"), {PS, 0xE04F}},
		};
		return Table.Find(Key);
	}
	TWeakObjectPtr<UBorder> Cap;
	TWeakObjectPtr<UTextBlock> Icon;
	FMargin Padding;
	FLinearColor Tint;
};
