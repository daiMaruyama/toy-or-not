// Copyright (c) 2026 Mamodou. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TBGuideRow.h"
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
	void Set(const FTBGuideLine& Line);

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	// 薄く出す行の不透明度。
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	float DimOpacity = .45f;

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
    行は表（DataTable）から C++ が選ぶ。ここは行の部品を並べ、層（話している・エモート・H の案内）を出し分けるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudControls : public UUserWidget
{
	GENERATED_BODY()
public:
	// 場面に合う WBP から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudControls* Create(APlayerController* Owner, bool bLobby);
	void Show(const FTBGuideView& View);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;

private:
	bool bLayoutReady = false;
	FTBGuideView Shown;
	bool bHasShown = false;
	float VoiceLevel = -1.f;
	float WaveTime = 0.f;
	void Fill(UPanelWidget* Box, const TArray<FTBGuideLine>& Lines, TSubclassOf<UTBHudControlsRow> Class);
	void AnimateWave();

	// 操作の一覧の行（WBP_HudControlsRow）と、エモートの札の中身。エモート側が未設定なら行と同じ部品を使う。
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	TSubclassOf<UTBHudControlsRow> RowClass;
	UPROPERTY(EditDefaultsOnly, Category = "Guide")
	TSubclassOf<UTBHudControlsRow> EmoteClass;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> GuideTitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UPanelWidget> RowBox;
	// 「H 押している間 すべての操作」（押している間は「離すと戻る」）。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HintKeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HintText;
	// 話している間だけ出す層。波は子の部品（棒）を並べておき、高さの倍率だけ C++ が入れる。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> TalkingPanel;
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
