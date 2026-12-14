// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/Font.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Math/RandomStream.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Rendering/RenderingCommon.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class SViewport;
class UTexture2D;

enum class ETBLoadingBackdrop { Illustrations, NativeMovie, ViewportMovie };

/**
 * ロード画面の絵。紙色の小さな遊び場で、おもちゃが積み木の陰から顔を出し、箱の陰へ小走りで隠れる。
 * ロード中はゲームの処理が止まるので、UObject の更新に頼らず、時間だけから毎回描く（ロード用のスレッドからも描かれる）。
 */
class STBLoadingScreen : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(STBLoadingScreen) : _Backdrop(ETBLoadingBackdrop::Illustrations), _Poster(nullptr), _Edition(0) {}
		SLATE_ARGUMENT(ETBLoadingBackdrop, Backdrop)
		SLATE_ARGUMENT(UTexture2D*, Poster)
		SLATE_ARGUMENT(int32, Edition)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);
	~STBLoadingScreen();
	static constexpr int32 EditionCount = 3;
	static const TCHAR* MovieName(int32 Index = 0);
	double GetShownAt() const { return ShownAt; }
	void ShowNativePoster() { bShowNativePoster.Store(true); }
	void SetViewportPoster(UTexture2D* Texture);
	void SetMovieVisible(bool bVisible, double MovieStartedAt = 0.);
	// 読み込みの終わりに、MoviePlayerが最後に出した位置へ先にSeekしておく。引き継いだらそこから続け、
	// その位置の絵が出るまでは動画を出さない（先頭のコマや、壁時計で先へ飛んだコマを見せない）。
	void PrepareResume(double Seconds);
	// MoviePlayerがいま出している絵を写し取る。引き継いで続きの絵が届くまで、暗い下地の代わりに出す。
	void HoldNativeFrame(const STBLoadingScreen& Native);
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
#if WITH_DEV_AUTOMATION_TESTS
	UMediaPlayer* GetPlaybackForReview() const { return Player.Get(); }
#endif
	// 下に出す状態の文字。ロード中は描画が別スレッドなので、ロードを始める前に決めておく。
	void SetStatus(const FText& Text);
	// 出しはじめ。黒から明けて出てくる。
	void Restart()
	{
		ShownAt = FPlatformTime::Seconds();
		Exit = 0.f;
		ArrivalCloseAt.Store(0.);
		ArrivalFilmSeconds.Store(0.);
		LastClosePaint = 0.;
		ArrivalClosed.Store(0.f);
		bResumedFromLoad = false;
		ToyEndsAt = -1.0;
		bHoldClosed = false;
		bPaintedClosed = false;
		LastRevealPaint = 0.;
		FilmReveal.Store(0.f);
		LastHemPaint = HemSeenAt = 0.;
		SteadyHoldUntil.Store(0.);
		bSteadyHolding.Store(false);
		FilmShownSeconds.Store(0.);
		LastFilmPaint = 0.;
		SteadySince = LastSteadyPaint = 0.;
	}
	// マップを読み直す出発。閉じた幕のまま裏で動画を起動し、読み終えてゲーム側の描画が落ち着き、動画の絵も出せるようになってから開く。最長1.5秒。
	void HoldUntilSteady()
	{
		// MoviePlayerの最初の描画から計測する。接続待ちは含めない。
		SteadyHoldUntil.Store(0.);
		bSteadyHolding.Store(true);
		SteadySince = LastSteadyPaint = 0.;
	}
	// 描く側が替わっても、待つ期限・待っているか・動画を見せた時間は引き継ぐ。落ち着いたかは描く側ごとに見直す。
	// 閉じたままゲーム側に替わったら、替わった直後の止まりを待てるよう、期限を今から最長1秒に取り直す。
	void ContinueSteadyHold(const STBLoadingScreen& Other)
	{
		const bool bHolding = Other.bSteadyHolding.Load() || (Other.Backdrop == ETBLoadingBackdrop::NativeMovie && Other.GetFilmReveal() <= 0.f);
		const bool bToViewport = Backdrop == ETBLoadingBackdrop::ViewportMovie && Other.Backdrop != ETBLoadingBackdrop::ViewportMovie;
		SteadyHoldUntil.Store(bHolding && bToViewport && Other.GetFilmReveal() <= 0.f ? FPlatformTime::Seconds() + 1. : Other.SteadyHoldUntil.Load());
		bSteadyHolding.Store(bHolding);
		FilmShownSeconds.Store(FMath::Max(FilmShownSeconds.Load(), Other.FilmShownSeconds.Load()));
		LastFilmPaint = 0.;
		SteadySince = LastSteadyPaint = 0.;
	}
	void HoldDepartureCurtain() { bHoldClosed = true; bPaintedClosed = false; }
	bool HasPaintedClosed() const { return bPaintedClosed; }
	bool IsHoldingDeparture() const { return bHoldClosed; }
	float GetFilmReveal() const { return FilmReveal.Load(); }
	double GetLastRevealPaint() const { return LastRevealPaint; }
	// 読み込み中に描くMoviePlayer側。引き継ぐより先にゲーム側で描いても、古い位置でなくこちらの開き具合で描く。
	void FollowReveal(const TSharedPtr<STBLoadingScreen>& Source) { RevealSource = Source; }
	void ContinueFilmReveal(const STBLoadingScreen& Other)
	{
		FilmReveal.Store(FMath::Max(GetFilmReveal(), Other.GetFilmReveal()));
	}
	void FinishDeparture(float FadeInSeconds)
	{
		const double Midpoint = FPlatformTime::Seconds() - FadeInSeconds * .5;
		ShownAt = bHoldClosed ? Midpoint : FMath::Min(ShownAt, Midpoint);
		bHoldClosed = false;
	}
	// ロード中に MoviePlayer が描いていた絵から、時間・おもちゃ・文字を引き継ぐ。同じ部品を2か所に付けないため、別に作って続ける。
	void ContinueFrom(const STBLoadingScreen& Other)
	{
		SetStatus(Other.Status);
		ContinueFilmReveal(Other);
		ContinueSteadyHold(Other);
		ShownAt = Other.ShownAt, Started = Other.Started, Exit = 0.f, ToyEndsAt = -1.0;
		Loop = Other.Loop, Toy = Other.Toy;
		ContinueHem(Other);
	}
	// 消え具合。0で出ている、0.5で真っ黒、1で消えきる（下のゲーム画面が明けて見える）。
	void SetExit(float Value);
	// 新しいマップに着いたら、出口の幕を閉じはじめる。閉じきったら、SetExitが開きはじめるまで閉じたまま待つ。
	// FilmSecondsがあれば、出発の幕が開きはじめてから動画を描けた時間が、その秒数になるまで閉じない。
	void BeginArrivalClose(double StartedAt, double FilmSeconds = 0.)
	{
		ArrivalFilmSeconds.Store(FilmSeconds);
		ArrivalCloseAt.Store(StartedAt);
	}
	bool CanCloseFilm() const
	{
		return GetFilmReveal() >= 1.f && FilmShownSeconds.Load() >= ArrivalFilmSeconds.Load();
	}
	// 着いたときの幕の閉じ具合。0〜0.5（SetExitと同じ目盛り）。
	float GetArrivalClosed() const { return ArrivalClosed.Load(); }
	void ContinueArrivalClose(const STBLoadingScreen& Other)
	{
		ArrivalClosed.Store(FMath::Max(GetArrivalClosed(), Other.GetArrivalClosed()));
		ContinueHem(Other);
	}
	float GetExit() const { return Exit; }
	// おもちゃが箱の陰に隠れきって、次が顔を出す前の間か。ここで消せば、走る途中で切れない。
	bool IsToyHidden() const;
	// 暗転を始めた時刻（Elapsed）のおもちゃの周期を、どこで止めるか。走っている途中なら走り終わり、隠れていればその時刻。次の周には入らない。
	static double ToyStopElapsed(double Elapsed, double Peek, double Run, double Hidden);

	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	                      FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle,
	                      bool bParentEnabled) const override;
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1280, 720); }

private:
	// 両開きの幕。Coverは0で開ききり、1で閉じきる。裾はばねで遅れてついてくる。
	int32 PaintCurtain(FSlateWindowElementList& Out, const FGeometry& Geometry, int32 Layer, float Cover) const;
	// 描く側が替わっても裾が飛ばないよう、あとから裾を決めた方の位置と速さを引き継ぐ。
	void ContinueHem(const STBLoadingScreen& Other)
	{
		if (Other.HemSeenAt <= HemSeenAt) return;
		LastHemPaint = Other.LastHemPaint, HemSeenAt = Other.HemSeenAt, Hem = Other.Hem, HemSpeed = Other.HemSpeed;
	}
	// 幕を描かない間は、裾の動きを持ち越さない。
	void DropHem(double Now) const { LastHemPaint = 0., HemSeenAt = Now; }
	TStrongObjectPtr<UTexture2D> Pile;
	FSlateBrush PileBrush;
	mutable FSlateResourceHandle PileHandle, WhiteHandle;
	// HemSeenAtは、裾を最後に決めた時刻（捨てたときも含む）。どちらの裾を引き継ぐかに使う。
	mutable double LastHemPaint = 0., HemSeenAt = 0.;
	mutable float Hem = 0.f, HemSpeed = 0.f;
	mutable TArray<FSlateVertex> ShadowVerts, ClothVerts, TrimVerts;
	mutable TArray<SlateIndex> ShadowIndexes, ClothIndexes, TrimIndexes;
	// MoviePlayerは動画の最初の絵が出るまで黒い下地を見せる。その間は出発時と同じポスターで覆う。
	bool IsWaitingForNativeFrame() const;
	mutable TWeakPtr<SViewport> NativeViewport;
	mutable bool bNativeFrameShown = false;
	bool bHoldClosed = false;
	mutable bool bPaintedClosed = false;
	// HoldUntilSteadyの待ち。ゲーム側で描く間隔が短いまま0.2秒続き、動画の絵が出せたら開く。期限を過ぎたら待たない。
	bool IsFilmReady() const;
	bool IsWaitingForSteady(double Now) const;
	// 待つ期限と、今も待っているか。
	mutable TAtomic<double> SteadyHoldUntil{0.};
	mutable TAtomic<bool> bSteadyHolding{false};
	// 出発の幕が開きはじめてから動画を描けた時間。止まっていた分は数えない。前に数えた時刻は描く側ごと。
	mutable TAtomic<double> FilmShownSeconds{0.};
	mutable double LastFilmPaint = 0.;
	// 描く間隔が短いまま続いている始まりと、前に描いた時刻。描く側ごとに数える。
	mutable double SteadySince = 0., LastSteadyPaint = 0.;
	TAtomic<double> ArrivalFilmSeconds{0.};
	// Each renderer owns its frame clock. Only the drawn fraction crosses the MoviePlayer handoff.
	mutable double LastRevealPaint = 0.;
	mutable TAtomic<float> FilmReveal{0.f};
	TWeakPtr<STBLoadingScreen> RevealSource;
	mutable double LastClosePaint = 0.;
	mutable TAtomic<float> ArrivalClosed{0.f};
	int32 Edition = 0;
	ETBLoadingBackdrop Backdrop = ETBLoadingBackdrop::Illustrations;
	TAtomic<bool> bShowNativePoster{false};
	bool bStartMovieWhenReady = false;
	bool bViewportMovieVisible = false;
	double ResumeMovieFrom = 0.;
	// PrepareResumeの行き先（秒）。負なら頼んでいない。その絵が出るまでは動画を出さない。
	double PreparedResumeAt = -1.;
	double PreparedVisibleAt = 0.;
	int32 PreparedReadyTicks = 0;
	// 次に出すときは、先にSeekした位置から続ける（壁時計で合わせ直さない）。
	bool bResumePrepared = false;
	// 読み込みの終わりから続けて出している間。ポスターへは戻さない。
	bool bResumedFromLoad = false;
	TStrongObjectPtr<UMediaPlayer> Player;
	TStrongObjectPtr<UMediaTexture> Film;
	TStrongObjectPtr<UTexture2D> Poster;
	TStrongObjectPtr<UTextureRenderTarget2D> HeldFrame;
	FSlateBrush FilmBrush, PosterBrush, HeldBrush;
	FVector2f StatusSize = FVector2f::ZeroVector;
	TArray<TStrongObjectPtr<UTexture2D>> Textures;
	TArray<FSlateBrush> Brushes;
	TStrongObjectPtr<UFont> Font;
	FText Status;
	float Exit = 0.f;
	TAtomic<double> ArrivalCloseAt{0.};
	double ShownAt = 0;
	double Started = 0;
	// 暗転を始めたあと、おもちゃの周期を止める Elapsed。負なら止めない。
	double ToyEndsAt = -1.0;
	// 1周ごとに替えるおもちゃ。描画のたびに時間から求め直す。
	mutable int32 Loop = -1;
	mutable int32 Toy = 0;
	mutable FRandomStream Random;
};
