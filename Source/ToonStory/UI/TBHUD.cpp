// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "Components/Button.h"
#include "Input/TBInputSettings.h"
#include "Input/TBKeyLabels.h"
#include "Data/TBCinematicShots.h"
#include "Data/TBPresentationData.h"
#include "ToonStory.h"
#include "UI/TBGameViewportClient.h"
#include "UI/TBHudConfirm.h"
#include "UI/TBHudPlayers.h"
#include "UI/TBHudResults.h"
#include "UI/TBHudPause.h"
#include "UI/TBHudBlackout.h"
#include "UI/TBHudGazeShade.h"
#include "UI/TBHudGuides.h"
#include "UI/TBHudControls.h"
#include "UI/TBGuideRow.h"
#include "Audio/TBMicLevel.h"
#include "Core/TBGameUserSettings.h"
#include "Engine/DataTable.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "InputCoreTypes.h"
#include "GameplayTagContainer.h"
#include "UI/TBHudLobby.h"
#include "UI/TBHudStagePicker.h"
#include "UI/TBHudMatchCues.h"
#include "UI/TBHudTopBar.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "Core/TBLobbySettings.h"
#include "TBPaperStyle.h"
#include "TBUIText.h"
#include "TBOptionsMenu.h"
#include "Audio/TBAudioSubsystem.h"
#include "Character/TBCharacter.h"
#include "GamePlay/Items/TBCarryableItem.h"
#include "GamePlay/Items/TBInteractionTarget.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBController.h"
#include "Core/TBSession.h"
#include "Core/TBGameHelpers.h"
#include "GamePlay/TBBox.h"
#include "Components/SceneComponent.h"
#include "Engine/Canvas.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "CanvasTypes.h"
#include "Math/RotationMatrix.h"
#include "Math/TranslationMatrix.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"

void ATBHUD::NotifyHitBoxClick(FName Name)
{
	if (UTBLoadingScreenSubsystem::IsCovering(GetGameInstance())) return;
	Super::NotifyHitBoxClick(Name);
	LastClickedButton = Name;
	LastButtonClickTime = GetWorld()->GetTimeSeconds();
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	const auto* State = TB::GS(GetWorld());
	if (!PC || !State)
	{
		return;
	}
	// The shared options window owns input until it closes; preserve the stage draft underneath.
	if (Options.IsValid() && Options->IsInViewport()) return;
	if (auto* Audio = PC->GetGameInstance()->GetSubsystem<UTBAudioSubsystem>())
	{
		if (Name != TEXT("Ready") && Name != TEXT("Child") && Name != TEXT("Toy") && Name != TEXT("Either") &&
		    Name != TEXT("MoreChildren") && Name != TEXT("FewerChildren") && Name != TEXT("MoreToys") && Name != TEXT("FewerToys") &&
		    Name != TEXT("LessTime") && Name != TEXT("MoreTime") && Name != TEXT("FewerBatteries") && Name != TEXT("MoreBatteries"))
			Audio->PlaySoundEvent(Name == TEXT("Resume") || Name == TEXT("Leave") || Name == TEXT("CloseSettings") || Name == TEXT("CancelStage") ? ETBSoundEvent::UIBack : ETBSoundEvent::UIClick);
	}
	if (bConfirmingLeave)
	{
		if (Name == TEXT("CancelLeave")) bConfirmingLeave = false;
		else if (Name == TEXT("ConfirmLeave") && !State->bTravelPending)
		{
			bConfirmingLeave = false;
			PC->TBLeave();
		}
		return;
	}
	if (HandleSafetyClick(Name)) return;
	if (Name == TEXT("OpenOptions"))
	{
		Options = UTBOptionsMenu::Open(PC);
		return;
	}
	if (Name == TEXT("Resume"))
	{
		PC->ToggleLeaveMenu();
		return;
	}
	if (Name == TEXT("Leave") && !State->bTravelPending && (State->Phase == ETBPhase::Lobby || PC->IsLeaveMenuOpen()))
	{
		bConfirmingLeave = true;
		return;
	}
	if (Name == TEXT("RetryLobbyReturn") && State->IsLobbyReturnStopped() && PC->HasAuthority())
	{
		PC->TBLobby();
		return;
	}
	if (State->Phase != ETBPhase::Lobby)
	{
		return;
	}
	if (HandleLobbyPanelClick(Name) || TBLobbySettings::HandleClick(PC, Name)) return;
	if (Name == TEXT("Ready"))
	{
		PC->TBReady();
	}
	else if (Name == TEXT("Start"))
	{
		PC->TBStart();
	}
	else if (Name == TEXT("Child"))
	{
		PC->TBPrefer(1);
	}
	else if (Name == TEXT("Toy"))
	{
		PC->TBPrefer(2);
	}
	else if (Name == TEXT("Either"))
	{
		PC->TBPrefer(0);
	}
	else if (Name == TEXT("MoreChildren") || Name == TEXT("FewerChildren"))
	{
		PC->TBRules(State->Settings.Humans + (Name == TEXT("MoreChildren") ? 1 : -1), State->Settings.Toys,
		            State->Settings.Duration, State->Settings.RequiredItems);
	}
	else if (Name == TEXT("MoreToys") || Name == TEXT("FewerToys"))
	{
		PC->TBRules(State->Settings.Humans, State->Settings.Toys + (Name == TEXT("MoreToys") ? 1 : -1),
		            State->Settings.Duration, State->Settings.RequiredItems);
	}
}

bool ATBHUD::DismissConfirmation()
{
	if (bConfirmingLeave)
	{
		bConfirmingLeave = false;
		return true;
	}
	if (bPlayersOpen)
	{
		NotifyHitBoxClick(KickSelection.IsValid() ? TEXT("CancelKick") : TEXT("ClosePlayers"));
		return true;
	}
	return false;
}

bool ATBHUD::HandleGamepadShortcut(const FKey& Key)
{
	// 0 キーの隠しダンス。候補を開いた間だけ受け取り、手放す・挑発には渡さない。
	const bool bSecretDance = IsChoosingEmote() && Key == EKeys::Gamepad_FaceButton_Top;
	if (!bSecretDance && Key != EKeys::Gamepad_FaceButton_Right) return false;
	if (IsChoosingEmote())
	{
		SelectedEmote = INDEX_NONE;
		bEmoteCanceled = true;
		if (bSecretDance)
			if (auto* Pawn = Cast<ATBCharacter>(GetOwningPawn())) Pawn->RequestEmote(ETBEmoteKind::WildDance);
		return true;
	}
	if (Options.IsValid() && Options->IsInViewport()) return false;
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	if (!PC || (!IsChatBlocked() && !IsStagePickerOpen() && !PC->IsLeaveMenuOpen())) return false;
	PC->ToggleLeaveMenu();
	return true;
}

void ATBHUD::FocusMenu(bool bLobby)
{
	if (Options.IsValid() && Options->IsInViewport()) return;
	auto Focus = [](UUserWidget* Root, UButton* Button)
	{
		if (!Button || !Button->GetIsEnabled() || Root->HasFocusedDescendants()) return;
		if (Button->GetIsFocusable()) Button->SetKeyboardFocus();
		else if (auto* Choice = Button->GetTypedOuter<UTBTitleChoice>()) Choice->SetKeyboardFocus();
	};
	if (bConfirmWanted) Focus(ConfirmWidget, ConfirmWidget->GetCancelButton());
	else if (bPlayersWanted) Focus(PlayersWidget, PlayersWidget->GetBackButton());
	else if (bStagePickerWanted) Focus(StagePickerWidget, StagePickerWidget->GetSaveButton()->GetButton());
	else if (bPauseWanted) Focus(PauseWidget, PauseWidget->GetResumeCard()->GetButton());
	else if (bResultsWanted && ResultsWidget->GetRetryButton()->IsVisible()) Focus(ResultsWidget, ResultsWidget->GetRetryButton()->GetButton());
	else if (bLobby && bLobbyWanted) Focus(LobbyWidget, LobbyWidget->GetOptionsButton()->GetButton());
}

bool ATBHUD::IsChatBlocked() const
{
	// 設定の開閉はロビーを離れても残るので、ロビーの間だけ見る。
	const auto* State = TB::GS(GetWorld());
	return bConfirmingLeave || bPlayersOpen || (bLobbySettingsOpen && State && State->Phase == ETBPhase::Lobby) ||
	       (Options.IsValid() && Options->IsInViewport());
}

// HUD の部品は WBP。DrawHUD で出す必要があったものだけ残し、ほかは隠す。
// ShowHUD で消したときや ShowDebug の間は DrawHUD 自体が呼ばれないので、毎フレーム呼ばれる PostRender で隠す。
void ATBHUD::PostRender()
{
	bConfirmWanted = false;
	bPlayersWanted = false;
	bResultsWanted = false;
	bPauseWanted = false;
	bTopBarWanted = false;
	bCuesWanted = false;
	bBlackoutWanted = false;
	bLobbyWanted = false;
	bStagePickerWanted = false;
	bGuidesWanted = false;
	bControlsWanted = false;
	bLobbyControlsWanted = false;
	bGazeShadeWanted = false;
	const auto* Match = TB::GS(GetWorld());
	if (const auto* PC = Cast<ATBController>(GetOwningPlayerController()); PC && Match)
		UpdateMenusForPhase(*Match, *PC);
	if (Canvas && Match && Match->Phase == ETBPhase::Results && Match->ResultStyle == ETBResultStyle::PictureBook)
		DrawPictureBook(*Match);
	else ClearPictureBook();
	Super::PostRender();
	if (ConfirmWidget && !bConfirmWanted) ConfirmWidget->Hide();
	if (PlayersWidget && !bPlayersWanted) PlayersWidget->Hide();
	if (ResultsWidget && !bResultsWanted) ResultsWidget->Hide();
	if (PauseWidget && !bPauseWanted) PauseWidget->Hide();
	if (TopBarWidget && !bTopBarWanted) TopBarWidget->Hide();
	if (CuesWidget && !bCuesWanted) CuesWidget->Hide();
	if (BlackoutWidget && !bBlackoutWanted) BlackoutWidget->Hide();
	if (LobbyWidget && !bLobbyWanted) LobbyWidget->Hide();
	if (StagePickerWidget && !bStagePickerWanted) StagePickerWidget->Hide();
	if (GuidesWidget && !bGuidesWanted) GuidesWidget->Hide();
	if (!bControlsWanted && !bLobbyControlsWanted) SelectedEmote = INDEX_NONE;
	if (ControlsWidget && !bControlsWanted) ControlsWidget->Hide();
	if (LobbyControlsWidget && !bLobbyControlsWanted) LobbyControlsWidget->Hide();
	if (GazeShadeWidget && !bGazeShadeWanted) GazeShadeWidget->Hide();
}

void ATBHUD::DrawTidySparkles(const ATBGameState& State)
{
	// 元の960×540の構図で、家具や床にきらめきを置く位置。
	// きらめく時刻はパンの進行率で指定し、カメラ時間の調整に追従させる。
	struct FGlint { float PanProgress, X, Y, Radius; };
	static constexpr FGlint Glints[] = {
		{0.073950f, 27, 102, 17}, {0.126050f, 187, 174, 33}, {0.144538f, 225, 361, 22}, {0.164706f, 80, 313, 14},
		{0.230252f, 269, 98, 22}, {0.255462f, 325, 402, 36}, {0.277311f, 177, 446, 14}, {0.326050f, 355, 119, 19},
		{0.373109f, 305, 322, 18}, {0.411765f, 371, 442, 29}, {0.448739f, 462, 171, 25}, {0.477311f, 612, 382, 31},
		{0.500840f, 340, 466, 16}, {0.552941f, 644, 221, 23}, {0.591597f, 553, 430, 23}, {0.626891f, 696, 163, 27},
		{0.665546f, 658, 307, 15}, {0.709244f, 745, 196, 31}, {0.734454f, 687, 426, 20}, {0.791597f, 814, 140, 22},
		{0.823529f, 883, 296, 37}, {0.842017f, 750, 354, 18}, {0.895798f, 944, 212, 25}, {0.934454f, 864, 274, 21},
		{0.963025f, 951, 402, 16},
	};
	const float Time = State.ResultElapsed();
	using namespace TB::TidyShot;
	if (Time > PanEnd) return;
	const FTransform Origin = Room(State).PanOrigin();
	const float Focal = 480.f / FMath::Tan(FMath::DegreesToRadians(41.f));
	TArray<FCanvasUVTri> Triangles;
	const auto AddGlint = [&](const FVector& Pixel, float Peak, float Size)
	{
		const float Delta = (Time - Peak) / .48f;
		if (Pixel.Z <= 0 || FMath::Abs(Delta) >= 1.f) return;
		const float Alpha = .5f + .5f * FMath::Cos(PI * Delta);
		const float Radius = Size * (.35f + .65f * Alpha) * Canvas->ClipX / 1280.f;
		const FVector2D Center(Pixel.X, Pixel.Y);
		FVector2D Points[8];
		for (int32 I = 0; I < 8; ++I)
		{
			const float Angle = I * PI / 4 + Delta * .09f;
			const float R = Radius * (I % 2 ? .14f : 1.f);
			Points[I] = Center + FVector2D(.72f * FMath::Cos(Angle), FMath::Sin(Angle)) * R;
		}
		for (int32 I = 0; I < 8; ++I)
		{
			FCanvasUVTri& Tri = Triangles.AddDefaulted_GetRef();
			Tri.V0_Pos = Center; Tri.V1_Pos = Points[I]; Tri.V2_Pos = Points[(I+1)%8];
			Tri.V0_Color = FLinearColor(1, 1, .96f, Alpha);
			Tri.V1_Color = Tri.V2_Color = FLinearColor(1, .84f, .56f, Alpha * .8f);
		}
	};
	for (const FGlint& Glint : Glints)
	{
		const float Peak = FMath::Lerp(PanStart, PanEnd, Glint.PanProgress);
		if (FMath::Abs(Time - Peak) >= .48f) continue;
		const FVector Ray = Origin.TransformVectorNoScale(FVector(1, (Glint.X - 480) / Focal, (270 - Glint.Y) / Focal));
		AddGlint(Project(State.ResultShot.TransformPosition(Origin.GetLocation() + Ray * AimDistance)), Peak, Glint.Radius);
	}
	const auto& Props = State.TidyProps();
	for (int32 I = 0; I < Props.Num(); ++I)
		if (const auto* Prop = Props[I].Get(); Prop && FMath::Abs(Time - PropTime(I)) < .48f)
			AddGlint(Project(Prop->GetStaticMeshComponent()->Bounds.Origin), PropTime(I), 47.f);
	if (!Triangles.IsEmpty()) Canvas->K2_DrawTriangle(nullptr, Triangles);
}

void ATBHUD::UpdateMenusForPhase(const ATBGameState& State, const ATBController& Player)
{
	if (State.Phase != ETBPhase::Lobby || State.bTravelPending)
	{
		bLobbySettingsOpen = false;
		bStagePickerOpen = false;
		DraftStage = INDEX_NONE;
		StageDraftNotice = NAME_None;
	}
	if (State.Phase == ETBPhase::Results || State.Phase == ETBPhase::Aborted ||
	    (State.Phase == ETBPhase::Playing && !Player.IsLeaveMenuOpen()))
	{
		bConfirmingLeave = false;
		bPlayersOpen = false;
		KickSelection.Reset();
		if (Options.IsValid() && Options->IsInViewport())
		{
			Options->Dismiss();
		}
	}
}

// サーバーから届いた試合状態に合わせて、各プレイヤーのHUDを描く。
void ATBHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || UTBGameViewportClient::IsUIHidden(GetWorld())) return;
	const auto* State = TB::GS(GetWorld());
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	if (!State || !PC || PC->IsShowingEntranceApproach()) return;
	if (State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::PictureBook && !State->IsResultRevealed()) return;
	if (State->IsIgniting())
	{
		// 上下の黒帯と暗転は WBP_HudBlackout。ここは暗転の濃さを渡すだけ。
		const double Elapsed = State->IgnitionElapsed();
		const float Fade = 1.f - FMath::Clamp(6. * FMath::Min(Elapsed, FTBEscapeIgnition::Duration - Elapsed), 0., 1.);
		if (UTBHudBlackout* Blackout = EnsureBlackoutWidget())
		{
			Blackout->ShowIgnition(Fade);
			bBlackoutWanted = true;
		}
		return;
	}
	if (State->bTravelPending) bConfirmingLeave = false;
	if ((bConfirmingLeave || bPlayersOpen) && State->Phase == ETBPhase::Lobby)
	{
		DrawLobby();
	}
	if (bConfirmingLeave)
	{
		const bool Host = PC->HasAuthority();
		DrawConfirmation(TBText::String(Host ? TEXT("Root.Room.ConfirmClose") : TEXT("Root.Room.ConfirmLeave")),
		    Host ? TBText::String(TEXT("Root.Room.CloseDetail")) : FString(), TEXT("CancelLeave"), TEXT("ConfirmLeave"),
		    TBText::String(Host ? TEXT("Root.Room.Close") : TEXT("Stage.Leave")));
		return;
	}
	if (bPlayersOpen)
	{
		DrawPlayers();
		return;
	}
	if (State->Phase == ETBPhase::Lobby)
	{
		DrawLobby();
		// ステージ設定の画面を開いている間は、ガイドを出さない。
		if (!bLobbySettingsOpen && !bStagePickerOpen) DrawControls(*State, *PC);
		return;
	}
	if (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted)
	{
		if (State->ResultStyle == ETBResultStyle::TidyRoom && !State->IsResultRevealed())
			DrawTidySparkles(*State);
		else
			DrawResults(*State);
		// 結果の札が出ているときだけ。
		if (bResultsWanted) DrawControls(*State, *PC);
	}
	else
	{
		DrawMatch(*State, *PC);
		DrawControls(*State, *PC);
		if (PC->IsLeaveMenuOpen()) DrawPause();
	}
}

// 見た目と配置は WBP_HudPause が持つ。ここは出すだけ。押下とカーソルは、これまでのヒットボックスと同じ名前で HUD に届く。
void ATBHUD::DrawPause()
{
	if (UTBHudPause* Widget = EnsurePauseWidget())
	{
		Widget->Show(this);
		bPauseWanted = true;
	}
}

UTBHudPause* ATBHUD::EnsurePauseWidget()
{
	if (PauseWidget) return PauseWidget;
	if (bPauseWidgetFailed) return nullptr;
	PauseWidget = UTBHudPause::Create(GetOwningPlayerController());
	if (!PauseWidget)
	{
		bPauseWidgetFailed = true;
		return nullptr;
	}
	// ポーズから開くオプション（50）より奥、参加者一覧（54）と確認（55）より奥。Canvas で描いていたころと同じ重なり方。
	PauseWidget->AddToViewport(49);
	return PauseWidget;
}

// 通常HUDに内部状態だけを追加する。ロビー・結果画面の操作は置き換えない。
void ATBHUD::DrawDebugHUD()
{
	const auto* State = TB::GS(GetWorld());
	if (!State)
	{
		return;
	}
	const float Scale = FMath::Min(Canvas->ClipX / 1280.f, Canvas->ClipY / 800.f);
	float Y = 155.f * Scale;
	auto Line = [this, Scale, &Y](const FString& Text)
	{
		DrawText(Text, FLinearColor::Yellow, 24.f * Scale, Y, PaperFont, Scale);
		Y += 22.f * Scale;
	};
	for (const APlayerState* Player : State->PlayerArray)
	{
		if (const auto* Info = Cast<ATBPlayerState>(Player))
		{
			Line(FString::Printf(TEXT("%s | Team:%d State:%d Frozen:%d"), *Info->GetPlayerName(), int32(Info->Team),
			                     int32(Info->ToyState), Info->bFrozen));
		}
	}
	const auto* Viewer =
	    GetOwningPlayerController() ? GetOwningPlayerController()->GetPlayerState<ATBPlayerState>() : nullptr;
	if (Viewer && Viewer->Team == ETBTeam::Toy && State->Box)
	{
		Line(FString::Printf(TEXT("Rescue: %.0f%% | Rescuers: %d"), State->Box->RescueProgress * 100,
		                     State->Box->Rescuers));
	}
	// おもちゃ本人にだけ見られ方を出す。人間には出さない。
	if (const auto* Toy = Cast<ATBCharacter>(GetOwningPawn()); Toy && Viewer && Viewer->Team == ETBTeam::Toy)
	{
		Line(FString::Format(TBText::Literal(TEXT("Canvas.DebugGaze")), {Toy->IsGazeFrozen() ? TBText::Literal(TEXT("Canvas.DebugFrozen"))
		                                    : Toy->IsGazed()      ? TBText::Literal(TEXT("Canvas.DebugGazed"))
		                                    : Toy->IsSeen()       ? TBText::Literal(TEXT("Canvas.DebugSeen"))
		                                                          : TBText::Literal(TEXT("Canvas.DebugNone"))}));
	}
}

void ATBHUD::NotifyHitBoxBeginCursorOver(FName BoxName)
{
    Super::NotifyHitBoxBeginCursorOver(BoxName);
    if (auto* PC = GetOwningPlayerController())
        if (auto* Audio = PC->GetGameInstance()->GetSubsystem<UTBAudioSubsystem>()) Audio->PlaySoundEvent(ETBSoundEvent::UIHover);
}

// 今の場面と状態の札を集めて、WBP_HudControls に渡す。どの行を出すかは表（DT_HudGuide）が決める。
void ATBHUD::DrawControls(const ATBGameState& MatchState, ATBController& Controller)
{
	FTBGuideContext Context;
	const auto* Player = Controller.GetPlayerState<ATBPlayerState>();
	auto* Character = Cast<ATBCharacter>(Controller.GetPawn());
	if (MatchState.Phase == ETBPhase::Lobby)
	{
		Context.Scene = ETBGuideScene::Lobby;
	}
	else if (MatchState.Phase == ETBPhase::Results || MatchState.Phase == ETBPhase::Aborted)
	{
		Context.Scene = ETBGuideScene::Results;
	}
	else if (Player && Player->Team == ETBTeam::Human)
	{
		Context.Scene = ETBGuideScene::Human;
	}
	else if (Player && Player->Team == ETBTeam::Toy)
	{
		Context.Scene = Player->ToyState == ETBToyState::Boxed ? ETBGuideScene::Box : ETBGuideScene::Toy;
	}
	if (Context.Scene == ETBGuideScene::None) return;

	if (Controller.HasAuthority()) Context.States.AddTag(TB::Guide::Tags::Host);
	if (MatchState.BoxedCount > 0) Context.States.AddTag(TB::Guide::Tags::BoxHasToy);
	if (Character && Context.Scene == ETBGuideScene::Human)
	{
		const bool bCarrying = Character->HasCarriedToy();
		// 道具を持っている間のEは、置く操作だけになる。
		const bool bItem = IsValid(Character->CarriedItem);
		if (bItem) Context.States.AddTag(TB::Guide::Tags::CarryingItem);
		if (bCarrying || bItem) Context.States.AddTag(TB::Guide::Tags::Carrying);
		if (bCarrying || (!bItem && HasInteractionTarget(*Character))) Context.States.AddTag(TB::Guide::Tags::CanInteract);
	}
	if (Context.Scene == ETBGuideScene::Results && Controller.IsResultShown() && Controller.ResultViewCandidates().Num() > 1)
		Context.States.AddTag(TB::Guide::Tags::CanSwitchView);
	Context.bTalking = Controller.IsTransmittingVoice();
	Context.bOpenMic = Controller.IsOpenMic();
	if (Context.bTalking) Context.VoiceLevel = TB::LocalMicLevel(Controller);
	const auto* Settings = UTBGameUserSettings::Get();
	Context.bMicMuted = Settings && Settings->IsMicMuted();
	if (!Context.bOpenMic && !Context.bMicMuted) Context.States.AddTag(TB::Guide::Tags::PushToTalk);
	Context.bHidden = Settings && Settings->IsGuideHidden();

	// 表の読み込みが終わるまで（または表が無いとき）は出さない。
	if (!GuideTable) return;
	const bool bLobby = Context.Scene == ETBGuideScene::Lobby;
	if (UTBHudControls* Controls = EnsureControlsWidget(bLobby))
	{
		auto View = TB::Guide::Build(GuideTable, &Controller, Context);
		if (TB::UsingGamepad())
		{
			const FKey Hold = EKeys::Gamepad_DPad_Up;
			UpdateGamepadEmotes(View, Controller, Character, Controller.GetInputKeyTimeDown(Hold),
			                    Controller.GetInputAnalogKeyState(EKeys::Gamepad_RightY), Controller.WasInputKeyJustReleased(Hold));
		}
		else { SelectedEmote = INDEX_NONE; bEmoteCanceled = false; }
		Controls->Show(View);
		(bLobby ? bLobbyControlsWanted : bControlsWanted) = true;
	}
}

void ATBHUD::UpdateGamepadEmotes(FTBGuideView& View, ATBController& Controller, ATBCharacter* Character,
                                float HeldSeconds, float StickY, bool bReleased)
{
	static const TMap<FName, ETBEmoteKind> Kinds = {{TB::Keys::EmoteWave, ETBEmoteKind::Wave}, {TB::Keys::EmoteCheer, ETBEmoteKind::Cheer},
	    {TB::Keys::EmoteDance, ETBEmoteKind::Dance}, {TB::Keys::EmoteSurprise, ETBEmoteKind::Surprise}, {TB::Keys::EmoteHairDisappear, ETBEmoteKind::HairDisappear}};
	View.Emotes.RemoveAll([Character](const FTBGuideLine& Line)
	{
		const auto* Kind = Kinds.Find(Line.Action);
		return !Character || !Kind || !Character->SupportsEmoteKind(*Kind);
	});
	if (View.Emotes.IsEmpty() || Controller.IsChatOpen() || Controller.IsLeaveMenuOpen() || IsChatBlocked() || !Character->CanRequestEmote())
	{
		SelectedEmote = INDEX_NONE;
		View.Emotes.Reset();
		return;
	}
	const FKey Hold = EKeys::Gamepad_DPad_Up;
	if (HeldSeconds <= 0.f || bReleased) bEmoteCanceled = false;
	if (!bEmoteCanceled && HeldSeconds >= FMath::Max(.1f, GetDefault<UTBInputSettings>()->EmoteHoldSeconds))
	{
		if (!View.Emotes.IsValidIndex(SelectedEmote))
		{
			SelectedEmote = 0;
			bEmoteStickTilted = false;
		}
		if (!bEmoteStickTilted && FMath::Abs(StickY) > .6f)
		{
			const int32 Count = View.Emotes.Num();
			SelectedEmote = (SelectedEmote + (StickY > 0 ? -1 : 1) + Count) % Count;
			bEmoteStickTilted = true;
		}
		if (FMath::Abs(StickY) < .3f) bEmoteStickTilted = false;
		View.bHidden = false;
		View.Emotes[SelectedEmote].Key = TEXT(">");
		View.Emotes.Add({TB::FormatKey(EKeys::Gamepad_FaceButton_Right), TBText::GetLanguage() == TEXT("en") ? TEXT("Cancel") : TEXT("取り消す")});
		View.Emotes.Add({TEXT("RS ↑↓"), TBText::GetLanguage() == TEXT("en") ? TEXT("Choose, then release ↑") : TEXT("選んで十字キー↑を離す")});
		return;
	}
	if (View.Emotes.IsValidIndex(SelectedEmote) && bReleased)
		Character->RequestEmote(Kinds.FindChecked(View.Emotes[SelectedEmote].Action));
	SelectedEmote = INDEX_NONE;
	View.Emotes.Reset();
	View.Emotes.Add({TB::FormatKey(Hold), TBText::String(TEXT("Guide.Emote")), true});
}

bool ATBHUD::HasInteractionTarget(ATBCharacter& Character)
{
	constexpr double CheckInterval = 0.1;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now >= NextTargetCheck)
	{
		NextTargetCheck = Now + CheckInterval;
		bHasTarget = TB::FindInteractionTarget(&Character).Actor != nullptr;
	}
	return bHasTarget;
}

UTBHudControls* ATBHUD::EnsureControlsWidget(bool bLobby)
{
	TObjectPtr<UTBHudControls>& Widget = bLobby ? LobbyControlsWidget : ControlsWidget;
	bool& bFailed = bLobby ? bLobbyControlsWidgetFailed : bControlsWidgetFailed;
	if (Widget) return Widget;
	if (bFailed) return nullptr;
	Widget = UTBHudControls::Create(GetOwningPlayerController(), bLobby);
	if (!Widget)
	{
		bFailed = true;
		return nullptr;
	}
	Widget->AddToPlayerScreen();
	return Widget;
}

// 操作ガイドの表（DT_HudGuide）。DrawControls で同期に読むとカクつくので、HUD ができたときに非同期で読み始める。
void ATBHUD::LoadGuideTable()
{
	const FSoftObjectPath Path(TEXT("/Game/UI/Guide/DT_HudGuide.DT_HudGuide"));
	GuideTableHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,
	    FStreamableDelegate::CreateWeakLambda(this, [this, Path]()
	    {
		    GuideTable = Cast<UDataTable>(Path.ResolveObject());
		    if (!GuideTable) UE_LOG(LogToonStory, Log, TEXT("%s が読めないので、操作ガイドを出さない"), *Path.ToString());
	    }));
}
