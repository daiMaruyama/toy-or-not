// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TBGuideRow.h"
#include "UI/TBKeyCap.h"
#include "TBHudControls.generated.h"

class APlayerController;
class UPanelWidget;
class UTextBlock;

/** 操作ガイドの 1 行（キーの札・文言・「長押し」）。見た目は WBP（WBP_HudControlsRow）が持つ。 */
UCLASS()
class TOONSTORY_API UTBHudControlsRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void Set(const FTBGuideLine& Line, bool bGamepad);

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	// 薄く出す行の不透明度。
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	float DimOpacity = .45f;

	FTBKeyCap RowCap;
	// 札を出さない行（文言だけ）のために、札ごと隠す。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> KeyCap;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> KeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> LabelText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HoldText;
};

/** 操作ガイド。見た目と配置は WBP が持つ。試合と結果は WBP_HudControls（右端の中ほど）、ロビーは WBP_HudLobbyControls（左の中ほど）。
    行は表（DataTable）から C++ が選ぶ。ここは行の部品を並べ、層（エモート・消したときの札）を出し分け、声の行に値を入れるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudControls : public UUserWidget
{
	GENERATED_BODY()
public:
	// 場面に合う WBP から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudControls* Create(APlayerController* Owner, bool bLobby);
	void Show(const FTBGuideView& View);
	void Hide();
	// 画面に出ている板（マイク表示、操作ガイドとエモート、隠したときの札）の範囲。このウィジェットの左上から測った、ウィジェットの単位。
	// 案内札をこれに重ねないために使う。
	TArray<FBox2D> GetShownAreas() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	bool bLayoutReady = false;
	FTBGuideView Shown;
	FTBKeyCap HintCap, HiddenCap, TalkCap;
	bool bHasShown = false;
	// 声が出ている（PTTは押している間、オープンマイクは音量が送る大きさを超えているとき）。
	bool bSpeaking = false;
	TOptional<float> VoiceLevel;
	// 棒1本ごとの、少し前までの音量。
	TArray<float> WaveLevels;
	float WaveTime = 0.f;
	void UpdateMic(bool bForce);
	void Fill(UPanelWidget* Box, const TArray<FTBGuideLine>& Lines, TSubclassOf<UTBHudControlsRow> Class);

	// 波の棒の色。静かなときと、声が出ているとき。
	UPROPERTY(EditDefaultsOnly, Category = "Guide|Mic")
	FLinearColor QuietColor = FLinearColor(FColor(255, 249, 222)).CopyWithNewOpacity(.35f);
	UPROPERTY(EditDefaultsOnly, Category = "Guide|Mic")
	FLinearColor SpeakingColor = FLinearColor(FColor(174, 227, 215));
	// 静かなときの棒の高さ（WBPの棒の高さに対する倍率）。
	UPROPERTY(EditDefaultsOnly, Category = "Guide|Mic")
	float QuietScale = .12f;

	// 操作の一覧の行（WBP_HudControlsRow）と、エモートの札の中身。エモート側が未設定なら行と同じ部品を使う。
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	TSubclassOf<UTBHudControlsRow> RowClass;
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	TSubclassOf<UTBHudControlsRow> EmoteClass;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> GuideTitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UPanelWidget> RowBox;
	// 出している間の中身。消している間は、代わりに HiddenPanel（「H 操作」の札）を出す。声の行はどちらの外にも置き、いつも出す。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> GuidePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> HiddenPanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HiddenKeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HiddenText;
	// 「H 操作をかくす」
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HintKeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HintText;
	// 声の行の板。案内札をこれに重ねないために、範囲を読む。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> TalkingPanel;
	// 話すキーの札。オープンマイクでは出さない。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> TalkKeyCap;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TalkKeyText;
	// 声の行の状態の文言と波。波は子の部品（画像の棒）を並べておき、色と高さの倍率だけ C++ が入れる。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TalkingText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UPanelWidget> WaveBox;
	// ロビーと箱の中だけ出す層。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> EmotePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> EmoteTitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UPanelWidget> EmoteBox;
};
