// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudStagePicker.generated.h"

class ATBHUD;
class APlayerController;
class UTBTitleChoice;
class UTextBlock;
class UImage;

// ステージ設定に出す中身。HUD が毎フレーム下書きから集めて渡す。
struct FTBHudStageView
{
	// 参加者一覧・確認・オプションを開いている間は押せない。
	bool bInteractive = true;
	// ルール・NPC・ステージを変えられるのはホストだけ。
	bool bHost = false;
	FString Time;
	bool bLessTime = false;
	bool bMoreTime = false;
	FString Batteries;
	bool bFewerItems = false;
	bool bMoreItems = false;
	// 0: どちらでも、1: にんげん、2: おもちゃ。
	int32 Preferred = 0;
	bool bTeamEnabled = false;
	bool bNPCOn = false;
	bool bNPCToggleEnabled = false;
	int32 NPCHumans = 0;
	int32 NPCToys = 0;
	bool bCanAddNPC = false;
	int32 Stage = INDEX_NONE;
	FString StageName;
	FString Page;
	FString Notice;
};

/** ステージ設定の中身（暗幕、ルール帳、ステージ選び、キャンセルと保存）。見た目と配置は WBP（WBP_HudStagePicker）が持つ。
    見出しと上のボタンは WBP_HudLobby が出すので、こちらはその下に重ねる。選んでいる陣営・NPC の ON と OFF・ステージの絵は、
    色や絵の違う部品を WBP に置いて出し分ける。C++ は文字を入れて、押下とカーソルを HUD のヒットボックスと同じ名前で伝えるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudStagePicker : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudStagePicker から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudStagePicker* Create(APlayerController* Owner);
	void Show(ATBHUD* InOwner, const FTBHudStageView& View);
	void Hide();
	UTBTitleChoice* GetSaveButton() const { return SaveButton; }
	UTBTitleChoice* GetMoreNPCHumansButton() const { return MoreNPCHumansButton; }
	UTBTitleChoice* GetMoreNPCToysButton() const { return MoreNPCToysButton; }

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void LessTimeClicked();
	UFUNCTION()
	void MoreTimeClicked();
	UFUNCTION()
	void FewerItemsClicked();
	UFUNCTION()
	void MoreItemsClicked();
	UFUNCTION()
	void HumanClicked();
	UFUNCTION()
	void ToyClicked();
	UFUNCTION()
	void EitherClicked();
	UFUNCTION()
	void NPCToggleClicked();
	UFUNCTION()
	void FewerNPCHumansClicked();
	UFUNCTION()
	void MoreNPCHumansClicked();
	UFUNCTION()
	void FewerNPCToysClicked();
	UFUNCTION()
	void MoreNPCToysClicked();
	UFUNCTION()
	void PreviousStageClicked();
	UFUNCTION()
	void NextStageClicked();
	UFUNCTION()
	void CancelClicked();
	UFUNCTION()
	void SaveClicked();
	UFUNCTION()
	void ButtonHovered();
	void Notify(FName Id) const;
	bool bLayoutReady = false;
	TWeakObjectPtr<ATBHUD> Owner;
	// 毎フレーム呼ばれるので、変わったときだけ文字を入れ直す。
	FTBHudStageView Shown;
	bool bShownOnce = false;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> RulesLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TimeLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TimeValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> LessTimeButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> MoreTimeButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> BatteriesLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> BatteriesValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> FewerItemsButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> MoreItemsButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TeamLabel;
	// 陣営のボタンは、選んでいない（明るい色）と選んでいる（水色）の 2 つずつ。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> HumanButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> HumanChosenButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ToyButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ToyChosenButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> EitherButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> EitherChosenButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> NPCOffButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> NPCOnButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NPCRows;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCHumansLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCHumansValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> FewerNPCHumansButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> MoreNPCHumansButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCToysLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCToysValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> FewerNPCToysButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> MoreNPCToysButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCFullHint;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ChooseStageLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PreviewDemo;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UImage> PreviewDemoImage;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PreviewHouse;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> PreviewRandom;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> RandomHint;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StageNameText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> PreviousStageButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> NextStageButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> PageText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NoticeText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> CancelButton;
	// ホストは「保存する」、ほかの人は「閉じる」。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> SaveButton;
};
