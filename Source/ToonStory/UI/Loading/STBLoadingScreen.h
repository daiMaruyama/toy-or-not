// Copyright (c) 2026 Mamodou. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/Font.h"
#include "Math/RandomStream.h"
#include "MediaPlayer.h"
#include "MediaTexture.h"
#include "Styling/SlateBrush.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/SLeafWidget.h"

class UTexture2D;

enum class EMediaEvent;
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
	// 見せる前に、再生位置（秒）へ合わせて止めておく。続きは SetMovieVisible(true) で流しはじめる。まだ開けていなければ false。
	bool PrimeMovie(double Position);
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
		ToyEndsAt = -1.0;
		bHoldClosed = false;
		bPaintedClosed = false;
		LastRevealPaint = 0.;
		FilmReveal.Store(0.f);
	}
	void HoldDepartureCurtain() { bHoldClosed = true; bPaintedClosed = false; }
	bool HasPaintedClosed() const { return bPaintedClosed; }
	bool IsHoldingDeparture() const { return bHoldClosed; }
	float GetFilmReveal() const { return FilmReveal.Load(); }
	double GetLastRevealPaint() const { return LastRevealPaint; }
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
		ShownAt = Other.ShownAt, Started = Other.Started, Exit = 0.f, ToyEndsAt = -1.0;
		Loop = Other.Loop, Toy = Other.Toy;
	}
	// 消え具合。0で出ている、0.5で真っ黒、1で消えきる（下のゲーム画面が明けて見える）。
	void SetExit(float Value);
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
	bool bHoldClosed = false;
	mutable bool bPaintedClosed = false;
	// Each renderer owns its frame clock. Only the drawn fraction crosses the MoviePlayer handoff.
	mutable double LastRevealPaint = 0.;
	mutable TAtomic<float> FilmReveal{0.f};
	int32 Edition = 0;
	ETBLoadingBackdrop Backdrop = ETBLoadingBackdrop::Illustrations;
	TAtomic<bool> bShowNativePoster{false};
	bool bStartMovieWhenReady = false;
	bool bViewportMovieVisible = false;
	double ResumeMovieFrom = 0.;
	// 再生位置を合わせている途中か。Mac は Seek を頼んだ時点で true を返し、終わりは後から通知で届く。
	// 終わるまでは流さず、動画のコマも見せない（古いコマから目的の位置へ飛んで見えるため）。
	bool bSeekPending = false;
	double SeekRequestedAt = 0.;
	FDelegateHandle MediaEventHandle;
	bool RequestSeek(double Position);
	void HandleMediaEvent(EMediaEvent Event);
	TStrongObjectPtr<UMediaPlayer> Player;
	TStrongObjectPtr<UMediaTexture> Film;
	TStrongObjectPtr<UTexture2D> Poster;
	FSlateBrush FilmBrush, PosterBrush;
	FVector2f StatusSize = FVector2f::ZeroVector;
	TArray<TStrongObjectPtr<UTexture2D>> Textures;
	TArray<FSlateBrush> Brushes;
	TStrongObjectPtr<UFont> Font;
	FText Status;
	float Exit = 0.f;
	double ShownAt = 0;
	double Started = 0;
	// 暗転を始めたあと、おもちゃの周期を止める Elapsed。負なら止めない。
	double ToyEndsAt = -1.0;
	// 1周ごとに替えるおもちゃ。描画のたびに時間から求め直す。
	mutable int32 Loop = -1;
	mutable int32 Toy = 0;
	mutable FRandomStream Random;
};
