// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudResults.generated.h"

class ATBHUD;
class APlayerController;
class UTBTitleChoice;
class UTextBlock;

/** 結果画面に出す内容。色や寸法は持たない（看板の色は 3 通りの見た目から選ぶだけ）。 */
struct FTBHudResultView
{
	enum class ELook : uint8
	{
		Teal, // 人間の勝ち
		Gold, // おもちゃの勝ち
		Paper, // 勝ち負けを祝わない（中断、乗り遅れ、エラー）
	};
	ELook Look = ELook::Paper;
	bool bCrown = false;
	FString Title;
	// 通常は看板の下の 1 行。エラーのときは、エラーの文と、再試行ボタンか、待ちの文。
	FString Status;
	bool bError = false;
	FString ErrorText;
	bool bRetry = false;
	// 観戦中の札。
	bool bSpectate = false;
	bool bSpectateMany = false;
	FString SpectateLine;
	FString SpectateHint;
	bool operator==(const FTBHudResultView& Other) const
	{
		// FString の == は大文字と小文字を区別しない。名前が大文字と小文字だけ変わったときも入れ直す。
		auto Same = [](const FString& A, const FString& B) { return A.Equals(B, ESearchCase::CaseSensitive); };
		return Look == Other.Look && bCrown == Other.bCrown && Same(Title, Other.Title) && Same(Status, Other.Status) &&
		    bError == Other.bError && Same(ErrorText, Other.ErrorText) && bRetry == Other.bRetry && bSpectate == Other.bSpectate &&
		    bSpectateMany == Other.bSpectateMany && Same(SpectateLine, Other.SpectateLine) && Same(SpectateHint, Other.SpectateHint);
	}
};

/** HUD の結果画面。見た目と配置は WBP（WBP_HudResults）が持つ。
    看板の色は 3 通りの見た目、高さは 2 通りの並び（通常・エラー）、観戦の札も 2 通りの並びを WBP が持ち、C++ は出す物を選んで文字を入れるだけ。
    毎フレーム呼ばれるので、内容が変わったときだけ入れ直す。 */
UCLASS()
class TOONSTORY_API UTBHudResults : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudResults から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudResults* Create(APlayerController* Owner);
	void Show(ATBHUD* InOwner, const FTBHudResultView& View);
	void Hide();
	UTBTitleChoice* GetRetryButton() const
	{
		return RetryButton;
	}

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void RetryClicked();
	UFUNCTION()
	void RetryHovered();
	bool bLayoutReady = false;
	bool bHasShown = false;
	FTBHudResultView ShownView;
	TWeakObjectPtr<ATBHUD> Owner;

	// 看板の見た目（通常の 3 色と、エラーの高い看板）。ひとつだけ出す。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LookTeal;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LookGold;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LookPaper;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LookTall;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> Crown;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ErrorText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ErrorStatusText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> RetryButton;
	// 観戦の札（1 人のとき・2 人以上のとき）。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> SpectateSingle;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> SpectateMany;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> SpectateLineSingle;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> SpectateLineMany;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> SpectateHint;
};
