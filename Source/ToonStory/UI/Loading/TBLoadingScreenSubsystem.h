// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Async/Future.h"
#include "Engine/EngineBaseTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "TBLoadingScreenSubsystem.generated.h"

class STBLoadingScreen;
struct FStreamableHandle;
class SWidget;
class UGameViewportClient;
class UNetDriver;
class UTexture2D;
struct FImage;
struct FWorldContext;

/**
 * 現在の画面にカーテンを閉じてから移動を開始し、到着までロード画面を維持する。
 * - マップを丸ごと読み直す移動（タイトル ↔ ロビー）は、読み込みの開始・終了の通知で MoviePlayer に出させる。
 * - 裏で切り替える移動（ロビー ↔ 試合）は、コントローラーが画面を黒くしている間、その上にかぶせる。
 * どちらも、自分のキャラが出てくるまで出しておき、短く薄れて消える。
 */
UCLASS()
class TOONSTORY_API UTBLoadingScreenSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()
public:
	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	virtual void Tick(float DeltaTime) override;
	bool IsCoveringViewport() const { return bHardLoad || Overlay.IsValid(); }
	// 幕を出しはじめたときと、開ききって外したときに呼ぶ。幕を出している間は声を送らない（コントローラーが受ける）。
	FSimpleMulticastDelegate OnCoveringChanged;
#if WITH_DEV_AUTOMATION_TESTS
	bool IsViewportMoviePlayingForReview() const;
#endif
	static bool IsCovering(const UGameInstance* Instance);
	static bool IsClosingOverDeparture(const UWorld* World);
	static void BeginReplicatedDeparture(UWorld* World);
	// Returns true when the local viewport takes ownership of the travel callback.
	static bool DeferForCurtain(UWorld* World, const FString& URL, FSimpleDelegate Travel, bool bSeamless = false);
	// 移動の向きの文字を決める部品。移動の行き先（URLから取ったマップ名）がわかっていればそれを優先し、なければGameStateから決めた値を使う。
	static FString MapNameFromURL(const FString& URL);
	static bool IsReturningLabel(const FString& DestMap, bool bReturningFromState);
	// かぶせの文字を書き直すか。Recordedは今書いてある向きの記録（-1は書いていない）。
	static bool ShouldRewriteLabel(bool bNew, bool bHardLoad, int8 Recorded, bool bBack);
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTBLoadingScreenSubsystem, STATGROUP_Tickables); }
	virtual bool IsTickable() const override { return !IsTemplate(); }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }

private:
	FSimpleDelegate PendingDeparture;
	// ロード中は、ほかの人の声も鳴らさない。幕を出しているかが変わったら、声の出力を切り替えて知らせる。
	void UpdateVoiceOff();
	bool bVoiceOff = false;
	void SealDeparture(UWorld* World);
	void PreLoadMap(const FWorldContext& Context, const FString& MapName);
	void PostLoadMap(UWorld* World);
	void Failed(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void TravelFailed(UWorld* World, ETravelFailure::Type Type, const FString& Error);
	void StopMovie();
	void FinishPostersIfReady();
	void SelectFilmForTravel();
	void EndFailedTravel(UWorld* World);
	void NotePreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bSeamless);
	void ShowOverlay();
	void RemoveOverlay();
	// 裏で切り替える移動の間、かぶせておくか。
	bool ShouldCoverSeamless() const;
	// 画面にいるキャラが、みんな人間かおもちゃの見た目になったか。
	static bool AppearancesReady(UWorld* World);
	// マップを読み直して着いたあと、部屋にいる全員のキャラがそろい、そのフレームが重くないか。
	bool ArrivalReady(UWorld* World, float DeltaTime);
	// 着いた直後に、ほかの参加者のキャラとHUDが同期で読むもの。誰が来ても使う分だけ先に読み、ロビーで落ち着いたら放す。
	// 人の見た目は部屋にいる顔ぶれで変わるので読まない。
	void BeginArrivalPreload();
	void ReleaseArrivalPreload();
	TSharedPtr<FStreamableHandle> ArrivalPreload;
	// マップを読み直す間はワールドを描かず、最初の重い描画を閉じた幕の裏で済ませる。
	void HideWorld();
	void ShowWorld();
	void BeginWorldBehindCurtain();
	// 毎フレーム呼ぶ。出口の幕を閉じきった位置に置くか。描かない間と、描きはじめてから重いフレームが過ぎるまで止める。
	bool UpdateWorldHold(double Now, float DeltaTime);
	TWeakObjectPtr<UGameViewportClient> HiddenWorldViewport;
	// 出口の幕が閉じきって描かれたフレーム。0はまだ。
	uint64 WorldClosedFrame = 0;
	// 閉じた幕の裏で描きはじめてから開くまでの間か。最初の重いフレームが終わった時刻と、重くないフレームが続いた数。
	bool bWorldHolding = false;
	double WorldHeavyEndedAt = 0;
	int32 WorldLightFrames = 0;
	// マップを読み直したあとの出口か。重いフレームのあとも幕を少しずつ開くのはこのときだけ（試合開始はサーバーが幕の長さで数えはじめる）。
	bool bExitAfterReload = false;

	// MoviePlayer に渡す絵と、ゲーム画面にかぶせる絵。同じ部品を2か所に付けないよう分ける。
	TSharedPtr<STBLoadingScreen> MovieScreen;
	double NativeFilmStartedAt = 0.;
	// The same film still covers decoder startup and devices without a supported movie player.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTexture2D>> FilmPosters;
	TArray<TFuture<TSharedPtr<FImage>>> PendingPosters;
	int32 FilmEdition = INDEX_NONE;
	bool bFilmSelected = false;
	TSharedPtr<STBLoadingScreen> Screen;
	TSharedPtr<SWidget> Overlay;
	TWeakObjectPtr<UGameViewportClient> OverlayViewport;
	FDelegateHandle PreLoadHandle, PostLoadHandle, NetworkFailureHandle, TravelFailureHandle;
	// 一度でもマップを読み終えたか。起動直後の最初の読み込みには出さない。
	bool bHadWorld = false;
	// マップを読み直していて、読み終わったあと自分のキャラを待っているか。
	bool bHardLoad = false;
	double LoadedAt = 0;
	// マップを読み終えたあと、出口の幕を閉じはじめる時刻。0は閉じない。
	double ArrivalCloseAt = 0;
	// 着いたときの幕が閉じきって描かれたフレーム。0はまだ。
	uint64 ClosedSeenFrame = 0;
	// 全員の見た目がそろってから、重くないフレームが続いた数。
	int32 LightFrames = 0;
	// Wall time shared by native playback and its game-viewport handoff. Zero outside a real travel.
	double TravelShownAt = 0;
	double ExitBeganAt = 0;
	// かぶせる理由がなくなってから、見た目とおもちゃを待ちはじめた時刻。0は待っていない。
	double SettleFrom = 0;
	// ロビーと試合の切り替わりを見るための、前のフレームの状態。ワールドが替わったら数え直す。
	TWeakObjectPtr<UWorld> PhaseWorld;
	uint8 LastPhase = 0;
	double SwitchUntil = 0;
	bool bReturning = false;
	// 移動を始めたときに決まった行き先のマップ名。新しいマップのGameStateが届くまで、文字の向きはこれで決める。
	FString TravelDestMap;
	TWeakObjectPtr<UWorld> TravelFromWorld;
	// 行き先が裏で切り替える移動（seamless）か。
	bool bTravelSeamless = false;
	FDelegateHandle PreClientTravelHandle;
	// かぶせに今書いてある文字の向き（1:ロビーへ、0:試合へ、-1:書いていない）。
	int8 LabelReturning = -1;
};
