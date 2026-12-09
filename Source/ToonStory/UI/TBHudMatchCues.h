// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudMatchCues.generated.h"

class APlayerController;
class UProgressBar;
class UTextBlock;

// 試合中の下と真ん中の札に出す中身。文字が空の札は出さない。
struct FTBHudCues
{
	FString HideBanner;
	FString MomBanner;
	FString Rescue;
	float RescueProgress = 0;
	FString Persuade;
	float PersuadeProgress = 0;
	FString Action;
	float ActionProgress = 0;
	bool bStuckHint = false;
	FString Notice;
};

/** 試合中の下と真ん中の札（帯、進行バー、救助、説得、お知らせ、照準）。見た目と配置は WBP（WBP_HudMatchCues）が持つ。
    C++ は文字と進み具合を入れて、出す札を選ぶだけ。 */
UCLASS()
class TOONSTORY_API UTBHudMatchCues : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudMatchCues から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudMatchCues* Create(APlayerController* Owner);
	void Show(const FTBHudCues& Cues);
	void Hide();

protected:
	virtual void NativeOnInitialized() override;

private:
	bool bLayoutReady = false;
	// 毎フレーム呼ばれるので、変わったときだけ文字を入れ直す。
	FTBHudCues Shown;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> HideBanner;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> HideBannerText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> MomBanner;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> MomBannerText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> RescuePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> RescueText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UProgressBar> RescueBar;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PersuadePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> PersuadeText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UProgressBar> PersuadeBar;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> PersuadePauseText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> ActionPanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ActionText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UProgressBar> ActionBar;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StuckText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NoticePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NoticeText;
};
