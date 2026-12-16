// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "STBLoadingScreen.h"
#include "TBLoadingScreenSettings.h"
#include "UI/TBPaperStyle.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Engine/Font.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "RenderingThread.h"
#include "Slate/SlateTextures.h"
#include "TextureResource.h"
#include "FileMediaSource.h"
#include "Fonts/FontMeasure.h"
#include "Fonts/SlateFontInfo.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/Paths.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SViewport.h"

// 両開きの幕。数値は1280x720の画面で決めた。
namespace Curtain
{
	// 閉じたとき真ん中で重ねる幅（片側の幅に対する割合）
	constexpr float Overlap = .04f;
	// 開ききったときは、たたんだ布ごと少し画面の外まで引く
	constexpr float OpenAt = -.06f;
	// 裾の遅れ。0で遅れなし
	constexpr float Lag = .7f;
	constexpr float HemHz = 1.9f, HemDamping = .42f;
	constexpr int32 Folds = 9, FoldSteps = 12, Rows = 40;
	const FVector3f Deep = FVector3f(34, 7, 13) / 255.f;
	const FVector3f Wine = FVector3f(88, 19, 29) / 255.f;
	const FVector3f Velvet = FVector3f(156, 33, 42) / 255.f;
	const FVector3f Lit = FVector3f(212, 70, 64) / 255.f;
	const FVector3f Sheen = FVector3f(255, 160, 140) / 255.f;
	const FVector3f Gold = FVector3f(196, 152, 88) / 255.f;
	const FVector3f GoldLit = FVector3f(226, 196, 136) / 255.f;
	const FVector3f GoldDark = FVector3f(100, 70, 38) / 255.f;

	float FoldPhase(float U, float Seed)
	{
		return 2.f * PI * Folds * U + .55f * FMath::Sin(2.f * PI * U * 2.3f + Seed) + .3f * FMath::Sin(2.f * PI * U * 5.7f + Seed * 1.7f);
	}

	// ひだの山は明るく、谷は暗く。Depthが大きい（たたまれている）ほど陰が深い。
	FVector3f FoldColor(float U, float Seed, float Depth, float Flutter, float Side)
	{
		const float Phase = FoldPhase(U, Seed) + Flutter;
		const float S = FMath::Sin(Phase), C = FMath::Cos(Phase);
		const float A = Depth * (.8f + .2f * FMath::Sin(FMath::FloorToFloat(Folds * U + .5f) * 2.1f + Seed));
		const float Light = FMath::Clamp(.5f + .5f * S * A + .22f * C * A * Side, 0.f, 1.f);
		FVector3f Color = Light < .6f ? FMath::Lerp(Wine, Velvet, Light / .6f) : FMath::Lerp(Velvet, Lit, (Light - .6f) / .4f);
		Color = FMath::Lerp(Color, Deep, FMath::Square(FMath::Clamp(.5f - .5f * S, 0.f, 1.f)) * A * .75f);
		return Color + Sheen * (FMath::Pow(FMath::Max(0.f, FMath::Sin(Phase + .6f * Side)), 12.f) * .3f * A);
	}

	// 照明は舞台に固定する。布が光の中を通っていくように見える。
	float Spotlight(FVector2f Pos, FVector2f Size)
	{
		const float DX = (Pos.X - Size.X * .5f) / (Size.X * .46f), DY = (Pos.Y - Size.Y * .4f) / (Size.Y * .7f);
		return .6f + .55f * FMath::Exp(-(DX * DX + DY * DY));
	}

	FColor ToVertexColor(const FVector3f& Color, float Alpha = 1.f)
	{
		auto Byte = [](float Value) { return uint8(FMath::Clamp(FMath::RoundToInt(Value * 255.f), 0, 255)); };
		return FColor(Byte(Color.X), Byte(Color.Y), Byte(Color.Z), Byte(Alpha));
	}

	// ある高さでの片側の布。Eは端の位置（1で真ん中まで閉じる）。たたまれるほどひだが細く深くなる。
	// 裾が真ん中を行き過ぎても（E>1）、外側の端は画面の端から離さない。
	struct FRow { float Lead, Left, Span, Depth; };
	FRow Row(float Half, float E)
	{
		const float Cloth = Half * (1.f + Overlap), Stack = Half * .075f, Lead = E * Cloth;
		const float Span = FMath::Max(Lead + Stack * FMath::Max(1.f - E, 0.f), Stack * .6f);
		return {Lead, Lead - Span, Span, FMath::Clamp(.55f + .45f * (Cloth / Span - 1.f) / 3.f, .55f, 1.f)};
	}

	void AddGrid(TArray<SlateIndex>& Indexes, int32 Base, int32 Cols, int32 RowCount)
	{
		for (int32 J = 0; J + 1 < RowCount; ++J)
			for (int32 I = 0; I + 1 < Cols; ++I)
			{
				const SlateIndex A = SlateIndex(Base + J * Cols + I), B = A + 1, D = SlateIndex(A + Cols), C = D + 1;
				Indexes.Append({A, B, C, A, C, D});
			}
	}
}

const TCHAR* STBLoadingScreen::MovieName(int32 Index)
{
	static const TCHAR* const Movies[] = {TEXT("ComicDuck"), TEXT("ComicDinosaur"), TEXT("ComicCar")};
	static_assert(UE_ARRAY_COUNT(Movies) == EditionCount);
	return Movies[FMath::Clamp(Index, 0, EditionCount - 1)];
}

void STBLoadingScreen::Construct(const FArguments& InArgs)
{
	const auto* Settings = GetDefault<UTBLoadingScreenSettings>();
	Backdrop = InArgs._Backdrop;
	Edition = InArgs._Edition;
	Poster.Reset(InArgs._Poster);
	PosterBrush.SetResourceObject(Poster.Get());
	if (Backdrop == ETBLoadingBackdrop::ViewportMovie)
	{
		Player.Reset(NewObject<UMediaPlayer>());
		Film.Reset(NewObject<UMediaTexture>());
		Film->NewStyleOutput = true;
		Film->SetMediaPlayer(Player.Get());
		Film->UpdateResource();
		FilmBrush.SetResourceObject(Film.Get());
		auto* Source = NewObject<UFileMediaSource>(Player.Get());
		Source->SetFilePath(FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Movies") /
		                                                      (FString(MovieName(Edition)) + TEXT(".mp4"))));
		FMediaPlayerOptions Options;
		Options.PlayOnOpen = EMediaPlayerOptionBooleanOverride::Disabled;
		Options.Loop = EMediaPlayerOptionBooleanOverride::Enabled;
		Player->OpenSourceWithOptions(Source, Options);
		SetMovieVisible(true);
	}
	Font.Reset(TBPaper::Font(GetTransientPackage(), Backdrop != ETBLoadingBackdrop::Illustrations));
	// 幕の毛並み。縦に流れる細かいむらを、毎回同じ種から作る。
	{
		constexpr int32 N = 256;
		TArray<float> Raw;
		Raw.SetNumUninitialized(N * N);
		uint32 Seed = 12345;
		for (float& Value : Raw)
		{
			Seed = Seed * 1103515245u + 12345u;
			Value = float(Seed >> 8) / float(1 << 24);
		}
		TArray<uint8> Pixels;
		Pixels.SetNumUninitialized(N * N * 4);
		for (int32 Y = 0; Y < N; ++Y)
			for (int32 X = 0; X < N; ++X)
			{
				float Streak = 0.f;
				for (int32 K = -4; K <= 4; ++K) Streak += Raw[((Y + K + N) % N) * N + X] / 9.f;
				const float Value = .84f + .16f * FMath::Clamp((Streak - .5f) * 3.f + .5f, 0.f, 1.f) + .04f * (Raw[Y * N + X] - .5f);
				const uint8 Byte = uint8(FMath::Clamp(FMath::RoundToInt(Value * 255.f), 0, 255));
				FMemory::Memset(&Pixels[(Y * N + X) * 4], Byte, 3);
				Pixels[(Y * N + X) * 4 + 3] = 255;
			}
		Pile.Reset(UTexture2D::CreateTransient(N, N, PF_B8G8R8A8, NAME_None, Pixels));
		PileBrush.SetResourceObject(Pile.Get());
	}
	Restart();
	SetClipping(EWidgetClipping::ClipToBounds);
	SetVisibility(EVisibility::HitTestInvisible);
	if (Backdrop != ETBLoadingBackdrop::Illustrations) return;
	// ロード中に消されないよう、絵とフォントはここで読み込んで持っておく。
	for (const auto& Path : Settings->Toys)
	{
		if (UTexture2D* Texture = Path.LoadSynchronous())
		{
			Textures.Emplace(Texture);
			FSlateBrush Brush;
			Brush.SetResourceObject(Texture);
			Brush.ImageSize = FVector2D(Texture->GetSurfaceWidth(), Texture->GetSurfaceHeight());
			Brushes.Add(Brush);
		}
	}
	Random.Initialize(int32(FPlatformTime::Cycles()));
	// 始まった瞬間から、おもちゃがもう顔を出している。途中で切れても不自然にならないように。
	Started = FPlatformTime::Seconds() - Settings->PeekSeconds * .4;
}

STBLoadingScreen::~STBLoadingScreen()
{
	if (Player.IsValid()) Player->Close();
}

void STBLoadingScreen::SetViewportPoster(UTexture2D* Texture)
{
	check(IsInGameThread() && Backdrop == ETBLoadingBackdrop::ViewportMovie);
	Poster.Reset(Texture);
	PosterBrush.SetResourceObject(Texture);
}

void STBLoadingScreen::SetMovieVisible(bool bVisible, double MovieStartedAt)
{
	bViewportMovieVisible = bVisible;
	bStartMovieWhenReady = bVisible;
	// 先にSeekしてあるなら、壁時計では合わせ直さない（MoviePlayerが止まっていた分だけ先へ飛ぶため）。
	ResumeMovieFrom = bResumePrepared ? 0. : MovieStartedAt;
	if (bVisible) bResumePrepared = false;
	PreparedVisibleAt = bVisible && PreparedResumeAt >= 0. ? FPlatformTime::Seconds() : 0.;
	if (!bVisible && Player.IsValid() && Player->IsPlaying()) Player->Pause();
}

void STBLoadingScreen::PrepareResume(double Seconds)
{
	if (!Player.IsValid() || !Player->IsReady()) return;
	const double Duration = Player->GetDuration().GetTotalSeconds();
	if (Duration <= 0.) return;
	PreparedResumeAt = FMath::Fmod(FMath::Max(Seconds, 0.), Duration);
	bResumePrepared = true;
	bResumedFromLoad = true;
	// MoviePlayerが止まってから引き継ぐまでの間にも1フレーム描かれる。そのコマが出せるようになり次第、ポスターではなくこれを出す。
	bViewportMovieVisible = true;
	if (Player->IsPlaying()) Player->Pause();
	Player->Seek(FTimespan::FromSeconds(PreparedResumeAt));
}

void STBLoadingScreen::HoldNativeFrame(const STBLoadingScreen& Native)
{
	check(IsInGameThread() && Backdrop == ETBLoadingBackdrop::ViewportMovie);
	const TSharedPtr<SViewport> Viewport = Native.NativeViewport.Pin();
	TSharedPtr<ISlateViewport> Interface = Viewport ? Viewport->GetViewportInterface().Pin() : nullptr;
	const FIntPoint Size = Interface ? Interface->GetSize() : FIntPoint::ZeroValue;
	if (Size.X <= 2 || Size.Y <= 2) return;
	auto* Target = NewObject<UTextureRenderTarget2D>();
	// 動画の絵はsRGBのまま入っているので、そのまま写してsRGBとして読ませる。
	Target->InitCustomFormat(Size.X, Size.Y, PF_B8G8R8A8, false);
	// 写せなかったときは、いつもの暗い下地と同じ色で埋めておく。
	Target->ClearColor = FLinearColor::FromSRGBColor(FColor(35, 30, 24));
	Target->UpdateResourceImmediate(true);
	HeldFrame.Reset(Target);
	HeldBrush.SetResourceObject(Target);
	FTextureRenderTargetResource* Resource = Target->GameThread_GetRenderTargetResource();
	// MoviePlayerの絵は描画スレッドで差し替わるので、写すのも描画スレッドで行う。
	ENQUEUE_RENDER_COMMAND(TBHoldNativeFrame)([Interface, Resource](FRHICommandListImmediate& RHICmdList)
	{
		FSlateShaderResource* Source = Interface->GetViewportRenderTargetTexture();
		FRHITexture* From = Source && Source->GetType() == ESlateShaderResource::NativeTexture
		                        ? static_cast<FSlateTexture2DRHIRef*>(Source)->GetTypedResource().GetReference()
		                        : nullptr;
		FRHITexture* To = Resource ? Resource->GetRenderTargetTexture().GetReference() : nullptr;
		const bool bCopy = From && To && From->GetDesc().Extent == To->GetDesc().Extent && From->GetDesc().Format == To->GetDesc().Format;
		if (!bCopy) return;
		RHICmdList.Transition({FRHITransitionInfo(From, ERHIAccess::Unknown, ERHIAccess::CopySrc),
		                       FRHITransitionInfo(To, ERHIAccess::Unknown, ERHIAccess::CopyDest)});
		RHICmdList.CopyTexture(From, To, FRHICopyTextureInfo());
		RHICmdList.Transition({FRHITransitionInfo(From, ERHIAccess::CopySrc, ERHIAccess::SRVMask),
		                       FRHITransitionInfo(To, ERHIAccess::CopyDest, ERHIAccess::SRVMask)});
	});
}

void STBLoadingScreen::Tick(const FGeometry&, double, float)
{
	// 先にSeekした位置の絵が出たら、動画を出してよい。行き先より手前の絵（先頭など）は出さない。
	if (PreparedResumeAt >= 0. && Player.IsValid())
	{
		const double Shown = Player->GetDisplayTime().GetTotalSeconds();
		// 絵が届かないときでも、引き継いでから0.5秒で待つのをやめる。
		const bool bGaveUp = PreparedVisibleAt > 0. && FPlatformTime::Seconds() - PreparedVisibleAt > .5;
		// 再生位置が行き先になっても、テクスチャの中身が替わるのは描画の後になる。数フレーム待ってから出す。
		PreparedReadyTicks = Shown >= PreparedResumeAt - .05 && Shown <= PreparedResumeAt + 1. ? PreparedReadyTicks + 1 : 0;
		if (PreparedReadyTicks >= 3 || bGaveUp)
		{
			PreparedReadyTicks = 0;
			PreparedResumeAt = -1.;
			PreparedVisibleAt = 0.;
		}
	}
	if (HeldFrame.IsValid() && PreparedResumeAt < 0. && Film.IsValid() && Film->GetWidth() > 2 && Film->GetHeight() > 2) HeldFrame.Reset();
	if (!bStartMovieWhenReady || !Player.IsValid() || !Player->IsReady()) return;
	if (ResumeMovieFrom > 0.)
	{
		// Match the native stream's current position when map travel hands off to the game viewport.
		const double Duration = Player->GetDuration().GetTotalSeconds();
		if (Duration > 0.)
			Player->Seek(FTimespan::FromSeconds(FMath::Fmod(FPlatformTime::Seconds() - ResumeMovieFrom, Duration)));
		ResumeMovieFrom = 0.;
	}
	bStartMovieWhenReady = !Player->Play();
}

void STBLoadingScreen::SetStatus(const FText& Text)
{
	Status = Text;
	if (Backdrop != ETBLoadingBackdrop::Illustrations && Font.IsValid())
		StatusSize = FVector2f(FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Status, FSlateFontInfo(Font.Get(), 23)));
}

bool STBLoadingScreen::IsWaitingForNativeFrame() const
{
	if (Backdrop != ETBLoadingBackdrop::NativeMovie || bNativeFrameShown) return false;
	TSharedPtr<SViewport> Viewport = NativeViewport.Pin();
	if (!Viewport)
	{
		// 動画を映すSViewportは、この絵と同じSOverlayの別の枠にある。
		TFunction<TSharedPtr<SViewport>(const TSharedRef<SWidget>&)> Find = [&](const TSharedRef<SWidget>& Widget) -> TSharedPtr<SViewport>
		{
			if (Widget->GetType() == TEXT("SViewport")) return StaticCastSharedRef<SViewport>(Widget);
			FChildren* Children = Widget->GetChildren();
			for (int32 Index = 0; Children && Index < Children->Num(); ++Index)
				if (TSharedPtr<SViewport> Found = Find(Children->GetChildAt(Index))) return Found;
			return nullptr;
		};
		TSharedPtr<SWidget> Parent = GetParentWidget();
		for (int32 Depth = 0; Parent && !Viewport && Depth < 4; ++Depth, Parent = Parent->GetParentWidget())
			Viewport = Find(Parent.ToSharedRef());
		if (!Viewport) return false;
		NativeViewport = Viewport;
	}
	const TSharedPtr<ISlateViewport> Interface = Viewport->GetViewportInterface().Pin();
	bNativeFrameShown = Interface && Interface->GetViewportRenderTargetTexture();
	return !bNativeFrameShown;
}

// ゲーム側で動画の絵を出せるか（先にSeekした位置の絵が出せるか）。動画を出す前は出せないとみなし、ポスターの上では開かない。
bool STBLoadingScreen::IsFilmReady() const
{
	return bViewportMovieVisible && PreparedResumeAt < 0. && Film.IsValid() && Film->GetWidth() > 2 && Film->GetHeight() > 2;
}

bool STBLoadingScreen::IsWaitingForSteady(double Now) const
{
	if (!bSteadyHolding.Load()) return false;
	if (SteadyHoldUntil.Load() <= 0.) SteadyHoldUntil.Store(Now + 1.5);
	const bool bTimedOut = Now >= SteadyHoldUntil.Load();
	// 読み終えてゲーム側に替わる直後に止まりやすいので、MoviePlayerの間は落ち着いていても開かない。
	if (Backdrop != ETBLoadingBackdrop::ViewportMovie && !bTimedOut) return true;
	if (LastSteadyPaint <= 0. || Now - LastSteadyPaint > .05) SteadySince = Now;
	LastSteadyPaint = Now;
	if ((Now - SteadySince < .2 || !IsFilmReady()) && !bTimedOut) return true;
	bSteadyHolding.Store(false);
	return false;
}

bool STBLoadingScreen::IsToyHidden() const
{
	const auto* Settings = GetDefault<UTBLoadingScreenSettings>();
	const double Period = Settings->PeekSeconds + Settings->RunSeconds + Settings->HiddenSeconds;
	const double T = FMath::Fmod(FPlatformTime::Seconds() - Started, Period);
	// 隠れたあとの間が0なら、隠れきる瞬間がないので待たない。
	return Brushes.IsEmpty() || Settings->HiddenSeconds <= 0.f || T >= Settings->PeekSeconds + Settings->RunSeconds;
}

void STBLoadingScreen::SetExit(float Value)
{
	const float Old = Exit;
	Exit = FMath::Clamp(Value, 0.f, 1.f);
	if (Backdrop != ETBLoadingBackdrop::Illustrations) return;
	const auto* Settings = GetDefault<UTBLoadingScreenSettings>();
	if (Exit <= 0.f) ToyEndsAt = -1.0;
	else if (Old <= 0.f)
		ToyEndsAt = ToyStopElapsed(FPlatformTime::Seconds() - Started, Settings->PeekSeconds, Settings->RunSeconds, Settings->HiddenSeconds);
}

double STBLoadingScreen::ToyStopElapsed(double Elapsed, double Peek, double Run, double Hidden)
{
	const double Period = Peek + Run + Hidden;
	if (Period <= 0.0) return Elapsed;
	const double CycleStart = Elapsed - FMath::Fmod(Elapsed, Period);
	// 隠れる間が0でも、次の周には入らない。
	return FMath::Min(CycleStart + FMath::Max(Elapsed - CycleStart, Peek + Run), CycleStart + Period - KINDA_SMALL_NUMBER);
}

int32 STBLoadingScreen::PaintCurtain(FSlateWindowElementList& Out, const FGeometry& Geometry, int32 Layer, float Cover) const
{
	using namespace Curtain;
	const FVector2f Size(Geometry.GetLocalSize());
	const float W = Size.X, H = Size.Y, Half = W * .5f, S = H / 720.f, Cloth = Half * (1.f + Overlap);
	const float Target = OpenAt + (1.f - OpenAt) * Cover;
	// 裾はばねで上のレールを追う。止まった画面が明けたときに暴れないよう、1回に進める時間には上限を付ける。
	const double Now = FPlatformTime::Seconds();
	if (LastHemPaint <= 0.)
	{
		Hem = Target;
		HemSpeed = 0.f;
	}
	else
	{
		constexpr float Omega = 2.f * PI * HemHz, Step = 1.f / 240.f;
		for (float Left = float(FMath::Min(Now - LastHemPaint, 1. / 30.)); Left > 0.f; Left -= Step)
		{
			const float Dt = FMath::Min(Step, Left);
			HemSpeed += (Omega * Omega * (Target - Hem) - 2.f * HemDamping * Omega * HemSpeed) * Dt;
			Hem += HemSpeed * Dt;
			// 左右の布は真ん中でぶつかって止まる。勢いで越えると、開きはじめに裾だけがさらに閉じる動きになる。
			if (Hem > 1.f)
			{
				Hem = 1.f;
				HemSpeed = FMath::Min(HemSpeed, 0.f);
			}
		}
	}
	LastHemPaint = HemSeenAt = Now;
	// 閉じきったときは必ず覆いきり、開ききったときは必ず画面の外に出るよう、両端では裾の遅れを詰める。
	auto EdgeAt = [&](float Y)
	{
		const float Delay = (Hem - Target) * Lag * FMath::Pow(Y / H, 1.5f);
		return Target + FMath::Clamp(Delay, Cover - 1.03f, Cover + .05f);
	};
	const float Flutter = FMath::Clamp(FMath::Abs(Hem - Target) * 3.f, 0.f, 1.f) * .8f * FMath::Min(Lag, 1.f);
	const float Ripple = float(FMath::Fmod(Now * 7., 2. * PI));
	const FSlateRenderTransform& Transform = Geometry.GetAccumulatedRenderTransform();
	auto Vertex = [&](FVector2f Pos, const FVector3f& Color, float Alpha = 1.f, FVector2f UV = FVector2f::ZeroVector)
	{
		return FSlateVertex::Make(Transform, Pos, UV, ToVertexColor(Color, Alpha));
	};
	FSlateRenderer* Renderer = FSlateApplication::Get().GetRenderer();
	if (!WhiteHandle.IsValid()) WhiteHandle = Renderer->GetResourceHandle(*FCoreStyle::Get().GetBrush("WhiteBrush"));
	if (!PileHandle.IsValid()) PileHandle = Renderer->GetResourceHandle(PileBrush);
	auto Flush = [&](TArray<FSlateVertex>& Verts, TArray<SlateIndex>& Indexes, const FSlateResourceHandle& Handle, ESlateBatchDrawFlag Flags)
	{
		FSlateDrawElement::MakeCustomVerts(Out, Layer++, Handle, Verts, Indexes, nullptr, 0, 0, ESlateDrawEffect::None, Flags);
		Verts.Reset();
		Indexes.Reset();
	};
	// 右の布は左の布を裏返して置く。ひだの並びは種を変えて、左右で同じ形にしない。
	const float Sides[] = {1.f, -1.f}, Seeds[] = {.7f, 2.3f};
	// 端が後ろの画面に落とす影。両方の布より下に描く。
	for (const float Side : Sides)
	{
		const int32 Base = ShadowVerts.Num();
		for (int32 J = 0; J <= Rows; ++J)
		{
			const float Y = H * J / Rows, Lead = Row(Half, EdgeAt(Y)).Lead, X = Side > 0.f ? Lead : W - Lead;
			ShadowVerts.Add(Vertex({X, Y}, FVector3f::ZeroVector, .45f));
			ShadowVerts.Add(Vertex({X + Side * 22.f * S, Y}, FVector3f::ZeroVector, .15f));
			ShadowVerts.Add(Vertex({X + Side * 70.f * S, Y}, FVector3f::ZeroVector, 0.f));
		}
		AddGrid(ShadowIndexes, Base, 3, Rows + 1);
	}
	Flush(ShadowVerts, ShadowIndexes, WhiteHandle, ESlateBatchDrawFlag::None);
	for (int32 Panel = 0; Panel < 2; ++Panel)
	{
		const float Side = Sides[Panel], Seed = Seeds[Panel];
		auto ScreenX = [&](float X) { return Side > 0.f ? X : W - X; };
		// 布。毛並みの模様は布と一緒に動き、照明は画面に固定する。
		constexpr int32 Cols = Folds * FoldSteps;
		for (int32 J = 0; J <= Rows; ++J)
		{
			const float Y = H * J / Rows, YN = Y / H, Wave = Flutter * FMath::Pow(YN, 1.5f);
			const FRow R = Row(Half, EdgeAt(Y));
			const float Shade = (.62f + .38f * FMath::SmoothStep(0.f, .1f, YN)) * (1.f - .2f * FMath::SmoothStep(.84f, 1.f, YN));
			for (int32 I = 0; I <= Cols; ++I)
			{
				const float U = float(I) / Cols;
				const FVector2f Pos(ScreenX(R.Left + U * R.Span), Y);
				const FVector3f Color = FoldColor(U, Seed, R.Depth, Wave * FMath::Sin(2.f * PI * U * 2.5f - Ripple), Side);
				ClothVerts.Add(Vertex(Pos, Color * (Shade * Spotlight(Pos, Size)), 1.f, FVector2f((U * Cloth / S + Seed * 300.f) / 256.f, Y / S / 256.f)));
			}
			// 布の端の厚み
			const float X = ScreenX(R.Lead);
			const FVector3f Dark = Deep * Spotlight({X, Y}, Size);
			TrimVerts.Add(Vertex({X - Side * 1.5f * S, Y}, Dark));
			TrimVerts.Add(Vertex({X + Side * 2.5f * S, Y}, Dark));
		}
		AddGrid(ClothIndexes, 0, Cols + 1, Rows + 1);
		AddGrid(TrimIndexes, 0, 2, Rows + 1);
		// 裾の金の縁取りと房。房は裾の遅れに合わせて斜めになる。
		const float BraidY = H * .958f, BraidH = H * .011f;
		const FRow Braid = Row(Half, EdgeAt(BraidY));
		constexpr int32 BraidCols = Folds * 8;
		int32 Base = TrimVerts.Num();
		for (int32 K = 0; K <= 1; ++K)
			for (int32 I = 0; I <= BraidCols; ++I)
			{
				const float U = float(I) / BraidCols, Crest = FMath::Sin(FoldPhase(U, Seed));
				const FVector2f Pos(ScreenX(Braid.Left + U * Braid.Span), BraidY + 3.f * S * Crest * Braid.Depth + K * BraidH);
				const FVector3f Color = FMath::Lerp(GoldDark, GoldLit, FMath::Clamp(.45f + .5f * Crest, 0.f, 1.f));
				TrimVerts.Add(Vertex(Pos, Color * (Spotlight(Pos, Size) * (K ? .8f : 1.f))));
			}
		AddGrid(TrimIndexes, Base, BraidCols + 1, 2);
		const FRow Top = Row(Half, EdgeAt(BraidY + BraidH)), Bottom = Row(Half, EdgeAt(H));
		const int32 Strands = FMath::RoundToInt(Cloth / S / 5.5f);
		const float Width = 2.2f * S * FMath::Clamp(Top.Span / Cloth * 1.5f, .4f, 1.f);
		for (int32 K = 0; K < Strands; ++K)
		{
			const float U = (K + .5f) / Strands, Crest = FMath::Sin(FoldPhase(U, Seed));
			const float Y = BraidY + BraidH + 3.f * S * Crest * Top.Depth;
			const float X0 = ScreenX(Top.Left + U * Top.Span), X1 = ScreenX(Bottom.Left + U * Bottom.Span);
			const FVector3f Color = FMath::Lerp(GoldDark, Gold, .7f + .3f * FMath::Sin(K * 2.7f)) * Spotlight({X0, Y}, Size);
			Base = TrimVerts.Num();
			TrimVerts.Add(Vertex({X0 - Width * .5f, Y}, Color));
			TrimVerts.Add(Vertex({X0 + Width * .5f, Y}, Color));
			TrimVerts.Add(Vertex({X1 - Width * .5f, H + 4.f * S}, Color * .65f));
			TrimVerts.Add(Vertex({X1 + Width * .5f, H + 4.f * S}, Color * .65f));
			AddGrid(TrimIndexes, Base, 2, 2);
		}
		// 真ん中で重なるとき、右の布が左の布と縁取りの上に来る。
		Flush(ClothVerts, ClothIndexes, PileHandle, ESlateBatchDrawFlag::TileU | ESlateBatchDrawFlag::TileV);
		Flush(TrimVerts, TrimIndexes, WhiteHandle, ESlateBatchDrawFlag::None);
	}
	return Layer;
}

int32 STBLoadingScreen::OnPaint(const FPaintArgs&, const FGeometry& Geometry, const FSlateRect&,
                                FSlateWindowElementList& Out, int32 Layer, const FWidgetStyle&, bool) const
{
	const auto* Settings = GetDefault<UTBLoadingScreenSettings>();
	const double Now = FPlatformTime::Seconds();
	// 着いたときの幕は、閉じはじめる時刻が来たら、最後に描いた位置から進める。画面が止まっても、明けたときに閉じきった位置へ飛ばない。
	// 動画を見せる時間が決まっていれば、出発の幕が開きはじめてから描けた時間で数える。
	const double Closing = ArrivalCloseAt.Load();
	float ShownExit = Exit;
	if (Closing > 0. && Now >= Closing && CanCloseFilm())
	{
		const double Duration = Settings->FadeOutSeconds * .5;
		const double Step = LastClosePaint > 0. ? FMath::Clamp(Now - LastClosePaint, 0., Duration / 6.) : 0.;
		LastClosePaint = Now;
		const float Closed = Duration > 0. ? FMath::Min(.5f, GetArrivalClosed() + float(Step / Duration) * .5f) : .5f;
		ArrivalClosed.Store(Closed);
		ShownExit = FMath::Max(Exit, Closed);
	}
	const FVector2f Size = FVector2f(Geometry.GetLocalSize());
	const float W = Size.X, H = Size.Y;
	if (W <= 0 || H <= 0 || ShownExit >= 1.f)
	{
		DropHem(Now);
		return Layer;
	}
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("WhiteBrush");
	// Full coverage at the midpoint hides the switch between the film and the world.
	float In = Settings->FadeInSeconds > 0.f
	                     ? FMath::Clamp(float(Now - ShownAt) / Settings->FadeInSeconds, 0.f, 1.f)
	                     : 1.f;
	if (bHoldClosed && In >= .5f)
	{
		bPaintedClosed = true;
		return PaintCurtain(Out, Geometry, Layer, 1.f);
	}
	if (In >= .5f && ShownExit <= 0.f && Backdrop != ETBLoadingBackdrop::Illustrations)
	{
		const double Duration = Settings->FadeInSeconds * .5;
		// The game thread can stall for a whole opening during travel. Resume at the last
		// visible position and limit long frame steps so the cloth still moves on screen.
		// 描画が落ち着くのを待つ間は、今の位置（まだ開いていなければ閉じたまま）で止めておく。
		// 読み込みの後、引き継ぐより先に描くときは、MoviePlayerが描いた位置のまま出す。
		const TSharedPtr<STBLoadingScreen> Source = RevealSource.Pin();
		if (Source) FilmReveal.Store(FMath::Max(GetFilmReveal(), Source->GetFilmReveal()));
		const double Step = !Source && LastRevealPaint > 0. && !IsWaitingForSteady(Now) ? FMath::Clamp(Now - LastRevealPaint, 0., Duration / 6.) : 0.;
		LastRevealPaint = Now;
		const float Reveal = Duration > 0. ? FMath::Min(1.f, GetFilmReveal() + float(Step / Duration)) : 1.f;
		FilmReveal.Store(Reveal);
		In = .5f + Reveal * .5f;
		// 開きはじめてからは、描けた間だけ動画を見せた時間に足す。長く止まった分は0.25秒までしか数えない。
		if (Reveal > 0.f)
		{
			if (LastFilmPaint > 0.) FilmShownSeconds.Store(FilmShownSeconds.Load() + FMath::Min(Now - LastFilmPaint, .25));
			LastFilmPaint = Now;
		}
	}
	auto Rectangle = [&](int32 At, float X, float Y, float Width, float Height, FLinearColor Color)
	{
		if (Width <= 0 || Height <= 0) return;
		FSlateDrawElement::MakeBox(Out, At, Geometry.ToPaintGeometry(FVector2f(Width, Height),
			FSlateLayoutTransform(FVector2f(X, Y))), White, ESlateDrawEffect::None, Color);
	};
	if (Backdrop == ETBLoadingBackdrop::ViewportMovie && ShownExit <= 0.f && In < .5f)
	{
		return PaintCurtain(Out, Geometry, Layer, FMath::SmoothStep(0.f, .5f, In));
	}
	auto Curtain = [&](int32 At) -> int32
	{
		if (ShownExit > 0.f && ShownExit < .5f) return PaintCurtain(Out, Geometry, At, FMath::SmoothStep(0.f, .5f, ShownExit));
		if (ShownExit >= .5f) return PaintCurtain(Out, Geometry, At, 1.f - FMath::SmoothStep(.5f, 1.f, ShownExit));
		if (In < 1.f) return PaintCurtain(Out, Geometry, At, 1.f - FMath::SmoothStep(.5f, 1.f, In));
		DropHem(Now);
		return At;
	};
	if (ShownExit >= .5f)
	{
		return Curtain(Layer);
	}
	static const FSlateRoundedBoxBrush Rounded(FLinearColor::White, 8.f);
	// Let Slate derive the radius from each element's height, including tiny dots and shadows.
	static const FSlateRoundedBoxBrush Pill(FLinearColor::White);
	const float S = FMath::Min(W / 1280.f, H / 720.f);
	if (Backdrop != ETBLoadingBackdrop::Illustrations)
	{
		// During a blocking map load the native movie viewport paints underneath this widget.
		// The game viewport displays the matching still until the first frame has decoded.
		const bool bNativePoster = bShowNativePoster.Load();
		// MoviePlayerの絵待ちの間は、出発のときと同じポスターを出す。
		const bool bNativeWaiting = IsWaitingForNativeFrame();
		if (Backdrop == ETBLoadingBackdrop::ViewportMovie || bNativePoster || bNativeWaiting)
		{
			FSlateDrawElement::MakeBox(Out, Layer++, Geometry.ToPaintGeometry(), White, ESlateDrawEffect::None,
			                           FLinearColor::FromSRGBColor(FColor(35, 30, 24)));
			// 先にSeekしたコマを待つ間は、ポスターに戻さず、MoviePlayerから写した絵を出す。
			// 引き継いだあとは、Seekの直後にテクスチャが空になってもポスターには戻さない（動画の途中から静止画へ戻って見える）。
			const FSlateBrush* Frame = Poster.IsValid() && PreparedResumeAt < 0. && !bResumedFromLoad ? &PosterBrush : nullptr;
			if (bViewportMovieVisible && PreparedResumeAt < 0. && Film.IsValid() && Film->GetWidth() > 2 && Film->GetHeight() > 2) Frame = &FilmBrush;
			else if (bViewportMovieVisible && HeldFrame.IsValid()) Frame = &HeldBrush;
			if (Frame)
			{
				const FVector2f FilmSize(1280 * S, 720 * S);
				FSlateDrawElement::MakeBox(Out, Layer++, Geometry.ToPaintGeometry(FilmSize, FSlateLayoutTransform((Size - FilmSize) * .5f)),
				                           Frame, ESlateDrawEffect::None, FLinearColor::White);
			}
		}
		if (!Status.IsEmpty() && Font.IsValid())
		{
			const float CaptionW = (StatusSize.X + 82.f) * S, CaptionH = 53.f * S;
			const float X = Edition == 1 ? (W - 1280 * S) * .5f + 59.f * S : (W + 1280 * S) * .5f - 59.f * S - CaptionW;
			const float Y = (H + 720 * S) * .5f - 56.f * S - CaptionH;
			const auto Ink = FLinearColor::FromSRGBColor(FColor(30, 52, 57));
			const FColor Stock[] = {FColor(251, 211, 124), FColor(160, 210, 186), FColor(255, 175, 129)};
			Rectangle(Layer++, X + 3*S, Y + 4*S, CaptionW, CaptionH, Ink);
			Rectangle(Layer++, X, Y, CaptionW, CaptionH, Ink);
			Rectangle(Layer++, X + 2*S, Y + 2*S, CaptionW - 4*S, CaptionH - 4*S,
				FLinearColor::FromSRGBColor(Stock[Edition]));
			FSlateDrawElement::MakeText(Out, Layer++, Geometry.ToPaintGeometry(StatusSize,
				FSlateLayoutTransform(S, FVector2f(X + 14*S, Y + (CaptionH - StatusSize.Y * S) * .5f))),
				Status, FSlateFontInfo(Font.Get(), 23), ESlateDrawEffect::None, Ink);
			const float Start = X + CaptionW - 53*S;
			Rectangle(Layer++, Start, Y + 13*S, S, 27*S, Ink.CopyWithNewOpacity(.5f));
			for (int32 Dot = 0; Dot < 3; ++Dot)
			{
				const float Beat = .68f + .32f * FMath::Cos(float(FMath::Fmod(FPlatformTime::Seconds() - ShownAt, 1.65)) * 3.81f - Dot * .75f);
				const FVector2f Pos(Start + (10 + 11*Dot)*S, Y + (24 - 2*Beat)*S);
				FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(6*S, 6*S),
					FSlateLayoutTransform(Pos)), &Pill, ESlateDrawEffect::None, Ink.CopyWithNewOpacity(Beat));
			}
			++Layer;
		}
		return Curtain(Layer);
	}
	auto Box = [&](const FSlateBrush* Brush, float X, float Y, float BW, float BH, FLinearColor Color)
	{
		FSlateDrawElement::MakeBox(Out, Layer, Geometry.ToPaintGeometry(FVector2f(BW, BH), FSlateLayoutTransform(FVector2f(X, Y))),
		                           Brush, ESlateDrawEffect::None, Color);
	};
	auto Shade = [](FLinearColor Color, float Scale)
	{
		return FLinearColor(Color.R * Scale, Color.G * Scale, Color.B * Scale, Color.A);
	};

	// Quiet paper backdrop. Keep the animation as one small scene, without a title or logo.
	const FLinearColor Wall = FMath::Lerp(TBPaper::Paper, Settings->WallColor, .035f);
	const FLinearColor Floor = FMath::Lerp(TBPaper::Cream, Settings->FloorColor, .08f);
	const float FloorY = H * .5f + 55 * S;
	FSlateDrawElement::MakeGradient(
	    Out, Layer, Geometry.ToPaintGeometry(),
	    {FSlateGradientStop(FVector2D(0, 0), Wall),
	     FSlateGradientStop(FVector2D(0, H), TBPaper::Cream)},
	    Orient_Horizontal);
	++Layer;
	// A pale rug and a fine base line give the cutout toys somewhere to stand.
	Box(&Pill, W * .5f - 456 * S, FloorY - 10 * S, 912 * S, 57 * S, Floor.CopyWithNewOpacity(.6f));
	Box(&Pill, W * .5f - 417 * S, FloorY + 3 * S, 834 * S, 2 * S,
	    TBPaper::Muted.CopyWithNewOpacity(.18f));
	++Layer;

	// おもちゃ。積み木の陰から顔を出し、様子を見てから、箱の陰へ跳ねながら走る。
	const float BlockRight = W * .5f - 250 * S, BoxLeft = W * .5f + 250 * S;
	const float Peek = Settings->PeekSeconds, Run = Settings->RunSeconds;
	const double Period = Peek + Run + Settings->HiddenSeconds;
	double Elapsed = FPlatformTime::Seconds() - Started;
	// 暗転が始まったら、始まった周の中で止める。
	if (ToyEndsAt >= 0.0) Elapsed = FMath::Min(Elapsed, ToyEndsAt);
	const int32 Current = int32(Elapsed / Period);
	const float T = float(Elapsed - Current * Period);
	if (Current != Loop && Brushes.Num() > 0)
	{
		// 続けて同じおもちゃが出ないように選ぶ。
		const int32 Next = Brushes.Num() > 1 ? (Toy + 1 + Random.RandRange(0, Brushes.Num() - 2)) % Brushes.Num() : 0;
		Toy = Loop < 0 ? Random.RandRange(0, Brushes.Num() - 1) : Next;
		Loop = Current;
	}
	if (Brushes.IsValidIndex(Toy) && T < Peek + Run)
	{
		const FSlateBrush& Brush = Brushes[Toy];
		const float ToyH = 720 * S * Settings->ToyHeight * .82f;
		const float ToyW = ToyH * float(Brush.ImageSize.X / FMath::Max(Brush.ImageSize.Y, 1.0));
		const float PeekX = BlockRight - ToyW * .45f;
		float X, Lift = 0, Angle = 0;
		bool bLookBack = false;
		if (T < Peek)
		{
			// そっと出てきて、きょろきょろと後ろを振り返る。
			const float Out01 = FMath::InterpEaseOut(0.f, 1.f, FMath::Min(T / .35f, 1.f), 2.f);
			X = FMath::Lerp(BlockRight - ToyW, PeekX, Out01);
			Lift = FMath::Abs(FMath::Sin(T * 7.f)) * 3 * S;
			bLookBack = T > Peek * .45f && T < Peek * .75f;
		}
		else
		{
			const float U = (T - Peek) / Run;
			X = FMath::Lerp(PeekX, BoxLeft + ToyW * .15f, FMath::InterpEaseInOut(0.f, 1.f, U, 1.6f));
			const float Hop = FMath::Sin(U * Settings->Hops * PI);
			Lift = FMath::Abs(Hop) * 20 * S;
			Angle = FMath::DegreesToRadians(-5.f + 6.f * FMath::Sin(U * Settings->Hops * 2.f * PI));
		}
		// 影は床に残し、体だけ跳ねる。
		Box(&Pill, X + ToyW * .2f, FloorY - 4 * S, ToyW * .6f, 10 * S,
		    TBPaper::Muted.CopyWithNewOpacity(.19f));
		FSlateBrush Drawn = Brush;
		Drawn.Mirroring = bLookBack ? ESlateBrushMirrorType::Horizontal : ESlateBrushMirrorType::NoMirror;
		FSlateDrawElement::MakeBox(
		    Out, Layer,
		    Geometry.ToPaintGeometry(FVector2f(ToyW, ToyH), FSlateLayoutTransform(FVector2f(X, FloorY - ToyH - Lift)),
		                             FSlateRenderTransform(FQuat2f(Angle)), FVector2f(.5f, 1.f)),
		    &Drawn, ESlateDrawEffect::None, Settings->ToyTint);
	}
	++Layer;

	// 手前の積み木と箱。おもちゃはこの陰に隠れる。
	const float Cube = 82 * S;
	const TArray<FLinearColor>& Colors = Settings->BlockColors;
	auto Block = [&](int32 Index, float X, float Y)
	{
		const FLinearColor Original = Colors.Num() ? Colors[Index % Colors.Num()] : TBPaper::Teal;
		const FLinearColor Color = FMath::Lerp(Original, TBPaper::Cream, .42f);
		Box(&Rounded, X + 3 * S, Y + 5 * S, Cube, Cube, TBPaper::Shadow.CopyWithNewOpacity(.12f));
		Box(&Rounded, X, Y, Cube, Cube, TBPaper::Muted);
		Box(&Rounded, X + 2 * S, Y + 2 * S, Cube - 4 * S, Cube - 4 * S, Color);
		Box(&Rounded, X + Cube * .13f, Y + Cube * .13f, Cube * .74f, Cube * .74f, TBPaper::Cream);
		Box(&Rounded, X + Cube * .17f, Y + Cube * .17f, Cube * .66f, Cube * .66f, Color);
		// Simple inset shapes instead of letters: the decoration needs no translation.
		if (Index == 1)
		{
			Box(&Pill, X + Cube * .34f, Y + Cube * .34f, Cube * .32f, Cube * .32f, TBPaper::Cream);
			Box(&Pill, X + Cube * .41f, Y + Cube * .41f, Cube * .18f, Cube * .18f, Color);
		}
		else
		{
			Box(&Rounded, X + Cube * .29f, Y + Cube * .45f, Cube * .42f, Cube * .1f, TBPaper::Cream);
			Box(&Rounded, X + Cube * .45f, Y + Cube * .29f, Cube * .1f, Cube * .42f, TBPaper::Cream);
		}
	};
	Block(0, BlockRight - Cube * 2.f, FloorY - Cube);
	Block(1, BlockRight - Cube, FloorY - Cube);
	Block(2, BlockRight - Cube * 1.55f, FloorY - Cube * 2.f);
	const float BoxW = 182 * S;
	const float BoxH = FMath::Max(196 * S, 720 * S * Settings->ToyHeight * .82f + 8 * S);
	const FLinearColor Cardboard = FMath::Lerp(Settings->BoxColor, TBPaper::Cream, .56f);
	Box(&Pill, BoxLeft - 5 * S, FloorY - 3 * S, BoxW + 20 * S, 14 * S,
	    TBPaper::Muted.CopyWithNewOpacity(.2f));
	Box(&Rounded, BoxLeft, FloorY - BoxH, BoxW, BoxH, TBPaper::Muted);
	Box(&Rounded, BoxLeft + 2 * S, FloorY - BoxH + 2 * S, BoxW - 4 * S, BoxH - 4 * S, Cardboard);
	++Layer;
	// Folded cardboard rim, paper tape and a small pull slot, with no printed label.
	Box(&Rounded, BoxLeft - 5 * S, FloorY - BoxH - 4 * S, BoxW + 10 * S, 21 * S, TBPaper::Muted);
	Box(&Rounded, BoxLeft - 3 * S, FloorY - BoxH - 2 * S, BoxW + 6 * S, 17 * S, Shade(Cardboard, 1.1f));
	Box(White, BoxLeft + BoxW * .44f, FloorY - BoxH, BoxW * .12f, BoxH - 2 * S, TBPaper::Gold);
	++Layer;
	Box(&Pill, BoxLeft + BoxW * .35f, FloorY - BoxH * .72f, BoxW * .3f, 9 * S, TBPaper::Muted);
	Box(&Pill, BoxLeft + BoxW * .35f + 2 * S, FloorY - BoxH * .72f + 2 * S,
	    BoxW * .3f - 4 * S, 3 * S, Shade(Cardboard, .65f));
	++Layer;

	if (!Status.IsEmpty() && Font.IsValid())
	{
		const float StatusX = W * .5f - 250 * S, StatusY = FloorY + 88 * S;
		Box(&Pill, StatusX, StatusY, 500 * S, 54 * S, TBPaper::Paper.CopyWithNewOpacity(.85f));
		// Indeterminate dots, not a fabricated loading percentage.
		for (int32 Index = 0; Index < 3; ++Index)
		{
			const float Pulse = .5f + .5f * FMath::Sin(float(FPlatformTime::Seconds()) * 3.f - Index * .7f);
			Box(&Pill, StatusX + (426 + Index * 17) * S, StatusY + 23 * S, 7 * S, 7 * S,
			    FMath::Lerp(TBPaper::Cream, TBPaper::Teal, Pulse));
		}
		++Layer;
		const FSlateFontInfo Info(Font.Get(), FMath::Max(12.f, 22 * S));
		FSlateDrawElement::MakeText(Out, Layer,
		                            Geometry.ToPaintGeometry(FVector2f(388 * S, 36 * S),
		                                FSlateLayoutTransform(FVector2f(StatusX + 24 * S, StatusY + 10 * S))),
		                            Status, Info, ESlateDrawEffect::None, TBPaper::Ink);
	}
	return Curtain(++Layer);
}
