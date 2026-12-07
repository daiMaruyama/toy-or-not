// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBHudControls.h"
#include "ToonStory.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBUIText.h"

namespace
{
	void SetGuideShown(UWidget* Widget, bool bShown)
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
	SetGuideShown(KeyCap, !Line.Key.IsEmpty());
	KeyText->SetText(FText::FromString(Line.Key));
	LabelText->SetText(FText::FromString(Line.Text));
	HoldText->SetText(TBText::Get(TEXT("Guide.Hold")));
	SetGuideShown(HoldText, Line.bHold);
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
	bLayoutReady = RowClass && GuideTitleText && RowBox && HintKeyText && HintText && TalkingPanel && TalkingText &&
	    WaveBox && EmotePanel && EmoteTitleText && EmoteBox;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s に、BindWidget の部品か RowClass が足りないので、操作ガイドを出さない"), *GetClass()->GetName());
	}
	SetVisibility(ESlateVisibility::Collapsed);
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
		SetGuideShown(Child, bUsed);
		if (bUsed) Cast<UTBHudControlsRow>(Child)->Set(Lines[Index]);
	}
}

void UTBHudControls::Show(const FTBGuideView& View)
{
	if (!bLayoutReady) return;
	SetGuideShown(this, true);
	VoiceLevel = View.VoiceLevel;
	// 毎フレーム呼ばれるので、変わったときだけ入れ直す。言語やキーの割り当てが変われば、行の文字が変わって入れ直しになる。
	if (!bHasShown || !(Shown == View))
	{
		Shown = View;
		bHasShown = true;
		GuideTitleText->SetText(TBText::Get(TEXT("Guide.Title")));
		Fill(RowBox, View.Lines, RowClass);
		Fill(EmoteBox, View.Emotes, EmoteClass ? EmoteClass : RowClass);
		SetGuideShown(EmotePanel, !View.Emotes.IsEmpty());
		EmoteTitleText->SetText(TBText::Get(TEXT("Guide.Emote")));
		HintKeyText->SetText(FText::FromString(TEXT("H")));
		HintText->SetText(TBText::Get(View.bExpanded ? TEXT("Guide.HintBack") : TEXT("Guide.HintAll")));
		// プッシュトゥトークは押している間だけ「話している」と波。オープンマイクは声の大きさが取れないので、波は出さず「マイク ON」をいつも出す。
		TalkingText->SetText(TBText::Get(View.bOpenMic ? TEXT("Guide.MicOn") : TEXT("Guide.Talking")));
		SetGuideShown(WaveBox, !View.bOpenMic);
		SetGuideShown(TalkingPanel, View.bOpenMic || View.bTalking);
	}
}

void UTBHudControls::Hide()
{
	SetGuideShown(this, false);
}

void UTBHudControls::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	if (!bLayoutReady || !bHasShown || !Shown.bTalking || Shown.bOpenMic) return;
	WaveTime += InDeltaTime;
	AnimateWave();
}

// 棒の高さの倍率を入れる。本物の声の大きさが渡されていればそれ、無ければ一定の揺れ。
void UTBHudControls::AnimateWave()
{
	const int32 Count = WaveBox->GetChildrenCount();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		float Level = VoiceLevel;
		if (Level < 0.f)
		{
			const float Phase = WaveTime * 9.f + Index * 1.3f;
			Level = .5f + .5f * FMath::Sin(Phase) * FMath::Sin(WaveTime * 3.1f + Index * .7f);
		}
		WaveBox->GetChildAt(Index)->SetRenderScale(FVector2D(1.f, FMath::Clamp(.15f + .85f * Level, .1f, 1.f)));
	}
}
