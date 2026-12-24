// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Data/TBTypes.h"
#include "Input/TBGamepadEmotes.h"
#include "UI/TBGuideRow.h"
#include "TBHUD.generated.h"

/** 同期された状態を読み取り、操作説明と進捗を画面に表示する。 */
UCLASS()
class TOONSTORY_API ATBHUD : public AHUD
{
	GENERATED_BODY()
public:
	ATBHUD();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void PostRender() override;
	virtual void DrawHUD() override;
	virtual void NotifyHitBoxClick(FName BoxName) override;
	bool IsLobbySettingsOpen() const { return bLobbySettingsOpen; }
	bool IsStagePickerOpen() const { return bStagePickerOpen; }
	// 設定・参加者一覧・オプションを開いている間は、チャットを出さない。
	bool IsChatBlocked() const;
	bool IsChoosingEmote() const { return GamepadEmotes.Selection() != INDEX_NONE; }
	bool HandleGamepadShortcut(const FKey& Key);
	void FocusMenu(bool bLobby);
	bool DismissConfirmation();
	virtual void NotifyHitBoxBeginCursorOver(FName BoxName) override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FTBPictureBookReview;
	friend struct FTBGamepadEmoteCheck;
#endif
	bool bConfirmingLeave = false;
	void UpdateMenusForPhase(const class ATBGameState& State, const class ATBController& Player);
	// ポーズ（WBP_HudPause）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	void DrawPause();
	class UTBHudPause* EnsurePauseWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudPause> PauseWidget;
	bool bPauseWanted = false;
	bool bPauseWidgetFailed = false;
	// 確認ダイアログ（WBP_HudConfirm）。毎フレームの DrawHUD で、出す必要があるときだけ Show する。出さないフレームは隠す。
	void DrawConfirmation(const FString& Question, const FString& Detail, FName Cancel, FName Confirm, const FString& Action);
	class UTBHudConfirm* EnsureConfirmWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudConfirm> ConfirmWidget;
	bool bConfirmWanted = false;
	bool bConfirmWidgetFailed = false;
	bool bPlayersOpen = false;
	TWeakObjectPtr<class APlayerState> KickSelection;
	// 参加者一覧（WBP_HudPlayers）。確認ダイアログと同じで、出す必要があるときだけ Show し、出さないフレームは隠す。
	void DrawPlayers();
	class UTBHudPlayers* EnsurePlayersWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudPlayers> PlayersWidget;
	bool bPlayersWanted = false;
	bool bPlayersWidgetFailed = false;
 bool HandleSafetyClick(FName Name);
	// ロビーと試合中のメニューから開いたオプション画面。試合の切り替わりで閉じる。
	TWeakObjectPtr<class UTBOptionsMenu> Options;
 FName LastClickedButton;
	double LastButtonClickTime = -1;
	bool bLobbySettingsOpen = false;
	bool bStagePickerOpen = false;
	FTBSettings StageDraft;
	FIntPoint LastDraftNPCCounts = FIntPoint::ZeroValue;
	int32 DraftStage = INDEX_NONE;
	int32 DraftPlayerCount = 0;
	FName StageDraftNotice;
	void BeginStageDraft();
	void NormalizeStageDraft();
	bool HandleLobbyPanelClick(FName Name);
	UPROPERTY(Transient)
	TObjectPtr<class UFont> PaperFont;
	// 案内札の幅を、札の文字と同じ書体で測る。
	UPROPERTY(Transient)
	TObjectPtr<class UFont> HeadingFont;
	// デバッグ表示（tb.DebugHUD）の文字だけ、Canvas に描く。
	void DrawText(const FString& Text, FLinearColor Color, float X, float Y, UFont* Font = nullptr, float Scale = 1.f);
	// 結果画面（WBP_HudResults）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	void DrawResults(const class ATBGameState& MatchState);
	void DrawTidySparkles(const ATBGameState& State);
	void DrawMomAccents(float Time);
	UPROPERTY()
	TObjectPtr<class UTexture2D> ReactionTone;
	void ClearPictureBook();
	void DrawPictureBook(const ATBGameState& State);
	void SelectBookPhoto(double StartTime, class FRenderTarget* Target, FIntRect View);
	double BookPhotoStartTime = -1.;
	float BookShutterAt = -1.f;
	UPROPERTY()
	TObjectPtr<class UTexture2D> DefaultBookPhoto;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture> BookPicture;
	UPROPERTY(Transient)
	TObjectPtr<class UTextureRenderTarget2D> PendingBookPhoto;
	TSharedPtr<TAtomic<bool>, ESPMode::ThreadSafe> PhotoCopied;
	TWeakObjectPtr<class ATBBookCamera> BookCamera;
	class UTBHudResults* EnsureResultsWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudResults> ResultsWidget;
	bool bResultsWanted = false;
	bool bResultsWidgetFailed = false;
	void DrawMatch(const class ATBGameState& MatchState, class ATBController& Controller);
	// 試合中の上の 3 つ（WBP_HudTopBar）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudTopBar* EnsureTopBarWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudTopBar> TopBarWidget;
	bool bTopBarWanted = false;
	bool bTopBarWidgetFailed = false;
	// 試合中の下と真ん中の札（WBP_HudMatchCues）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudMatchCues* EnsureCuesWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudMatchCues> CuesWidget;
	bool bCuesWanted = false;
	bool bCuesWidgetFailed = false;
	// 全画面の黒（WBP_HudBlackout）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudBlackout* EnsureBlackoutWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudBlackout> BlackoutWidget;
	bool bBlackoutWanted = false;
	bool bBlackoutWidgetFailed = false;
	// ロビー本体（WBP_HudLobby）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudLobby* EnsureLobbyWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudLobby> LobbyWidget;
	bool bLobbyWanted = false;
	bool bLobbyWidgetFailed = false;
	// ステージ設定の中身（WBP_HudStagePicker）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudStagePicker* EnsureStagePickerWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudStagePicker> StagePickerWidget;
	bool bStagePickerWanted = false;
	bool bStagePickerWidgetFailed = false;
	// 3D の目的地に付く案内札（WBP_HudGuides）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	class UTBHudGuides* EnsureGuidesWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudGuides> GuidesWidget;
	bool bGuidesWanted = false;
	bool bGuidesWidgetFailed = false;
	TWeakObjectPtr<class ATBEscapeExit> EscapeGuideExit;
	// 操作ガイド。ロビーと試合で WBP（見た目と位置）が違うので、別々に持つ。行は表（DT_HudGuide）から選ぶ。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	FTBGamepadEmotes GamepadEmotes;
	TOptional<FTBGuideView> ControlsView;
	void PrepareControls(const class ATBGameState& MatchState, class ATBController& Controller);
	void ShowEmoteHints(FTBGuideView& View) const;
	void DrawControls(bool bLobby = false);
	class UTBHudControls* EnsureControlsWidget(bool bLobby);
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudControls> ControlsWidget;
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudControls> LobbyControlsWidget;
	UPROPERTY(Transient)
	TObjectPtr<class UDataTable> GuideTable;
	bool bControlsWanted = false;
	bool bLobbyControlsWanted = false;
	bool bControlsWidgetFailed = false;
	bool bLobbyControlsWidgetFailed = false;
	// 表は BeginPlay で非同期に読み始める。読み終わるまでガイドは出さない。
	void LoadGuideTable();
	TSharedPtr<struct FStreamableHandle> GuideTableHandle;
	// Eで操作できる相手がいるか。全アクターを調べるので、間をあけて調べ直して持っておく。
	bool HasInteractionTarget(class ATBCharacter& Character);
	double NextTargetCheck = 0.0;
	bool bHasTarget = false;
	void DrawLobby();
	void DrawDebugHUD();
	// 凝視の演出。おもちゃには脈打つ周辺の影、人間にはズームに連動する影。本人の画面にだけ出す。
	void DrawGazeEffects(class ATBController& Controller);
	// 縁の影（WBP_HudGazeShade）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	void ShowEdgeShade(FLinearColor Color, float Thickness, float Alpha);
	class UTBHudGazeShade* EnsureGazeShadeWidget();
	UPROPERTY(Transient)
	TObjectPtr<class UTBHudGazeShade> GazeShadeWidget;
	bool bGazeShadeWanted = false;
	bool bGazeShadeWidgetFailed = false;
	float GazeShadow = 0;
	float GazePulsePhase = 0;
	TWeakObjectPtr<class ATBCharacter> GazeEffectPawn;
	// 前の描画で凝視されているか止まっていたか。入った瞬間だけ既存の警告音を鳴らす。
	bool bWasCaught = false;
};
