// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudControls.h"
#include "ToonStory.h"
#include "Audio/TBMicLevel.h"
#include "Components/Image.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "Input/TBKeyLabels.h"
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

void UTBHudControlsRow::Set(const FTBGuideLine& Line, bool bGamepad)
{
	if (!bLayoutReady) return;
	SetControlsShown(KeyCap, !Line.Key.IsEmpty());
	const bool bMove = Line.Action == TB::Keys::MoveForward;
	const bool bIcon = RowCap.Set(KeyText, Line.Key, bGamepad, bMove);
	FString Label = Line.Text;
	if (bMove && bIcon)
		Label = TBText::GetLanguage() == TEXT("en") ? Line.Text + TEXT(" (") + Line.Key + TEXT(")") : Line.Key + TEXT("で") + Line.Text;
	LabelText->SetText(FText::FromString(Label));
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
	bLayoutReady = RowClass && GuideTitleText && RowBox && HintKeyText && HintText && TalkingPanel && TalkKeyCap && TalkKeyText && TalkingText &&
	    WaveBox && EmotePanel && EmoteTitleText && EmoteBox && GuidePanel && HiddenPanel && HiddenKeyText && HiddenText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s に、BindWidget の部品か RowClass が足りないので、操作ガイドを出さない"), *GetClass()->GetName());
	}
	SetVisibility(ESlateVisibility::Collapsed);
}

// 前のフレームに描いた位置を使う。板の大きさは WBP が決めたものを、そのまま読む。
TArray<FBox2D> UTBHudControls::GetShownAreas() const
{
	TArray<FBox2D> Areas;
	if (!bLayoutReady || !IsVisible()) return Areas;
	const FGeometry& Root = GetCachedGeometry();
	for (const UWidget* Panel : {TalkingPanel.Get(), GuidePanel.Get(), HiddenPanel.Get()})
	{
		const FGeometry& Geometry = Panel->GetCachedGeometry();
		if (!Panel->IsVisible() || Geometry.GetLocalSize().X <= 0) continue;
		Areas.Emplace(Root.AbsoluteToLocal(Geometry.LocalToAbsolute(FVector2D::ZeroVector)),
		              Root.AbsoluteToLocal(Geometry.LocalToAbsolute(Geometry.GetLocalSize())));
	}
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
		if (bUsed) Cast<UTBHudControlsRow>(Child)->Set(Lines[Index], Shown.bGamepad);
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
		HintCap.Set(HintKeyText, View.ToggleKey, View.bGamepad);
		HintText->SetText(TBText::Get(TEXT("Guide.Hide")));
		HiddenCap.Set(HiddenKeyText, View.ToggleKey, View.bGamepad);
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
	if (bForce) TalkCap.Set(TalkKeyText, Shown.TalkKey, Shown.bGamepad);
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
