// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBHUD.h"
#include "TBPaperStyle.h"
#include "TBOptionsMenu.h"
#include "TBUIText.h"
#include "UI/TBHudResults.h"
#include "UI/TBHudBlackout.h"
#include "UI/TBHudGuides.h"
#include "UI/TBHudControls.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "UI/TBHudLobby.h"
#include "UI/TBHudStagePicker.h"
#include "UI/TBHudMatchCues.h"
#include "UI/TBHudTopBar.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBController.h"
#include "Input/TBKeyLabels.h"
#include "Core/TBGameHelpers.h"
#include "Character/TBCharacter.h"
#include "Data/TBRuleData.h"
#include "GamePlay/TBBox.h"
#include "GamePlay/Events/TBMomArrivalZone.h"
#include "GamePlay/Items/TBEscapeExit.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/TBRuleMath.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Canvas.h"
#include "CanvasItem.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"

static TAutoConsoleVariable<int32> CVarTBDebugHUD(TEXT("tb.DebugHUD"), 0, TEXT("Show detailed match diagnostics."));


void ATBHUD::BeginStageDraft()
{
	if (const auto* State = TB::GS(GetWorld()))
	{
		StageDraft = State->Settings;
		LastDraftNPCCounts = FIntPoint(StageDraft.NPCHumans, StageDraft.NPCToys);
		DraftStage = State->SelectedStage;
		DraftPlayerCount = StageDraft.Humans + StageDraft.Toys;
		StageDraftNotice = NAME_None;
		NormalizeStageDraft();
	}
}

void ATBHUD::NormalizeStageDraft()
{
	const auto* State = TB::GS(GetWorld());
	if (!State) return;
	int32 Count = 0, HumanPreferences = 0, ToyPreferences = 0;
	for (const APlayerState* Player : State->PlayerArray)
	{
		const auto* Info = Cast<ATBPlayerState>(Player);
		if (!Info || Info->IsABot()) continue;
		++Count;
		HumanPreferences += Info->Preference == ETBTeam::Human ? 1 : 0;
		ToyPreferences += Info->Preference == ETBTeam::Toy ? 1 : 0;
	}
	if (DraftPlayerCount != Count) StageDraftNotice = TEXT("Stage.RosterChanged");
	DraftPlayerCount = Count;
	const int32 FreeSlots = FMath::Max(0, State->PlayerLimit - Count);
	const int32 HumanSlots = FreeSlots == 1 && StageDraft.NPCToys > 0 ? 0 : FreeSlots;
	StageDraft.NPCHumans = FMath::Clamp(StageDraft.NPCHumans, 0, HumanSlots);
	StageDraft.NPCToys = FMath::Clamp(StageDraft.NPCToys, 0, FreeSlots - StageDraft.NPCHumans);
	const FTBSettings Defaults;
	StageDraft.Humans = TBRuleMath::AutoHumanPlayers(Count, HumanPreferences, ToyPreferences,
	    StageDraft.NPCHumans, StageDraft.NPCToys, Defaults.Humans, Defaults.Toys);
	StageDraft.Toys = Count - StageDraft.Humans;
	StageDraft.Duration = FMath::Clamp(StageDraft.Duration, TB::Rules().Match.MinDuration, TB::Rules().Match.MaxDuration);
	StageDraft.RequiredItems = FMath::Clamp(StageDraft.RequiredItems, 1, TBLobbySettings::StageItemCount(DraftStage));
}

bool ATBHUD::HandleLobbyPanelClick(FName Name)
{
	if (Name == TEXT("OpenSettings") || Name == TEXT("ChangeStage"))
	{
		const auto* State = TB::GS(GetWorld());
		if (!State || State->Phase != ETBPhase::Lobby || State->bTravelPending) return true;
		if (!bStagePickerOpen) BeginStageDraft();
		bLobbySettingsOpen = true;
		bStagePickerOpen = true;
		return true;
	}
	if (Name == TEXT("CloseSettings") || Name == TEXT("CancelStage"))
	{
		bLobbySettingsOpen = false;
		bStagePickerOpen = false;
		DraftStage = INDEX_NONE;
		StageDraftNotice = NAME_None;
		return true;
	}
	if (Name == TEXT("Ready") || Name == TEXT("Start"))
	{
		return bStagePickerOpen;
	}
	if (!bLobbySettingsOpen)
	{
		return true;
	}
	if (Name == TEXT("Child") || Name == TEXT("Toy") || Name == TEXT("Either"))
	{
		if (auto* PC = Cast<ATBController>(GetOwningPlayerController()))
			PC->TBPrefer(Name == TEXT("Child") ? 1 : Name == TEXT("Toy") ? 2 : 0);
		return true;
	}
	const int32 Stage = Name == TEXT("StageExpanded") ? TBLobbySettings::DemoStageId
	                    : Name == TEXT("StagePlayroom") ? TBLobbySettings::HouseStageId
	                    : Name == TEXT("StageRandom") ? TBLobbySettings::RandomStageId
	                                                    : INDEX_NONE;
	if (bStagePickerOpen)
	{
		auto* PC = Cast<ATBController>(GetOwningPlayerController());
		auto* State = TB::GS(GetWorld());
		if (!PC || !PC->HasAuthority() || !PC->IsLocalController() || !State ||
		    State->Phase != ETBPhase::Lobby || State->bTravelPending) return true;
		NormalizeStageDraft();
		const auto& Match = TB::Rules().Match;
		if (Name == TEXT("SaveStage"))
		{
			if (!TBLobbySettings::IsStageAvailable(DraftStage))
			{
				StageDraftNotice = TEXT("Stage.SaveFailed");
				return true;
			}
			PC->ServerSelectStage(DraftStage);
			if (State->SelectedStage != DraftStage)
			{
				StageDraftNotice = TEXT("Stage.SaveFailed");
				return true;
			}
			StageDraft.RequiredItems = FMath::Clamp(StageDraft.RequiredItems, 1,
			    FMath::Max(1, TBLobbySettings::AvailableItems(GetWorld())));
			PC->ServerRules(StageDraft);
			bLobbySettingsOpen = false;
			bStagePickerOpen = false;
			DraftStage = INDEX_NONE;
			StageDraftNotice = NAME_None;
			return true;
		}
		if (Stage != INDEX_NONE) DraftStage = Stage;
		else if (Name == TEXT("DraftNextStage"))
			DraftStage = TBLobbySettings::AdjacentStage(DraftStage, 1);
		else if (Name == TEXT("DraftPreviousStage"))
			DraftStage = TBLobbySettings::AdjacentStage(DraftStage, -1);
		else if (Name == TEXT("DraftLessTime")) StageDraft.Duration -= Match.DurationStep;
		else if (Name == TEXT("DraftMoreTime")) StageDraft.Duration += Match.DurationStep;
		else if (Name == TEXT("DraftFewerItems")) --StageDraft.RequiredItems;
		else if (Name == TEXT("DraftMoreItems")) ++StageDraft.RequiredItems;
		else if (Name == TEXT("ToggleDraftNPCs"))
		{
			if (StageDraft.NPCHumans + StageDraft.NPCToys > 0)
			{
				LastDraftNPCCounts = FIntPoint(StageDraft.NPCHumans, StageDraft.NPCToys);
				StageDraft.NPCHumans = StageDraft.NPCToys = 0;
			}
			else
			{
				const FIntPoint Counts = LastDraftNPCCounts == FIntPoint::ZeroValue ? FIntPoint(1, 1) : LastDraftNPCCounts;
				StageDraft.NPCHumans = Counts.X;
				StageDraft.NPCToys = Counts.Y;
			}
		}
		else if (Name == TEXT("DraftMoreNPCHumans") || Name == TEXT("DraftFewerNPCHumans") ||
		         Name == TEXT("DraftMoreNPCToys") || Name == TEXT("DraftFewerNPCToys"))
		{
			if (StageDraft.NPCHumans + StageDraft.NPCToys <= 0) return true;
			if ((Name == TEXT("DraftMoreNPCHumans") || Name == TEXT("DraftMoreNPCToys")) &&
			    DraftPlayerCount + StageDraft.NPCHumans + StageDraft.NPCToys >= State->PlayerLimit) return true;
			LastDraftNPCCounts = FIntPoint(StageDraft.NPCHumans, StageDraft.NPCToys);
			if (Name == TEXT("DraftMoreNPCHumans")) ++StageDraft.NPCHumans;
			else if (Name == TEXT("DraftFewerNPCHumans")) --StageDraft.NPCHumans;
			else if (Name == TEXT("DraftMoreNPCToys")) ++StageDraft.NPCToys;
			else --StageDraft.NPCToys;
		}
		NormalizeStageDraft();
		if (StageDraft.NPCHumans + StageDraft.NPCToys > 0)
			LastDraftNPCCounts = FIntPoint(StageDraft.NPCHumans, StageDraft.NPCToys);
		return true;
	}
	return bStagePickerOpen || Stage != INDEX_NONE || Name == TEXT("StageDemo");
}

void ATBHUD::DrawLobby()
{
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	const auto* State = TB::GS(GetWorld());
	if (!PC || !State) return;

	const bool Interactive = !bPlayersOpen && !bConfirmingLeave && !(Options.IsValid() && Options->IsInViewport());
	const bool Available = !State->bTravelPending;
	const bool StageOpen = bLobbySettingsOpen && bStagePickerOpen;
	const bool Host = PC->HasAuthority() && PC->IsLocalController() && Available;
	const auto* Local = PC->GetPlayerState<ATBPlayerState>();
	auto Number = [](const TCHAR* Key, int32 Count)
	{ return FText::Format(TBText::Get(Key), FText::AsNumber(Count)).ToString(); };
	auto Duration = [&](float Seconds)
	{
		const int32 Value = FMath::RoundToInt(Seconds);
		return Value % 60 == 0 ? Number(TEXT("Stage.Minutes"), Value / 60) : Number(TEXT("Stage.Seconds"), Value);
	};
	// 見出し・上のボタン・ロビー本体は WBP_HudLobby。ここは中身を集めて渡すだけ。
	FTBHudLobbyView View;
	View.bStageOpen = StageOpen;
	View.bInteractive = Interactive;
	View.bAvailable = Available;
	if (!StageOpen)
	{
		for (APlayerState* Player : State->PlayerArray)
		{
			const auto* Member = Cast<ATBPlayerState>(Player);
			if (!Member || Member->IsABot()) continue;
			View.Ready += Member->bReady ? 1 : 0;
			++View.Players;
		}
		if (Local) View.PlayerName = Local->GetPlayerName();
		View.Stage = State->SelectedStage;
		View.StageName = TBLobbySettings::StageDisplayName(State->SelectedStage);
		View.Time = Duration(State->Settings.Duration);
		View.Batteries = Number(TEXT("Stage.Items"), State->Settings.RequiredItems);
		const int32 NPCs = State->Settings.NPCHumans + State->Settings.NPCToys;
		View.NPCs = NPCs ? FString::FromInt(NPCs) : TBText::String(TEXT("Lobby.None"));
		View.bHasLocal = Local != nullptr;
		View.bLocalReady = Local && Local->bReady;
		View.bHost = PC->HasAuthority();
		const bool Teams = State->Settings.Humans + State->Settings.NPCHumans >= 1 && State->Settings.Toys + State->Settings.NPCToys >= 1;
		const bool AllReady = View.Players > 0 && View.Ready == View.Players && State->Settings.Humans + State->Settings.Toys == View.Players;
		View.bCanStart = Host && Teams && AllReady;
		View.bGamepad = TB::UsingGamepad();
		View.ReadyKey = TB::KeyLabel(PC, TB::Keys::LobbyReady);
		View.StartKey = TB::KeyLabel(PC, TB::Keys::LobbyStart);
		// 開始の失敗や部屋の操作の結果は、遊ぶ場所を隠さない位置に残す。
		if (!PC->Notice.IsEmpty()) View.Notice = TBText::TranslateNotice(PC->Notice);
	}
	if (UTBHudLobby* Lobby = EnsureLobbyWidget())
	{
		Lobby->Show(this, View);
		bLobbyWanted = true;
	}
	if (!StageOpen) return;

	// ステージ設定の中身は WBP_HudStagePicker。ここは下書きから中身を集めて渡すだけ。
	if (DraftStage == INDEX_NONE || !PC->HasAuthority()) BeginStageDraft();
	NormalizeStageDraft();
	const int32 NPCCount = StageDraft.NPCHumans + StageDraft.NPCToys;
	const ETBTeam Preferred = Local ? Local->Preference : ETBTeam::None;
	FTBHudStageView Draft;
	Draft.bInteractive = Interactive;
	Draft.bHost = Host;
	Draft.Time = Duration(StageDraft.Duration);
	Draft.bLessTime = StageDraft.Duration > TB::Rules().Match.MinDuration;
	Draft.bMoreTime = StageDraft.Duration < TB::Rules().Match.MaxDuration;
	Draft.Batteries = Number(TEXT("Stage.Items"), StageDraft.RequiredItems);
	Draft.bFewerItems = StageDraft.RequiredItems > 1;
	Draft.bMoreItems = StageDraft.RequiredItems < TBLobbySettings::StageItemCount(DraftStage);
	Draft.Preferred = Preferred == ETBTeam::Human ? 1 : Preferred == ETBTeam::Toy ? 2 : 0;
	Draft.bTeamEnabled = Available && Local;
	Draft.bCanAddNPC = DraftPlayerCount + NPCCount < State->PlayerLimit;
	Draft.bNPCOn = NPCCount > 0;
	Draft.bNPCToggleEnabled = Draft.bNPCOn || Draft.bCanAddNPC;
	Draft.NPCHumans = StageDraft.NPCHumans;
	Draft.NPCToys = StageDraft.NPCToys;
	Draft.Stage = DraftStage;
	Draft.StageName = TBLobbySettings::StageDisplayName(DraftStage);
	Draft.Page = FString::Printf(TEXT("%02d / %02d"), TBLobbySettings::StagePage(DraftStage), TBLobbySettings::StagePageCount());
	if (!StageDraftNotice.IsNone()) Draft.Notice = TBText::String(*StageDraftNotice.ToString());
	if (UTBHudStagePicker* Picker = EnsureStagePickerWidget())
	{
		Picker->Show(this, Draft);
		bStagePickerWanted = true;
	}
}

void ATBHUD::DrawResults(const ATBGameState& MatchState)
{
	const auto* Viewer = Cast<ATBController>(GetOwningPlayerController());
	if (MatchState.Phase == ETBPhase::Results && (MatchState.Winner == ETBWinner::None ||
	    !(Viewer ? Viewer->IsResultShown() : MatchState.IsResultRevealed()))) return;
	// 見た目と配置は WBP_HudResults が持つ。ここは、何を出すかを決めて、文字を集めて渡すだけ。
	FTBHudResultView View;
	const bool ShowError = !MatchState.bTravelPending && !MatchState.LobbyReturnError.IsEmpty();
	const auto* ResultPlayer = GetOwningPlayerController()->GetPlayerState<ATBPlayerState>();
	const bool MissedRide = MatchState.bVehicleEscapeResult && ResultPlayer && ResultPlayer->Team == ETBTeam::Toy &&
	    !MatchState.EscapedInVehicle(ResultPlayer);
	const bool Celebrate = !ShowError && MatchState.Phase != ETBPhase::Aborted && !MissedRide;
	View.Look = Celebrate ? (MatchState.Winner == ETBWinner::Humans ? FTBHudResultView::ELook::Teal : FTBHudResultView::ELook::Gold)
	                      : FTBHudResultView::ELook::Paper;
	View.bCrown = Celebrate;
	View.Title = MatchState.Phase == ETBPhase::Aborted ? TBText::Literal(TEXT("Canvas.GameOver")) :
	    MatchState.bVehicleEscapeResult && ResultPlayer && ResultPlayer->Team == ETBTeam::Toy ?
	        (MatchState.EscapedInVehicle(ResultPlayer) ? TBText::Literal(TEXT("Canvas.Escaped")) : TBText::Literal(TEXT("Canvas.NotEscaped"))) :
	    MatchState.Winner == ETBWinner::Toys ? TBText::Literal(TEXT("Canvas.ToysWin")) : TBText::Literal(TEXT("Canvas.HumansWin"));
	const int32 Seconds = FMath::CeilToInt(FMath::Max(0., MatchState.EndTime - MatchState.GetServerWorldTimeSeconds()));
	if (UTBHudResults* Widget = EnsureResultsWidget())
	{
		auto Show = [&]
		{
			Widget->Show(this, View);
			bResultsWanted = true;
		};
		if (ShowError)
		{
			View.bError = true;
			View.ErrorText = TBText::TranslateNotice(MatchState.LobbyReturnError);
			if (MatchState.IsLobbyReturnStopped() && GetOwningPlayerController()->HasAuthority())
			{
				View.bRetry = true;
			}
			else
			{
				View.Status = MatchState.IsLobbyReturnStopped() ? TBText::Literal(TEXT("Canvas.WaitHostRetry")) :
				    FString::Format(TBText::Literal(TEXT("Canvas.RetrySeconds")), {Seconds});
			}
			Show();
			return;
		}
		View.Status = MatchState.bTravelPending ? TBText::Literal(TEXT("Canvas.TravelLobby")) :
		    FString::Format(TBText::Literal(TEXT("Canvas.LobbySeconds")), {Seconds});
		auto* PC = Cast<ATBController>(GetOwningPlayerController());
		if (MatchState.Phase == ETBPhase::Results && PC)
		{
			const auto* Mine = PC->GetPawn<ATBCharacter>();
			// 勝者は、自分のキャラクターを映したままにして、案内の札は出さない。
			// 観戦中は、映している勝者の名前と、切り替えられるときだけ切り替えのキーを出す。
			const auto* Watched = Mine && Mine->IsCelebrating() ? nullptr : PC->GetResultViewCharacter();
			if (Watched)
			{
				const bool bTeamWon = ResultPlayer && ((ResultPlayer->Team == ETBTeam::Toy && MatchState.Winner == ETBWinner::Toys) ||
				                                       (ResultPlayer->Team == ETBTeam::Human && MatchState.Winner == ETBWinner::Humans));
				const int32 Count = PC->ResultViewCandidates().Num();
				View.bSpectate = true;
				View.bSpectateMany = Count > 1;
				View.SpectateLine = FString::Format(TBText::Literal(TEXT("Canvas.Spectating")),
				    {bTeamWon ? TEXT("") : TBText::Literal(TEXT("Canvas.NextTime")), *Watched->TBPS()->GetPlayerName()});
				if (Count > 1)
					View.SpectateHint = FString::Format(TBText::Literal(TEXT("Canvas.NextPlayer")), {*TB::KeyLabel(PC, TB::Keys::ResultsNext)});
			}
		}
		Show();
	}
}

UTBHudResults* ATBHUD::EnsureResultsWidget()
{
	if (ResultsWidget) return ResultsWidget;
	if (bResultsWidgetFailed) return nullptr;
	ResultsWidget = UTBHudResults::Create(GetOwningPlayerController());
	if (!ResultsWidget)
	{
		bResultsWidgetFailed = true;
		return nullptr;
	}
	ResultsWidget->AddToViewport(52);
	return ResultsWidget;
}

void ATBHUD::DrawMatch(const ATBGameState& MatchState, ATBController& Controller)
{
	const auto* State = &MatchState;
	auto* PC = &Controller;
	const float S = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 800.f);
	const float W = Canvas->ClipX, H = Canvas->ClipY;
	const float U = FMath::Min(W / 1600.f, H / 900.f);
	const float ActionW = 222 * U, ActionH = 40 * U;
	const float ActionX = (W - ActionW) * .5f, ActionY = H * .878f - ActionH;
	const auto* Player = Controller.GetPlayerState<ATBPlayerState>();
	if (Controller.ShouldHidePreparationView())
	{
		// 準備中の黒と文字は WBP_HudBlackout。入場の道を見せている間は黒くせず、残り秒の帯だけ出す。
		const bool bEntrance = Controller.IsShowingEntranceApproach();
		const FString Text = bEntrance
		    ? FString::Format(TBText::Literal(TEXT("Canvas.EntranceSeconds")), {FMath::CeilToInt(MatchState.HideRemaining())})
		    : Player && Player->Team == ETBTeam::Human && MatchState.HidePreparation.bValid && MatchState.HidePreparation.bHiding
		    ? FString::Format(TBText::Literal(TEXT("Canvas.WaitHide")), {FMath::CeilToInt(MatchState.HideRemaining())})
		    : TBText::String(TEXT("Canvas.Preparing"));
		if (UTBHudBlackout* Blackout = EnsureBlackoutWidget())
		{
			Blackout->ShowPreparation(bEntrance, Text);
			bBlackoutWanted = true;
		}
		return;
	}
	DrawGazeEffects(Controller);
	// 帯・進行バー・救助・説得・お知らせ・照準は WBP_HudMatchCues。ここは中身を集めて渡すだけ。
	FTBHudCues Cues;
	// 3D の案内札が帯と重ならないよう、帯の下端だけ数える。
	float BannerY = 128 * S;
	if (MatchState.IsPreparing())
	{
		Cues.HideBanner = FString::Format(TBText::Literal(TEXT("Canvas.HideSeconds")), {FMath::CeilToInt(MatchState.HideRemaining())});
		BannerY += 42 * S;
	}
	const bool Child = Player && Player->Team == ETBTeam::Human;
	const auto* LocalCharacter = Controller.GetPawn<ATBCharacter>();
	// Keep destination labels in the constrained camera Canvas, including letterboxed views.
	// A projection alone is insufficient: a point behind the camera must still guide the turn.
	FVector GuideViewLocation;
	FRotator GuideViewRotation;
	Controller.GetPlayerViewPoint(GuideViewLocation, GuideViewRotation);
	const FVector GuideRight = FRotationMatrix(GuideViewRotation).GetUnitAxis(EAxis::Y);
	TArray<FBox2D> GuidePanels;
	GuidePanels.Emplace(FVector2D(W * .5f - 38 * S, H * .5f - 38 * S),
	    FVector2D(W * .5f + 38 * S, H * .5f + 38 * S));
	if (LocalCharacter && ((LocalCharacter->ContactItem && !LocalCharacter->IsGazeFrozen()) ||
	    (Child && LocalCharacter->StoreStarted >= 0 && LocalCharacter->HasCarriedToy())))
		GuidePanels.Emplace(FVector2D(ActionX - 10 * U, ActionY - 8 * U),
		    FVector2D(ActionX + ActionW + 6 * U, ActionY + ActionH + 4 * U));
	// 画面の端に寄せた札も、右側の操作ガイドとマイク表示には重ねない。どちらも画面に合わせて置いてあるので、ウィジェットの単位からピクセルへ戻す。
	if (ControlsWidget)
	{
		const float FromLocal = UWidgetLayoutLibrary::GetViewportScale(this);
		for (const FBox2D& Area : ControlsWidget->GetShownAreas()) GuidePanels.Emplace(Area.Min * FromLocal, Area.Max * FromLocal);
	}
	// 案内札の見た目は WBP_HudGuides。ここは置き場所を決めて、目的地ごとの札に渡すだけ。
	TOptional<FTBHudGuideLayout> MomGuide, BoxGuide, ExitGuide;
	auto DirectionCue = [&](const FVector& Destination, const TCHAR* LabelKey, TOptional<FTBHudGuideLayout>& Out,
	    float EdgeLane, bool bReached, const FString& Detail = FString())
	{
		if (!LocalCharacter || MatchState.IsPreparing() || Destination.ContainsNaN()) return;
		const FVector Delta = Destination - GuideViewLocation;
		const FVector Projected = Canvas->Project(Destination, false);
		const bool bInFront = FVector::DotProduct(Delta, GuideViewRotation.Vector()) > 0;
		const float GuideTop = FMath::Max(190 * S, BannerY + 8 * S);
		const bool bOnScreen = bInFront && !Projected.ContainsNaN() &&
		    Projected.X > 28 * S && Projected.X < W - 28 * S &&
		    Projected.Y > GuideTop && Projected.Y < H - 100 * S;
		// A destination ahead but above/below the view should not ask for a sideways turn.
		const bool bVerticalEdge = bInFront && !Projected.ContainsNaN() && !bOnScreen &&
		    Projected.X > 28 * S && Projected.X < W - 28 * S;
		const bool bAnchored = bOnScreen || bVerticalEdge;
		if (bReached && !bAnchored && Detail.IsEmpty()) return;
		const bool bLeft = FVector::DotProduct(Delta, GuideRight) < 0;
		const FString Label = TBText::String(LabelKey);
		float LabelW = 0, LabelH = 0;
		GetTextSize(Label, LabelW, LabelH, HeadingFont, .81f * U);
		const float Width = Detail.IsEmpty() ? FMath::Clamp(LabelW + (bAnchored ? 20 : 41) * U, 51 * U, 126 * U) : 166 * U;
		const float Height = (Detail.IsEmpty() ? 33.f : 46.f) * U;
		const FVector2D Pin(Projected.X, FMath::Clamp(Projected.Y, double(GuideTop), double(H - 100 * S)));
		const float X = bAnchored ? FMath::Clamp(float(Pin.X) - Width * .5f, 18 * S, W - Width - 18 * S) :
		    bLeft ? 18 * S : W - Width - 18 * S;
		const float MinY = GuideTop, MaxY = H - Height - 100 * S;
		float Y = FMath::Clamp(bAnchored ? float(Pin.Y) + 12 * S : H * EdgeLane, MinY, MaxY);
		// Labels may move aside, but their pin and connector still identify the real world point.
		const float CandidateY[] = {Y, Y - Height - 28 * S, Y + Height + 28 * S,
		    H * EdgeLane, MinY, MaxY};
		for (float Candidate : CandidateY)
		{
			Candidate = FMath::Clamp(Candidate, MinY, MaxY);
			const FBox2D Bounds(FVector2D(X - 6 * S, Candidate - 6 * S),
			    FVector2D(X + Width + 6 * S, Candidate + Height + 6 * S));
			if (!GuidePanels.ContainsByPredicate([&](const FBox2D& Other) { return Bounds.Intersect(Other); }))
			{
				Y = Candidate;
				break;
			}
		}
		GuidePanels.Emplace(FVector2D(X, Y), FVector2D(X + Width, Y + Height));
		FTBHudGuideLayout& Guide = Out.Emplace();
		Guide.Panel = FVector2D(X, Y);
		Guide.Size = FVector2D(Width, Height);
		Guide.bAnchored = bAnchored;
		Guide.Pin = Pin;
		Guide.Join = FVector2D(FMath::Clamp(Pin.X, double(X + 12 * S), double(X + Width - 12 * S)), Pin.Y < Y ? Y : Y + Height);
		Guide.bVerticalEdge = bVerticalEdge;
		Guide.EdgeSign = Projected.Y < Pin.Y ? -1.f : 1.f;
		Guide.bArrowLeft = !bAnchored && !bReached && bLeft;
		Guide.bArrowRight = !bAnchored && !bReached && !bLeft;
		Guide.Label = Label;
		Guide.Detail = Detail;
	};
	if (const auto* Mom = ATBMomArrivalZone::FindActive(GetWorld()); Mom && !MatchState.IsPreparing())
	{
		const auto& Event = Mom->State;
		Cues.MomBanner = FString::Format(TBText::Literal(TEXT("Canvas.MomSeconds")), {FMath::CeilToInt(Event.Remaining)});
		BannerY += 42 * S;
		if (Child)
		{
			if (Event.bOccupied)
			{
				GuidePanels.Emplace(FVector2D(W * .5f - 235 * S, H * .60f),
				    FVector2D(W * .5f + 235 * S, H * .60f + 100 * S));
				Cues.Persuade = FString::Format(TBText::Literal(TEXT("Canvas.Persuading")), {FString::Printf(TEXT("%.1f"), Event.Held), FString::Printf(TEXT("%.1f"), Event.RequiredHold)});
				Cues.PersuadeProgress = Event.Held / FMath::Max(.1f, Event.RequiredHold);
			}
			if (LocalCharacter)
				DirectionCue(Mom->GetActorLocation() + FVector(0, 0, 60), TEXT("Canvas.MomDestination"),
				    MomGuide, .36f, Mom->ContainsHuman(*LocalCharacter));
		}
	}
	// Use a short, persistent objective. World feedback and emotes never displace it.
	const TCHAR* Objective = MatchState.bEscapePhase ? TEXT("Canvas.StopEscape") : TEXT("Canvas.HumanObjective");
	if (!Child)
	{
		if (Player && Player->ToyState == ETBToyState::Boxed)
			Objective = TEXT("Canvas.BoxClimb");
		else if (MatchState.IsPreparing())
			Objective = TEXT("Canvas.HideObjective");
		else if (MatchState.bEscapePhase)
			Objective = LocalCharacter && IsValid(LocalCharacter->EscapeVehicle)
			    ? TEXT("Canvas.ExitObjective") : TEXT("Canvas.VehicleObjective");
		else
			Objective = TEXT("Canvas.ToyObjective");
	}
	// 目標の札・時計・集計は WBP_HudTopBar。ここは陣営・目標・数を渡すだけ。
	if (UTBHudTopBar* TopBar = EnsureTopBarWidget())
	{
		TopBar->Show(Child, Objective, FMath::Max(0, FMath::CeilToInt(MatchState.Remaining())), MatchState.Collected,
		    MatchState.Settings.RequiredItems, MatchState.BoxedCount, MatchState.Settings.Toys + MatchState.Settings.NPCToys);
		bTopBarWanted = true;
	}
	auto InteractionProgress = [&](const TCHAR* LabelKey, float Progress)
	{
		Cues.Action = TBText::String(LabelKey);
		Cues.ActionProgress = Progress;
	};
	if (LocalCharacter && LocalCharacter->ContactItem && !LocalCharacter->IsGazeFrozen())
		InteractionProgress(TEXT("Canvas.Collecting"), LocalCharacter->ItemProgress);
	if (Player && Player->Team == ETBTeam::Toy && MatchState.Box && MatchState.Box->Rescuers > 0)
	{
		Cues.Rescue = FString::Format(TBText::Literal(TEXT("Canvas.Rescuing")), {FMath::RoundToInt(MatchState.Box->RescueProgress * 100)});
		Cues.RescueProgress = MatchState.Box->RescueProgress;
	}
	if (auto* Character = Cast<ATBCharacter>(Controller.GetPawn());
	    Child && Character && !MatchState.IsPreparing() && Character->HasCarriedToy() &&
	    IsValid(MatchState.Box) && IsValid(MatchState.Box->InteractionPoint))
	{
		const bool NearBox = MatchState.Box->CanStoreFrom(Character);
		const FVector BoxLocation = MatchState.Box->InteractionPoint->GetComponentLocation();
		const bool Storing = Character->StoreStarted >= 0;
		const float Duration = FMath::Max(TB::Rules().Box.StoreSeconds, .01f);
		const float Elapsed =
		    Storing
		        ? FMath::Clamp(float(MatchState.GetServerWorldTimeSeconds() - Character->StoreStarted), 0.f, Duration)
		        : 0.f;
		const FString InteractKey = TB::KeyLabel(PC, TB::Keys::HumanInteract);
		const FString Prompt = !Storing && NearBox
		    ? FString::Format(TBText::Literal(TEXT("Canvas.StorePrompt")), {*InteractKey, FMath::RoundToInt(Duration)})
		    : FString();
		DirectionCue(BoxLocation + FVector(0, 0, 60), TEXT("Canvas.BoxDestination"), BoxGuide,
		    .52f, NearBox, Prompt);
		if (Storing) InteractionProgress(TEXT("Canvas.StoreProgress"), Elapsed / Duration);
	}
	if (MatchState.bEscapePhase && !MatchState.IsPreparing() && Player && Player->Team == ETBTeam::Toy &&
	    Player->ToyState == ETBToyState::Free && LocalCharacter && !LocalCharacter->Carrier && IsValid(LocalCharacter->EscapeVehicle))
	{
		if (!EscapeGuideExit.IsValid() || EscapeGuideExit->GetWorld() != GetWorld())
		{
			TActorIterator<ATBEscapeExit> It(GetWorld());
			EscapeGuideExit = It ? *It : nullptr;
		}
		if (EscapeGuideExit.IsValid() && IsValid(EscapeGuideExit->ExitArea))
			DirectionCue(EscapeGuideExit->ExitArea->GetComponentLocation(), TEXT("Canvas.ExitDestination"), ExitGuide, .52f, false);
	}
	Cues.bStuckHint = Controller.bStuckHint;
	if (!Controller.Notice.IsEmpty()) Cues.Notice = TBText::TranslateNotice(Controller.Notice);
	if (UTBHudMatchCues* MatchCues = EnsureCuesWidget())
	{
		MatchCues->Show(Cues);
		bCuesWanted = true;
	}
	if (UTBHudGuides* Guides = EnsureGuidesWidget())
	{
		// 置き場所は Canvas のピクセルで決めたので、ウィジェットの単位（DPI で割った大きさ）に直して渡す。
		const float ToLocal = 1.f / FMath::Max(UWidgetLayoutLibrary::GetViewportScale(this), .01f);
		Guides->Show(MomGuide.GetPtrOrNull(), BoxGuide.GetPtrOrNull(), ExitGuide.GetPtrOrNull(), U, S, ToLocal);
		bGuidesWanted = true;
	}
	if (CVarTBDebugHUD.GetValueOnGameThread() != 0)
	{
		DrawDebugHUD();
	}
}

UTBHudTopBar* ATBHUD::EnsureTopBarWidget()
{
	if (TopBarWidget) return TopBarWidget;
	if (bTopBarWidgetFailed) return nullptr;
	TopBarWidget = UTBHudTopBar::Create(GetOwningPlayerController());
	if (!TopBarWidget)
	{
		bTopBarWidgetFailed = true;
		return nullptr;
	}
	// Canvas と同じく、カメラの縦横比を固定したときは黒帯の内側に置く。確認やポーズの画面より下に出る。
	TopBarWidget->AddToPlayerScreen();
	return TopBarWidget;
}

UTBHudMatchCues* ATBHUD::EnsureCuesWidget()
{
	if (CuesWidget) return CuesWidget;
	if (bCuesWidgetFailed) return nullptr;
	CuesWidget = UTBHudMatchCues::Create(GetOwningPlayerController());
	if (!CuesWidget)
	{
		bCuesWidgetFailed = true;
		return nullptr;
	}
	// 上の 3 つと同じく、黒帯の内側で、確認やポーズの画面より下に出す。
	CuesWidget->AddToPlayerScreen();
	return CuesWidget;
}

UTBHudLobby* ATBHUD::EnsureLobbyWidget()
{
	if (LobbyWidget) return LobbyWidget;
	if (bLobbyWidgetFailed) return nullptr;
	LobbyWidget = UTBHudLobby::Create(GetOwningPlayerController());
	if (!LobbyWidget)
	{
		bLobbyWidgetFailed = true;
		return nullptr;
	}
	// Canvas と同じ範囲に置く。ステージ設定の暗幕より上、参加者一覧・確認・オプションの画面より下に出る。
	LobbyWidget->AddToPlayerScreen(1);
	return LobbyWidget;
}

UTBHudStagePicker* ATBHUD::EnsureStagePickerWidget()
{
	if (StagePickerWidget) return StagePickerWidget;
	if (bStagePickerWidgetFailed) return nullptr;
	StagePickerWidget = UTBHudStagePicker::Create(GetOwningPlayerController());
	if (!StagePickerWidget)
	{
		bStagePickerWidgetFailed = true;
		return nullptr;
	}
	// 暗幕がロビーの見出しと上のボタンの下に入るよう、ロビー（1）より下に置く。-1 は「いちばん上に足す」の意味になるので使わない。
	StagePickerWidget->AddToPlayerScreen(0);
	return StagePickerWidget;
}

UTBHudGuides* ATBHUD::EnsureGuidesWidget()
{
	if (GuidesWidget) return GuidesWidget;
	if (bGuidesWidgetFailed) return nullptr;
	GuidesWidget = UTBHudGuides::Create(GetOwningPlayerController());
	if (!GuidesWidget)
	{
		bGuidesWidgetFailed = true;
		return nullptr;
	}
	// 上の 3 つと同じく、黒帯の内側に置く（置き場所も黒帯の内側のピクセルで決めている）。
	GuidesWidget->AddToPlayerScreen();
	return GuidesWidget;
}

UTBHudBlackout* ATBHUD::EnsureBlackoutWidget()
{
	if (BlackoutWidget) return BlackoutWidget;
	if (bBlackoutWidgetFailed) return nullptr;
	BlackoutWidget = UTBHudBlackout::Create(GetOwningPlayerController());
	if (!BlackoutWidget)
	{
		bBlackoutWidgetFailed = true;
		return nullptr;
	}
	// Canvas と同じく黒帯の内側に置き、黒の上に出ていた他の UMG を隠さないよう一番下にする。
	BlackoutWidget->AddToPlayerScreen(-10);
	return BlackoutWidget;
}

void ATBHUD::BeginPlay()
{
	Super::BeginPlay();
	LoadGuideTable();
	PaperFont = TBPaper::Font(this);
	HeadingFont = TBPaper::Font(this, TBPaper::EFontRole::Heading);
}

void ATBHUD::DrawText(const FString& Text, FLinearColor Color, float X, float Y, UFont* Font, float Scale)
{
	if (!Canvas || Scale <= 0.f) return;
	UFont* Face = Font ? Font : PaperFont.Get();
	if (!Face) return;
	// Rasterize at the displayed size, instead of enlarging a cached 14pt glyph.
	const float Points = Face->LegacyFontSize * Scale;
	// Small Japanese glyphs lose strokes if hinted into a tiny atlas cell. Sample a
	// larger glyph at the same layout size and align the baseline to an output pixel.
	const int32 RasterPoints = FMath::Max(Face->LegacyFontSize, FMath::RoundToInt(Points));
	FCanvasTextItem Item(FVector2D(FMath::RoundToFloat(X), FMath::RoundToFloat(Y - 10.f * Scale)), FText::FromString(Text),
	    FSlateFontInfo(Face, RasterPoints), Color);
	Item.Scale = FVector2D(Points / RasterPoints);
	Canvas->DrawItem(Item);
}
