// Copyright (c) 2026 Mamodou. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/HUD.h"
#include "Data/TBTypes.h"
#include "TBHUD.generated.h"

/** 同期された状態を読み取り、操作説明と進捗を画面に表示する。 */
UCLASS()
class TOONSTORY_API ATBHUD : public AHUD
{
	GENERATED_BODY()
public:
	virtual void BeginPlay() override;
	virtual void DrawHUD() override;
	virtual void NotifyHitBoxClick(FName BoxName) override;
	bool IsLobbySettingsOpen() const { return bLobbySettingsOpen; }
	bool IsStagePickerOpen() const { return bStagePickerOpen; }
	// 設定・参加者一覧・オプションを開いている間は、チャットを出さない。
	bool IsChatBlocked() const;
	bool DismissConfirmation();
	virtual void NotifyHitBoxBeginCursorOver(FName BoxName) override;

private:
	bool bConfirmingLeave = false;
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
	FIntPoint LastDraftNPCCounts = FIntPoint(0, 1);
	int32 DraftStage = INDEX_NONE;
	int32 DraftPlayerCount = 0;
	FName StageDraftNotice;
	void BeginStageDraft();
	void NormalizeStageDraft();
	bool HandleLobbyPanelClick(FName Name);
	UPROPERTY(Transient)
	TObjectPtr<class UFont> PaperFont;
	UPROPERTY(Transient)
	TObjectPtr<class UFont> HeadingFont;
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> PaperTexture;
	// Designer artwork is loaded once and kept alive across garbage collection.
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UTexture2D>> ArtTextures;
	void DrawFittedText(const FString& Text, FLinearColor Color, float X, float Y, float Width, float Scale,
	                    bool Heading = false, bool Center = false, bool Outlined = false);
	void PaperPanel(FLinearColor Tint, float X, float Y, float W, float H);
	enum class ESubtitleShade : uint8 { Center, Uniform };
	UPROPERTY(Transient)
	TObjectPtr<class UTexture2D> MatchSubtitleMask;
	bool bDrawingMatchSubtitles = false;
	void DrawSubtitleShade(float X, float Y, float W, float H, ESubtitleShade Shade = ESubtitleShade::Center);
	void PaperSign(FLinearColor Fill, float X, float Y, float W, float H);
	void DrawSmoothPolygon(const TArray<FVector2D>& Points, FLinearColor Color, bool ShadePaper = false);
	void DrawText(const FString& Text, FLinearColor Color, float X, float Y, UFont* Font = nullptr, float Scale = 1.f,
	              bool ScalePosition = false, bool Outlined = false);
	// 結果画面（WBP_HudResults）。同じく、出す必要があるときだけ Show し、出さないフレームは隠す。
	void DrawResults(const class ATBGameState& MatchState);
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
	TWeakObjectPtr<class ATBEscapeExit> EscapeGuideExit;
	void DrawLobby();
	void DrawRoomPanel(float X, float Y, float W, float H, float Unit, FLinearColor Fill);
	void DrawRoomButton(FName Id, const FString& Caption, float X, float Y, float W, float H, float Unit,
	                    FLinearColor Fill, bool Enabled = true, bool Interactive = true, float TextScale = .92f);
	void DrawDebugHUD();
	// 凝視の演出。おもちゃには脈打つ周辺の影、人間にはズームに連動する影。本人の画面にだけ出す。
	void DrawGazeEffects(class ATBController& Controller);
	void DrawEdgeShade(FLinearColor Color, float Thickness, float Alpha);
	float GazeShadow = 0;
	float GazePulsePhase = 0;
	TWeakObjectPtr<class ATBCharacter> GazeEffectPawn;
	// 前の描画で凝視されているか止まっていたか。入った瞬間だけ既存の警告音を鳴らす。
	bool bWasCaught = false;
};
