// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TBKeyCap.h"
#include "TBHudLobby.generated.h"

class ATBHUD;
class APlayerController;
class UTBTitleChoice;
class UTextBlock;
class UImage;

// ロビーに出す中身。HUD が毎フレーム集めて渡す。
struct FTBHudLobbyView
{
	// ステージ設定を開いている間は、見出しと上のボタンだけ出す（中身は HUD が描く）。
	bool bStageOpen = false;
	// 参加者一覧・確認・オプションを開いている間は押せない。
	bool bInteractive = true;
	// 移動の準備中は押せない。
	bool bAvailable = true;
	// 空なら名札を出さない。
	FString PlayerName;
	int32 Stage = INDEX_NONE;
	FString StageName;
	FString Time;
	FString Batteries;
	FString NPCs;
	bool bHasLocal = false;
	bool bLocalReady = false;
	int32 Ready = 0;
	int32 Players = 0;
	bool bHost = false;
	bool bCanStart = false;
	// ボタンの札に出すキー。今の割り当てから出す。
	FString ReadyKey;
	FString StartKey;
	bool bGamepad = false;
	FString Notice;
};

/** ロビー本体（見出し、上のボタン、名札、ステージの札、準備の札、お知らせ）。見た目と配置は WBP（WBP_HudLobby）が持つ。
    ステージの絵・準備の印・準備ボタンは、絵や色の違う部品を WBP に置いて出し分ける。
    C++ は文字を入れて、ボタンの押下とカーソルを HUD のヒットボックスと同じ名前で HUD に伝えるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudLobby : public UUserWidget
{
	GENERATED_BODY()
public:
	static constexpr const TCHAR* ClassPath = TEXT("/Game/UI/Designer/WBP_HudLobby.WBP_HudLobby_C");
	// WBP_HudLobby から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudLobby* Create(APlayerController* Owner);
	void Show(ATBHUD* InOwner, const FTBHudLobbyView& View);
	void Hide();
	UTBTitleChoice* GetOptionsButton() const { return OptionsButton; }
	UTBTitleChoice* GetPlayersButton() const { return PlayersButton; }
	UTBTitleChoice* GetLeaveButton() const { return LeaveButton; }

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void OptionsClicked();
	UFUNCTION()
	void PlayersClicked();
	UFUNCTION()
	void LeaveClicked();
	UFUNCTION()
	void SettingsClicked();
	UFUNCTION()
	void ReadyClicked();
	UFUNCTION()
	void StartClicked();
	UFUNCTION()
	void ButtonHovered();
	void Notify(FName Id) const;
	bool bLayoutReady = false;
	TWeakObjectPtr<ATBHUD> Owner;
	// 毎フレーム呼ばれるので、変わったときだけ文字を入れ直す。
	FTBHudLobbyView Shown;
	FTBKeyCap ReadyCap, StartCap;
	bool bShownOnce = false;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LobbyHeading;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> LobbyTitle;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> StageHeading;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StageTitle;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> OptionsButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> PlayersButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> LeaveButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> LobbyBody;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NamePlate;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> YouText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StageLabel;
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
	TObjectPtr<UTextBlock> TimeLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TimeValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> BatteriesLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> BatteriesValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NPCValue;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> SettingsButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ReadyLabel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> ReadyDotOn;
	// 準備と開始のキーの札。開始の札は開始ボタンと一緒に出し入れする。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ReadyKeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> StartKeyCap;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> StartKeyText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> ReadyDotOff;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> ReadyCount;
	// 準備前は濃い色の「準備OK」、準備後は明るい色の「準備をやめる」。
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> ReadyButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> UnreadyButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> StartButton;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> NoticePanel;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NoticeText;
};
