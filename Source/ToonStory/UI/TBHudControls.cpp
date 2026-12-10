// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudControls.h"
#include "ToonStory.h"
#include "Audio/TBMicLevel.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBUIText.h"

namespace
{
	void SetControlsShown(UWidget* Widget, bool bShown)
	{
		const ESlateVisibility Wanted = bShown ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}
}

void UTBHudControlsRow::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = KeyCap && KeyText && LabelText && HoldText;
	if (!bLayoutReady) UE_LOG(LogToonStory, Error, TEXT("WBP_HudControlsRow に、BindWidget の部品が足りないので、行を出さない"));
}

void UTBHudControlsRow::Set(const FTBGuideLine& Line)
{
	if (!bLayoutReady) return;
	SetControlsShown(KeyCap, !Line.Key.IsEmpty());
	KeyText->SetText(FText::FromString(Line.Key));
	LabelText->SetText(FText::FromString(Line.Text));
	HoldText->SetText(TBText::Get(TEXT("Guide.Hold")));
	SetControlsShown(HoldText, Line.bHold);
	SetRenderOpacity(Line.bDim ? DimOpacity : 1.f);
}

UTBHudControls* UTBHudControls::Create(APlayerController* Owner, bool bLobby)
{
	const TCHAR* Path = bLobby ? TEXT("/Game/UI/Designer/WBP_HudLobbyControls.WBP_HudLobbyControls_C")
	                           : TEXT("/Game/UI/Designer/WBP_HudControls.WBP_HudControls_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudControls>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、操作ガイドを出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudControls>(Owner, WidgetClass) : nullptr;
}

void UTBHudControls::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = RowClass && GuideTitleText && RowBox && HintKeyText && HintText && TalkKeyCap && TalkKeyText && TalkingText &&
	    WaveBox && EmotePanel && EmoteTitleText && EmoteBox && GuidePanel && HiddenPanel && HiddenKeyText && HiddenText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s に、BindWidget の部品か RowClass が足りないので、操作ガイドを出さない"), *GetClass()->GetName());
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

// 前のフレームに描いた位置を使う。マイク表示は板そのものを部品に持たないので、中身の範囲を少し広げて板とみなす。
TArray<FBox2D> UTBHudControls::GetShownAreas() const
{
	TArray<FBox2D> Areas;
	if (!bLayoutReady || !IsVisible()) return Areas;
	const FGeometry& Root = GetCachedGeometry();
	auto AreaOf = [&Root](const UWidget* Widget)
	{
		const FGeometry& Geometry = Widget->GetCachedGeometry();
		return FBox2D(Root.AbsoluteToLocal(Geometry.LocalToAbsolute(FVector2D::ZeroVector)),
		              Root.AbsoluteToLocal(Geometry.LocalToAbsolute(Geometry.GetLocalSize())));
	};
	for (const UWidget* Panel : {GuidePanel.Get(), HiddenPanel.Get(), EmotePanel.Get()})
	{
		if (Panel->IsVisible() && Panel->GetCachedGeometry().GetLocalSize().X > 0) Areas.Add(AreaOf(Panel));
	}
	FBox2D Mic(ForceInit);
	for (const UWidget* Part : {TalkKeyCap.Get(), static_cast<UWidget*>(TalkingText.Get()), static_cast<UWidget*>(WaveBox.Get())})
	{
		if (Part->IsVisible() && Part->GetCachedGeometry().GetLocalSize().X > 0) Mic += AreaOf(Part);
	}
	if (Mic.bIsValid) Areas.Add(Mic.ExpandBy(FVector2D(40.f, 12.f)));
	return Areas;
}

// 行の部品は足りない分だけ作り、使い回す。余った分は隠す。
void UTBHudControls::Fill(UPanelWidget* Box, const TArray<FTBGuideLine>& Lines, TSubclassOf<UTBHudControlsRow> Class)
{
	while (Box->GetChildrenCount() < Lines.Num())
	{
		UTBHudControlsRow* Row = CreateWidget<UTBHudControlsRow>(this, Class);
		if (!Row) break;
		Box->AddChild(Row);
	}
	for (int32 Index = 0; Index < Box->GetChildrenCount(); ++Index)
	{
		UWidget* Child = Box->GetChildAt(Index);
		const bool bUsed = Lines.IsValidIndex(Index);
		SetControlsShown(Child, bUsed);
		if (bUsed) Cast<UTBHudControlsRow>(Child)->Set(Lines[Index]);
	}
}

void UTBHudControls::Show(const FTBGuideView& View)
{
	if (!bLayoutReady) return;
	SetControlsShown(this, true);
	VoiceLevel = View.VoiceLevel;
	const bool bRefresh = !bHasShown || !(Shown == View);
	// 毎フレーム呼ばれるので、変わったときだけ入れ直す。言語やキーの割り当てが変われば、行の文字が変わって入れ直しになる。
	if (bRefresh)
	{
		Shown = View;
		bHasShown = true;
		GuideTitleText->SetText(TBText::Get(TEXT("Guide.Title")));
		Fill(RowBox, View.Lines, RowClass);
		Fill(EmoteBox, View.Emotes, EmoteClass ? EmoteClass : RowClass);
		SetControlsShown(EmotePanel, !View.Emotes.IsEmpty());
		EmoteTitleText->SetText(TBText::Get(TEXT("Guide.Emote")));
		SetControlsShown(GuidePanel, !View.bHidden);
		SetControlsShown(HiddenPanel, View.bHidden);
		HintKeyText->SetText(FText::FromString(View.ToggleKey));
		HintText->SetText(TBText::Get(TEXT("Guide.Hide")));
		HiddenKeyText->SetText(FText::FromString(View.ToggleKey));
		HiddenText->SetText(TBText::Get(TEXT("Guide.Show")));
	}
	UpdateMic(bRefresh);
}

// 声を送っていて、PTTなら押している間、オープンマイクなら音量が送る大きさを超えているときに、波を話している色にする。
void UTBHudControls::UpdateMic(bool bForce)
{
	const bool bNow = Shown.bTalking && (!Shown.bOpenMic || VoiceLevel.Get(0.f) > TB::VoiceSendThreshold());
	if (!bForce && bNow == bSpeaking) return;
	bSpeaking = bNow;
	SetControlsShown(TalkKeyCap, !Shown.bOpenMic && !Shown.bMicMuted);
	TalkKeyText->SetText(FText::FromString(Shown.TalkKey));
	const TCHAR* Label = Shown.bOpenMic ? TEXT("Guide.OpenMic") : bSpeaking ? TEXT("Guide.Talking") : TEXT("Guide.PushToTalk");
	TalkingText->SetText(TBText::Get(Shown.bMicMuted ? TEXT("Guide.MicMuted") : Label));
	for (int32 Index = 0; Index < WaveBox->GetChildrenCount(); ++Index)
	{
		if (auto* Bar = Cast<UImage>(WaveBox->GetChildAt(Index))) Bar->SetColorAndOpacity(bSpeaking ? SpeakingColor : QuietColor);
	}
}

void UTBHudControls::Hide()
{
	SetControlsShown(this, false);
}

// 約70msごとに今の音量を右端へ足して流す。音量が取れないときや声を送っていないときは、すぐ平らにする。
void UTBHudControls::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bLayoutReady || !bHasShown) return;
	const int32 Count = WaveBox->GetChildrenCount();
	WaveLevels.SetNumZeroed(Count);
	const float Level = Shown.bTalking ? VoiceLevel.Get(0.f) : 0.f;
	if (!Shown.bTalking || !VoiceLevel.IsSet())
	{
		for (float& Past : WaveLevels) Past = 0.f;
	}
	else if (Count > 0 && (WaveTime += InDeltaTime) >= .07f)
	{
		WaveTime = 0.f;
		WaveLevels.RemoveAt(0);
		WaveLevels.Add(Level > TB::VoiceSendThreshold() ? Level : 0.f);
	}
	for (int32 Index = 0; Index < Count; ++Index)
	{
		const float Scale = FMath::Lerp(QuietScale, 1.f, FMath::Pow(WaveLevels[Index], .8f));
		WaveBox->GetChildAt(Index)->SetRenderScale(FVector2D(1.f, Scale));
	}
}
