// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBLoadingScreenSubsystem.h"
#include "UI/TBUIText.h"
#include "STBLoadingScreen.h"
#include "TBLoadingScreenSettings.h"
#include "Character/TBCharacter.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Data/TBDataSettings.h"
#include "Engine/AssetManager.h"
#include "UI/TBHudLobby.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBLobbyArrivalGate.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Async/Async.h"
#include "ImageUtils.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/ScopeExit.h"
#include "Misc/Paths.h"
#include "Modules/ModuleManager.h"
#include "MoviePlayer.h"
#include "UObject/UObjectGlobals.h"
#include "Widgets/SWeakWidget.h"

#if WITH_DEV_AUTOMATION_TESTS
bool UTBLoadingScreenSubsystem::IsViewportMoviePlayingForReview() const
{
	const auto* Player = Screen ? Screen->GetPlaybackForReview() : nullptr;
	return Player && Player->IsPlaying();
}
#endif

bool UTBLoadingScreenSubsystem::IsCovering(const UGameInstance* Instance)
{
	const auto* Loading = UGameInstance::GetSubsystem<UTBLoadingScreenSubsystem>(Instance);
	return Loading && Loading->IsCoveringViewport();
}

bool UTBLoadingScreenSubsystem::IsClosingOverDeparture(const UWorld* World)
{
	if (!World) return false;
	const auto* Loading = UGameInstance::GetSubsystem<UTBLoadingScreenSubsystem>(World->GetGameInstance());
	if (!Loading || !Loading->Overlay || Loading->TravelFromWorld.Get() != World) return false;
	const auto* State = World->GetGameState<ATBGameState>();
	if (!State || (State->Phase != ETBPhase::Lobby && State->Phase != ETBPhase::Results && State->Phase != ETBPhase::Aborted))
		return false;
	return FPlatformTime::Seconds() - Loading->TravelShownAt < GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds * .5f;
}

void UTBLoadingScreenSubsystem::BeginReplicatedDeparture(UWorld* World)
{
	auto* Loading = World ? UGameInstance::GetSubsystem<UTBLoadingScreenSubsystem>(World->GetGameInstance()) : nullptr;
	if (!Loading || !World->GetGameViewport() || World->IsInSeamlessTravel() || !FApp::CanEverRender()) return;
	// The engine's travel notification can arrive first. Keep its destination and curtain progress.
	if (Loading->Overlay && Loading->TravelFromWorld.Get() == World && Loading->TravelShownAt > 0.) return;
	Loading->NotePreClientTravel(FString(), TRAVEL_Absolute, true);
	if (Loading->Screen)
	{
		Loading->Screen->Restart();
		Loading->TravelShownAt = Loading->Screen->GetShownAt();
	}
}

bool UTBLoadingScreenSubsystem::DeferForCurtain(UWorld* World, const FString& URL, FSimpleDelegate Travel, bool bSeamless)
{
	auto* Loading = World ? UGameInstance::GetSubsystem<UTBLoadingScreenSubsystem>(World->GetGameInstance()) : nullptr;
	if (!Loading || !World->GetGameViewport() || !FApp::CanEverRender() ||
	    GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds <= 0.f) return false;
	Loading->NotePreClientTravel(URL, TRAVEL_Absolute, bSeamless);
	if (!Loading->Screen) return false;
	Loading->Screen->Restart();
	Loading->Screen->HoldDepartureCurtain();
	Loading->TravelShownAt = Loading->Screen->GetShownAt();
	Loading->PendingDeparture = MoveTemp(Travel);
	return true;
}

void UTBLoadingScreenSubsystem::SealDeparture(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	ShowOverlay();
	if (Screen) Screen->FinishDeparture(GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds);
}

// FURLはマップ名がないとき既定のマップ（タイトル）を返すため使わない。
FString UTBLoadingScreenSubsystem::MapNameFromURL(const FString& URL)
{
	// 「ホスト:ポート」だけで、マップがない行き先は空にする。
	FString Path = URL;
	int32 Index = INDEX_NONE;
	if (Path.FindChar('?', Index)) Path.LeftInline(Index);
	return Path.FindLastChar('/', Index) ? Path.Mid(Index + 1) : FString();
}

bool UTBLoadingScreenSubsystem::IsReturningLabel(const FString& DestMap, bool bReturningFromState)
{
	return DestMap.IsEmpty() ? bReturningFromState : TBLobbySettings::IsLobbyMapName(DestMap);
}

bool UTBLoadingScreenSubsystem::ShouldRewriteLabel(bool bNew, bool bHardLoad, int8 Recorded, bool bBack)
{
	// 読み直しのあと（記録が-1）は、ロード中の絵の文字をそのまま続けるので、新しく作ったときしか書かない。
	return !bHardLoad && (bNew || (Recorded >= 0 && Recorded != int8(bBack)));
}

void UTBLoadingScreenSubsystem::NotePreClientTravel(const FString& PendingURL, ETravelType, bool bSeamless)
{
	// マップ名がない行き先（部屋に入るときのIP:ポートなど）では、古い行き先を残さず空にする。
	TravelDestMap = MapNameFromURL(PendingURL);
	TravelFromWorld = GetGameInstance()->GetWorld();
	bTravelSeamless = bSeamless;
	ExitBeganAt = 0.;
	BeginArrivalPreload();
	if (TravelShownAt <= 0.) TravelShownAt = FPlatformTime::Seconds();
	ShowOverlay();
	if (Screen)
	{
		Screen->SetStatus(TBText::Get(TEXT("Root.Loading.Prepare")));
		Screen->SetExit(0.f);
		// Blocking map loads start the native stream at frame zero. Keep the departure curtain closed until then.
		Screen->SetMovieVisible(bSeamless || !bHadWorld || GIsEditor || !IsMoviePlayerEnabled());
	}
}

void UTBLoadingScreenSubsystem::BeginArrivalPreload()
{
	if (ArrivalPreload.IsValid()) return;
	const auto* Data = GetDefault<UTBDataSettings>();
	TArray<FSoftObjectPath> Paths{Data->RuleData.ToSoftObjectPath(), Data->CharacterData.ToSoftObjectPath(),
	                              FSoftObjectPath(ATBCharacter::HumanPosePath), FSoftObjectPath(UTBHudLobby::ClassPath),
	                              // 髪を揺らしはじめるとき、エンジンのGroomがこの2つを同期で読む。
	                              FSoftObjectPath(TEXT("/HairStrands/Emitters/StableSpringsSystem.StableSpringsSystem")),
	                              FSoftObjectPath(TEXT("/HairStrands/Emitters/StableRodsSystem.StableRodsSystem"))};
	const UClass* PawnClass = GetDefault<ATBGameMode>()->DefaultPawnClass;
	if (const auto* Pawn = PawnClass ? Cast<ATBCharacter>(PawnClass->GetDefaultObject()) : nullptr)
	{
		Paths.Add(Pawn->ChildMesh.ToSoftObjectPath());
		Paths.Add(Pawn->ChildAnimation.ToSoftObjectPath());
	}
	Paths.RemoveAll([](const FSoftObjectPath& Path) { return Path.IsNull(); });
	ArrivalPreload = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths);
}

void UTBLoadingScreenSubsystem::ReleaseArrivalPreload()
{
	if (ArrivalPreload.IsValid()) ArrivalPreload->ReleaseHandle();
	ArrivalPreload.Reset();
	// 到着が終わるか失敗したら、見た目とマイクを止めたままにしない。
	if (auto* Gate = GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>()) Gate->Release();
	ClosedSeenFrame = 0;
	LightFrames = 0;
}

// 描かない間も、見ている場所はテクスチャの読み込みに伝わる。
void UTBLoadingScreenSubsystem::HideWorld()
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport) return;
	Viewport->bDisableWorldRendering = true;
	HiddenWorldViewport = Viewport;
	WorldClosedFrame = 0;
	bWorldHolding = false;
	bExitAfterReload = true;
}

void UTBLoadingScreenSubsystem::ShowWorld()
{
	if (HiddenWorldViewport.IsValid()) HiddenWorldViewport->bDisableWorldRendering = false;
	HiddenWorldViewport.Reset();
}

// 閉じた幕の裏でワールドを描きはじめる。最初の重い描画が済むまで、出口の幕は開かない。
void UTBLoadingScreenSubsystem::BeginWorldBehindCurtain()
{
	if (!HiddenWorldViewport.IsValid()) return;
	ShowWorld();
	bWorldHolding = true;
	WorldHeavyEndedAt = 0.;
	WorldLightFrames = 0;
}

bool UTBLoadingScreenSubsystem::UpdateWorldHold(double Now, float DeltaTime)
{
	if (HiddenWorldViewport.IsValid()) return true;
	if (!bWorldHolding) return false;
	// 重くないフレームが3回続いたら開く。重いフレームが来たら、最初の1回が終わってから最長1秒（あとの重いフレームでは延ばさない）。
	// 長いフレームのあとでも飛ばないよう、やめるフレームも閉じきった位置に置く。
	const bool bHeavy = DeltaTime >= .1f;
	WorldLightFrames = bHeavy ? 0 : WorldLightFrames + 1;
	if (bHeavy && WorldHeavyEndedAt <= 0.) WorldHeavyEndedAt = Now;
	if (WorldLightFrames >= 3 || (WorldHeavyEndedAt > 0. && Now - WorldHeavyEndedAt >= 1.)) bWorldHolding = false;
	return true;
}

// エンジンが用意している、ほかの人の声の出力を無音にする設定。声の部品が作り直されても効く。
// 設定はプロセスで1つなので、PIEで同じプロセスにいるクライアントのどれかが幕を出している間は無音にし、
// 最後の1つが外したときに、無音にする前の値へ戻す。今の設定元と同じ優先度で書き、あとからの変更を妨げない。
static int32 VoiceOffCount = 0;
static int32 VoiceOutputBeforeMute = 0;

static void MuteRemoteVoices(bool bMute)
{
	auto* Mute = IConsoleManager::Get().FindConsoleVariable(TEXT("voice.MuteAudioEngineOutput"));
	const auto SetBy = [Mute]() { return EConsoleVariableFlags(Mute->GetFlags() & ECVF_SetByMask); };
	if (bMute && VoiceOffCount++ == 0 && Mute)
	{
		VoiceOutputBeforeMute = Mute->GetInt();
		Mute->Set(1, SetBy());
	}
	if (!bMute && VoiceOffCount > 0 && --VoiceOffCount == 0 && Mute) Mute->Set(VoiceOutputBeforeMute, SetBy());
}

void UTBLoadingScreenSubsystem::UpdateVoiceOff()
{
	const bool bOff = IsCoveringViewport();
	if (bOff == bVoiceOff) return;
	bVoiceOff = bOff;
	MuteRemoteVoices(bOff);
	OnCoveringChanged.Broadcast();
}

bool UTBLoadingScreenSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return !CastChecked<UGameInstance>(Outer)->IsDedicatedServerInstance() && GetDefault<UTBLoadingScreenSettings>()->bEnabled;
}

void UTBLoadingScreenSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	FilmPosters.SetNum(STBLoadingScreen::EditionCount);
	if (FApp::CanEverRender() && FModuleManager::Get().LoadModule(TEXT("ImageWrapper")))
	{
		for (int32 Index = 0; Index < STBLoadingScreen::EditionCount; ++Index)
		{
			const FString Path = FPaths::ProjectContentDir() / TEXT("Movies") /
				(FString(STBLoadingScreen::MovieName(Index)) + TEXT("Poster.jpg"));
			PendingPosters.Add(Async(EAsyncExecution::ThreadPool, [Path]() -> TSharedPtr<FImage>
			{
				TSharedPtr<FImage> Image = MakeShared<FImage>();
				return FImageUtils::LoadImage(*Path, *Image) ? Image : nullptr;
			}));
		}
	}
	PreClientTravelHandle = GetGameInstance()->OnNotifyPreClientTravel().AddUObject(this, &ThisClass::NotePreClientTravel);
	PreLoadHandle = FCoreUObjectDelegates::PreLoadMapWithContext.AddUObject(this, &ThisClass::PreLoadMap);
	FWorldDelegates::OnSeamlessTravelTransition.AddUObject(this, &ThisClass::SealDeparture);
	PostLoadHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::PostLoadMap);
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::Failed);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::TravelFailed);
	}
}

void UTBLoadingScreenSubsystem::Deinitialize()
{
	GetGameInstance()->OnNotifyPreClientTravel().Remove(PreClientTravelHandle);
	FCoreUObjectDelegates::PreLoadMapWithContext.Remove(PreLoadHandle);
	ReleaseArrivalPreload();
	FWorldDelegates::OnSeamlessTravelTransition.RemoveAll(this);
	PendingDeparture.Unbind();
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(PostLoadHandle);
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	StopMovie();
	RemoveOverlay();
	// 終了時は消音を戻すだけにする。知らせると、残っているコントローラーがマイクを起動しなおす。
	if (bVoiceOff) MuteRemoteVoices(false);
	bVoiceOff = false;
	Screen.Reset();
	MovieScreen.Reset();
	for (auto& Future : PendingPosters)
		if (Future.IsValid()) Future.Wait();
	Super::Deinitialize();
}

void UTBLoadingScreenSubsystem::FinishPostersIfReady()
{
	for (int32 Index = 0; Index < PendingPosters.Num(); ++Index)
	{
		auto& Future = PendingPosters[Index];
		if (!Future.IsValid() || !Future.IsReady()) continue;
		if (const auto Image = Future.Consume())
		{
			FilmPosters[Index] = FImageUtils::CreateTexture2DFromImage(*Image);
			if (Index == FilmEdition && Screen) Screen->SetViewportPoster(FilmPosters[Index]);
		}
	}
}

void UTBLoadingScreenSubsystem::SelectFilmForTravel()
{
	if (bFilmSelected) return;
	FilmEdition = (FilmEdition + 1) % STBLoadingScreen::EditionCount;
	bFilmSelected = true;
	Screen.Reset();
}

// マップを丸ごと読み直す直前。読み込みの間はゲームの処理が止まるので、MoviePlayer に描かせる。
void UTBLoadingScreenSubsystem::PreLoadMap(const FWorldContext& Context, const FString& MapName)
{
	const UWorld* World = GetGameInstance()->GetWorld();
	if (!bHadWorld || Context.OwningGameInstance != GetGameInstance() || (World && World->IsInSeamlessTravel())) return;
	SealDeparture(GetGameInstance()->GetWorld());
	FinishPostersIfReady();
	SelectFilmForTravel();
	const FText Status = TBText::Get(TEXT("Root.Loading.Prepare"));
	bHardLoad = true;
	UpdateVoiceOff(); // 読み込みの間はTickが来ないので、ここで声を止める。
	LoadedAt = FPlatformTime::Seconds();
	if (TravelShownAt <= 0.) TravelShownAt = LoadedAt;
	// PIE viewports share one editor process. Keep each transition in the owning viewport.
	if (GIsEditor || !IsMoviePlayerEnabled())
	{
		MovieScreen.Reset();
		ShowOverlay();
		if (Screen)
		{
			Screen->SetMovieVisible(true);
			Screen->SetStatus(Status);
		}
		return;
	}
	HideWorld();
	MovieScreen = SNew(STBLoadingScreen).Backdrop(ETBLoadingBackdrop::NativeMovie).Edition(FilmEdition).Poster(FilmPosters[FilmEdition]);
	if (Screen)
	{
		MovieScreen->ContinueFrom(*Screen);
		Screen->FollowReveal(MovieScreen);
	}
	MovieScreen->FinishDeparture(GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds);
	MovieScreen->HoldUntilSteady();
	MovieScreen->SetStatus(Status);
	FLoadingScreenAttributes Attributes;
	Attributes.WidgetLoadingScreen = MovieScreen;
	Attributes.MoviePaths.Add(STBLoadingScreen::MovieName(FilmEdition));
	Attributes.PlaybackType = MT_LoadingLoop;
	Attributes.bAutoCompleteWhenLoadingCompletes = true;
	Attributes.bMoviesAreSkippable = false;
	Attributes.MinimumLoadingScreenDisplayTime = 0.f;
	GetMoviePlayer()->SetupLoadingScreen(Attributes);
	if (!GetMoviePlayer()->PlayMovie())
	{
		// A registered streamer can still refuse the file. A widget-only loading screen remains valid.
		MovieScreen->ShowNativePoster();
		Attributes.MoviePaths.Reset();
		GetMoviePlayer()->SetupLoadingScreen(Attributes);
		GetMoviePlayer()->PlayMovie();
	}
	else if (GetMoviePlayer()->GetMovieName().IsEmpty())
	{
		MovieScreen->ShowNativePoster();
	}
	else
	{
		NativeFilmStartedAt = FPlatformTime::Seconds();
		if (Screen) Screen->SetMovieVisible(false);
	}
}

// 読み終わったら、同じ絵をゲーム画面にかぶせ直し、キャラが出るまで待ってから薄れさせる。
void UTBLoadingScreenSubsystem::PostLoadMap(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	bHadWorld = true;
	// マップを丸ごと読み直したら行き先は使い終わり。裏で切り替える移動は、この通知がGameStateの届く前にも来るので、Tickの到着判定に任せる。
	if (!bTravelSeamless) TravelDestMap.Reset();
	if (!bHardLoad) return;
	LoadedAt = FPlatformTime::Seconds();
	ShowOverlay();
	// MoviePlayerの絵は、このあとの最初の描画で止まる。今の位置へ先にSeekしておき、引き継いだらそこから続ける。
	if (Screen && MovieScreen && NativeFilmStartedAt > 0.)
	{
		Screen->PrepareResume(LoadedAt - NativeFilmStartedAt);
		Screen->HoldNativeFrame(*MovieScreen);
	}
	// 部屋に入ったときは、動画を少し流してから出口の幕を閉じる。ほかの参加者の見た目とマイクの起動は、閉じきった幕の裏で行う。
	// 部屋を作ったときは誰も届かないので閉じず、最低表示時間まで動画を見せる。
	if (MovieScreen && World->GetNetMode() == NM_Client)
	{
		if (auto* Gate = GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>()) Gate->Hold();
		ClosedSeenFrame = 0;
		LightFrames = 0;
		// 準備が早く終わっても、出発の幕が開いてアヒルが見えはじめてから2秒は流す。
		constexpr double JoinFilmSeconds = 2.;
		ArrivalCloseAt = LoadedAt;
		MovieScreen->BeginArrivalClose(ArrivalCloseAt, JoinFilmSeconds);
		if (Screen) Screen->BeginArrivalClose(ArrivalCloseAt, JoinFilmSeconds);
	}
}

void UTBLoadingScreenSubsystem::Failed(UWorld* World, UNetDriver*, ENetworkFailure::Type, const FString&)
{
	EndFailedTravel(World);
}

void UTBLoadingScreenSubsystem::TravelFailed(UWorld* World, ETravelFailure::Type, const FString&)
{
	EndFailedTravel(World);
}

void UTBLoadingScreenSubsystem::EndFailedTravel(UWorld* World)
{
	// A failed map handoff can report a null world after this context has lost its old one.
	if (World ? World->GetGameInstance() != GetGameInstance() : GetGameInstance()->GetWorld() != nullptr) return;
	ReleaseArrivalPreload();
	TravelDestMap.Reset();
	StopMovie();
	NativeFilmStartedAt = 0.;
	PendingDeparture.Unbind();
	if (Screen) Screen->FinishDeparture(GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds);
	bFilmSelected = false;
	bHardLoad = false;
	bTravelSeamless = false;
	TravelShownAt = 0.;
	ExitBeganAt = 0.;
	SwitchUntil = 0.;
	RemoveOverlay();
}

void UTBLoadingScreenSubsystem::StopMovie()
{
	if (MovieScreen && IsMoviePlayerEnabled() && GetMoviePlayer()->IsMovieCurrentlyPlaying()) GetMoviePlayer()->StopMovie();
}

void UTBLoadingScreenSubsystem::ShowOverlay()
{
	UGameViewportClient* Viewport = GetGameInstance()->GetGameViewportClient();
	if (!Viewport) return;
	// 読み込み直後にエンジンが画面の部品を組み直して外すことがあるので、外れていたら付け直す。
	if (Overlay && OverlayViewport.Get() == Viewport && Overlay->IsParentValid()) return;
	const bool bNew = !Overlay;
	if (Overlay && OverlayViewport.IsValid()) OverlayViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	SelectFilmForTravel();
	if (!Screen)
		Screen = SNew(STBLoadingScreen).Backdrop(ETBLoadingBackdrop::ViewportMovie).Edition(FilmEdition).Poster(FilmPosters[FilmEdition]);
	if (bNew)
	{
		Screen->Restart();
		if (bHardLoad && MovieScreen) Screen->ContinueFrom(*MovieScreen);
		if (bHardLoad) Screen->FinishDeparture(GetDefault<UTBLoadingScreenSettings>()->FadeInSeconds);
		Screen->SetMovieVisible(NativeFilmStartedAt <= 0.);
	}
	Overlay = SNew(SWeakWidget).PossiblyNullContent(Screen);
	// チャットやメニューより手前、確認用の表示より奥。
	Viewport->AddViewportWidgetContent(Overlay.ToSharedRef(), 900);
	OverlayViewport = Viewport;
}

void UTBLoadingScreenSubsystem::RemoveOverlay()
{
	if (Overlay && OverlayViewport.IsValid()) OverlayViewport->RemoveViewportWidgetContent(Overlay.ToSharedRef());
	Overlay.Reset();
	OverlayViewport.Reset();
	// Keep this game's decoder and render resource alive across world teardown, and pause while hidden.
	if (Screen) Screen->SetMovieVisible(false);
	ReleaseArrivalPreload();
	ShowWorld();
	bWorldHolding = bExitAfterReload = false;
	ArrivalCloseAt = 0.;
	LabelReturning = -1;
}

// コントローラーが画面を黒くしている間（試合への移動・配置待ち・ロビーへの戻り）。
// 人間がおもちゃの隠れるのを待つカウントダウンは試合の一部なので、かぶせずにそのまま見せる。
bool UTBLoadingScreenSubsystem::ShouldCoverSeamless() const
{
	const auto* Controller = Cast<ATBController>(GetGameInstance()->GetFirstLocalPlayerController());
	if (!Controller || !Controller->ShouldHidePreparationView() || Controller->IsShowingEntranceApproach()) return false;
	const auto* State = Controller->GetWorld() ? Controller->GetWorld()->GetGameState<ATBGameState>() : nullptr;
	const auto* Info = Controller->GetPlayerState<ATBPlayerState>();
	const bool bCountdown = State && Info && State->Phase == ETBPhase::Playing && Info->Team == ETBTeam::Human &&
	                        State->HidePreparation.bValid && State->HidePreparation.bHiding;
	return !bCountdown;
}

// 通信では体が先に届き、チームは少し遅れて届く。届くまでは見た目が決まらない。
bool UTBLoadingScreenSubsystem::AppearancesReady(UWorld* World)
{
	if (!World) return true;
	for (TActorIterator<ATBCharacter> It(World); It; ++It)
		if (!It->HasAppearance()) return false;
	return true;
}

// 部屋にいる全員のキャラが届いて見た目が決まり、そのフレームが重くないか。
bool UTBLoadingScreenSubsystem::ArrivalReady(UWorld* World, float DeltaTime)
{
	const auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	bool bAll = State != nullptr;
	if (State)
	{
		for (const APlayerState* Player : State->PlayerArray)
		{
			bool bFound = false;
			for (TActorIterator<ATBCharacter> It(World); It && !bFound; ++It)
				bFound = It->GetPlayerState() == Player && It->HasAppearance() && It->HasHumanLook();
			if (!bFound)
			{
				bAll = false;
				break;
			}
		}
	}
	const auto* Gate = GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>();
	if (Gate && Gate->IsHeld()) bAll = false;
	// 見た目を付けたあと、初めて描くフレームが1〜2回重い。それを過ぎて重くないフレームが続いてから開く。
	LightFrames = bAll && DeltaTime < .1f ? LightFrames + 1 : 0;
	return LightFrames >= 3;
}

void UTBLoadingScreenSubsystem::Tick(float DeltaTime)
{
	ON_SCOPE_EXIT { UpdateVoiceOff(); };
	FinishPostersIfReady();
	const auto* Settings = GetDefault<UTBLoadingScreenSettings>();
	UWorld* World = GetGameInstance()->GetWorld();
	const double Now = FPlatformTime::Seconds();
	if (PendingDeparture.IsBound())
	{
		ShowOverlay();
		// マップを読み直す移動は、閉じた幕を出したまま出発し、裏で動画を起動してから開く。起動の止まりを幕で隠す。
		const bool bNativeTravel = !bTravelSeamless && bHadWorld && !GIsEditor && IsMoviePlayerEnabled();
		if (Screen && Screen->IsHoldingDeparture())
		{
			if (!Screen->HasPaintedClosed() && Now - TravelShownAt < Settings->FadeInSeconds * .5 + .25) return;
			// 接続中は閉じたままにし、PreLoadMapのSealDepartureで解除する。
			if (!bNativeTravel) Screen->FinishDeparture(Settings->FadeInSeconds);
		}
		// それ以外は、読み込みで動きが止まる前に、今の画面で開いておく。
		// An invisible window may stop painting, but must still be able to join or leave a room.
		if (!bNativeTravel && Screen && Screen->GetFilmReveal() < 1.f &&
		    Now - FMath::Max(TravelShownAt, Screen->GetLastRevealPaint()) < Settings->FadeInSeconds + 1.) return;
		FSimpleDelegate Travel = MoveTemp(PendingDeparture);
		if (TravelFromWorld.Get() == World) Travel.ExecuteIfBound();
		return;
	}
	// The result-to-lobby trip can have no preparation mask at all. Cover the engine's
	// complete seamless journey, even when a local controller missed the destination URL.
	const bool bSeamless = World && World->IsInSeamlessTravel();
	if (bSeamless && TravelShownAt == 0.) TravelShownAt = Now;
	bool bCover = bSeamless || ShouldCoverSeamless();
	if (Screen && Screen->IsHoldingDeparture())
	{
		// 接続中は時間で解除しない。移動要求自体が取り消された場合だけ幕を片付ける。
		const auto* Context = GEngine->GetWorldContextFromWorld(World);
		if (Context && (Context->PendingNetGame || !Context->TravelURL.IsEmpty())) return;
		EndFailedTravel(World);
		return;
	}
	// 行き先のマップに着いてGameStateが届いたら、行き先は使い終わり。つなぎのマップでは残す。
	if (!TravelDestMap.IsEmpty() && World && World != TravelFromWorld.Get() && World->GetGameState<ATBGameState>() &&
	    World->GetMapName().EndsWith(TravelDestMap))
		TravelDestMap.Reset();
	if (const auto* State = World ? World->GetGameState<ATBGameState>() : nullptr)
	{
		const uint8 Phase = uint8(State->Phase);
		if (TravelShownAt <= 0. && PhaseWorld.Get() == World && Phase != LastPhase &&
		    (Phase == uint8(ETBPhase::Lobby) || LastPhase == uint8(ETBPhase::Lobby)))
		{
			SwitchUntil = FPlatformTime::Seconds() + Settings->MatchSwitchSeconds;
		}
		// ロビーに戻ってきたところか、試合へ向かうところか。試合への移動はロビーのうちに始まる。
		bReturning = State->Phase == ETBPhase::Lobby && !State->bTravelPending;
		PhaseWorld = World;
		LastPhase = Phase;
	}
	const auto* Match = World ? World->GetGameState<ATBGameState>() : nullptr;
	const bool bPlaying = Match && Match->Phase == ETBPhase::Playing;
	if (Now < SwitchUntil) bCover = true;
	// 読み終わっても、MoviePlayer はしばらく画面の一番上に出たまま。消えるまでは下のかぶせを薄れさせない。
	if (bHardLoad && MovieScreen && IsMoviePlayerEnabled() && GetMoviePlayer()->IsMovieCurrentlyPlaying())
	{
		LoadedAt = FPlatformTime::Seconds();
		bCover = true;
	}
	else if (bHardLoad)
	{
		if (MovieScreen && Screen)
		{
			Screen->FollowReveal(nullptr);
			Screen->ContinueFilmReveal(*MovieScreen);
			Screen->ContinueArrivalClose(*MovieScreen);
			Screen->ContinueSteadyHold(*MovieScreen);
			Screen->SetMovieVisible(true, NativeFilmStartedAt);
			NativeFilmStartedAt = 0.;
			MovieScreen.Reset();
		}
		// キャラのいない画面（タイトル）は待たずに明ける。
		// 待つ上限は、コントローラーがいなくても効かせる。出てこないままだと、画面がずっと覆われてしまう。
		const auto* Controller = GetGameInstance()->GetFirstLocalPlayerController();
		const bool bTimedOut = FPlatformTime::Seconds() - LoadedAt > Settings->PawnWaitSeconds;
		const bool bReady = bTimedOut || (Controller && (Controller->GetPawn() || !Controller->IsA<ATBController>()));
		if (bReady) bHardLoad = false;
		else bCover = true;
	}
	// みんなの見た目が決まれば、動画の再生位置にかかわらずゲームに戻る。
	// 試合中は隠れる時間や入口の演出が進んでいるので、待たずに明ける。
	// マップを読み直して着いたときは、部屋にいる全員のキャラがそろい、その最初の重い描画が閉じた幕の裏で
	// 済むまで待ち、幕は一度だけ開く（開きはじめたら、キャラが遅れて届いても閉じ直さない）。
	// 着いたときの幕が閉じきって画面に出たら（描いた次のフレーム）、裏でワールドを描きはじめ、止めていた見た目とマイクを始めてよい。
	// 部屋に入るとき以外（試合への移動など）は止めない。
	// 描きはじめたフレームの長さは、次のフレームから数える。
	const bool bWorldHeld = UpdateWorldHold(Now, DeltaTime);
	if (ClosedSeenFrame == 0 && Screen && !MovieScreen.IsValid() && Screen->GetArrivalClosed() >= .5f) ClosedSeenFrame = GFrameCounter;
	const bool bClosedShown = ClosedSeenFrame > 0 && GFrameCounter > ClosedSeenFrame;
	if (bClosedShown) BeginWorldBehindCurtain();
	// 描画されないウィンドウでは開幕・上映時間が進まないため、待ち続けない。
	const bool bWaitingForFilm = bExitAfterReload && ExitBeganAt <= 0. && Screen && !bPlaying && !Screen->CanCloseFilm() &&
	    Now - FMath::Max(LoadedAt, Screen->GetLastRevealPaint()) < Settings->FadeInSeconds + 1.;
	if (auto* Gate = GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>(); Gate && Gate->IsHeld())
	{
		const bool bJoinLobby = !Match || (Match->Phase == ETBPhase::Lobby && !Match->bTravelPending);
		if (!bJoinLobby || bClosedShown || ArrivalCloseAt <= 0. || (!bWaitingForFilm && Now - LoadedAt > Settings->SettleWaitSeconds)) Gate->Release();
	}
	const bool bArrival = ArrivalCloseAt > 0.;
	const bool bOpening = Screen && Screen->GetExit() > 0.f;
	if (bCover || bPlaying || !Overlay || !Screen || (bOpening && !bArrival)) SettleFrom = 0;
	else if (!bOpening)
	{
		if (SettleFrom <= 0) SettleFrom = Now;
		const bool bReady = bArrival ? ArrivalReady(World, DeltaTime) : AppearancesReady(World);
		if (Now - SettleFrom < Settings->SettleWaitSeconds && !bReady) bCover = true;
	}
	// A fast GameState update must not cut the film. The server reserves the stage's
	// presentation window before starting the hiding clock, including for a slow guest.
	// 部屋に入ったときは、動画を流す長さは着いたときの幕が決めるので、最低上映時間を閉じた幕の裏で待たない。
	const bool bJoinedLobby = ArrivalCloseAt > 0. && Match && Match->Phase == ETBPhase::Lobby && !Match->bTravelPending;
	const bool bMinimum = TravelShownAt > 0. && !bJoinedLobby && Now - TravelShownAt < Settings->MinimumTravelSeconds;
	if (bCover || bMinimum || bWaitingForFilm)
	{
		ExitBeganAt = 0.;
		const bool bNew = !Overlay;
		ShowOverlay();
		if (!Screen) return;
		// 裏で切り替える移動は、ここから出しはじめる。読み直しのあとは、ロード中の絵をそのまま続ける。
		// 向きは移動を始めたときの行き先を優先し、かぶせが出たままでも向きが変わったら書き直す。
		const bool bBack = IsReturningLabel(TravelDestMap, bReturning);
		if (ShouldRewriteLabel(bNew, bHardLoad, LabelReturning, bBack))
		{
			Screen->SetStatus(TBText::Get(TEXT("Root.Loading.Prepare")));
			LabelReturning = bBack ? 1 : 0;
			// A same-world phase switch can first be observed after its camera changed.
			if (bNew && TravelShownAt <= 0.) Screen->FinishDeparture(Settings->FadeInSeconds);
		}
		Screen->SetExit(0.f);
		return;
	}
	if (!Overlay || !Screen)
	{
		ShowWorld();
		return;
	}
	ShowOverlay();
	// Start on the first ready frame. The same wall-time duration is used by the server
	// to reserve the full toy hiding countdown after the last curtain pass.
	const bool bExitStarted = ExitBeganAt > 0.;
	if (!bExitStarted)
	{
		// 着いたときに閉じはじめた幕は、閉じている途中の位置から続けて開く（閉じ直さない）。
		ExitBeganAt = ArrivalCloseAt > 0. ? Now - Screen->GetArrivalClosed() * Settings->FadeOutSeconds : Now;
		ReleaseArrivalPreload();
	}
	float Exit = Settings->FadeOutSeconds > 0.f ? float(Now - ExitBeganAt) / Settings->FadeOutSeconds : 1.f;
	// マップを読み直したあとは、重いフレームのあとでも1回に進めるのは閉じる・開く動き（0.5ぶん）の1/6まで。飛ばずに続きから動かす。
	if (bExitAfterReload && bExitStarted && Exit > Screen->GetExit() + 1.f / 12.f)
	{
		Exit = Screen->GetExit() + 1.f / 12.f;
		ExitBeganAt = Now - Exit * Settings->FadeOutSeconds;
	}
	// 閉じきったところで、ワールドの最初の描画が済むまで止め、今の時刻から開く。
	if (Exit >= .5f && bWorldHeld)
	{
		// 閉じきった幕を描いた次のフレームから、裏で描く。
		if (WorldClosedFrame == 0) WorldClosedFrame = GFrameCounter;
		else if (GFrameCounter > WorldClosedFrame) BeginWorldBehindCurtain();
		Exit = .5f;
		ExitBeganAt = Now - Settings->FadeOutSeconds * .5;
	}
	Screen->SetExit(Exit);
	if (Exit >= 1.f)
	{
		ExitBeganAt = 0.;
		TravelShownAt = 0.;
		bFilmSelected = false;
		RemoveOverlay();
	}
}
