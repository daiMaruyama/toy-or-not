// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "Components/Button.h"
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
	if (GamepadEmotes.HandleShortcut(Key, Cast<ATBCharacter>(GetOwningPawn()))) return true;
	if (Key != EKeys::Gamepad_FaceButton_Right) return false;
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
	if (ControlsWidget && !bControlsWanted) ControlsWidget->Hide();
	if (LobbyControlsWidget && !bLobbyControlsWanted) LobbyControlsWidget->Hide();
	if (GazeShadeWidget && !bGazeShadeWanted) GazeShadeWidget->Hide();
}

// 演出の時刻から毎フレーム再現し、参加が遅れた端末でも同じカットに合わせる。
void ATBHUD::DrawMomAccents(float Time)
{
	using namespace TB::MomShot;
	if (Time < ReactionStart) return;
	if (Time < FreeTimeStart)
	{
		// 網点は画面に固定し、寄りの動きで模様が泳がないようにする。
		if (ReactionTone)
		{
			const float Pitch = FMath::Max(6.f, FMath::RoundToFloat(Canvas->ClipY / 90.f));
			DrawTexture(ReactionTone, 0, 0, Canvas->ClipX, Canvas->ClipY, 0, 0,
			            Canvas->ClipX / Pitch, Canvas->ClipY / Pitch, FLinearColor(0, 0, 0, .32f));
		}
		return;
	}
	const float Age = Time - FreeTimeStart;
	const FVector2D Size(Canvas->ClipX, Canvas->ClipY);
	const float Scale = FMath::Min(Canvas->ClipX / 960.f, Canvas->ClipY / 540.f);
	const FLinearColor Gold(1.f, .65f, .08f);
	TArray<FCanvasUVTri> Shapes;
	auto Triangle = [&](FVector2D A, FVector2D B, FVector2D C, FLinearColor Color)
	{
		FCanvasUVTri& Tri = Shapes.AddDefaulted_GetRef();
		Tri.V0_Pos = A;
		Tri.V1_Pos = B;
		Tri.V2_Pos = C;
		Tri.V0_Color = Tri.V1_Color = Tri.V2_Color = Color;
	};
	// 紙吹雪は中央を避け、左右に寄せる。
	const FLinearColor Colors[] = {Gold, {1.f,.12f,.18f}, {.12f,.9f,.86f}, {1.f,.94f,.72f}};

	// 紙の勝利札に沿って色旗を飾る。
	for (int32 i = 0; i < 18; ++i)
	{
		const double X = (i + .5) / 18.;
		const FVector2D Point(X * Size.X, (.025 + .14 * FMath::Sin(PI * X)) * Size.Y);
		const FVector2D Half(Size.X / 39., .011 * Size.Y * FMath::Cos(PI * X));
		Triangle(Point - Half, Point + Half, Point + FVector2D(0., Scale * 27.), Colors[i % 4]);
	}
	for (int32 i = 0; i < 48; ++i)
	{
		const float Phase = i * 5.37f + Age * 3.8f;
		const float X = .05f + .36f * (i * 17 % 47) / 47.f + .04f * FMath::Sin(Phase);
		const float Y = FMath::Frac(i * .384f + Age * (.18f + .025f * (i % 6)));
		const FVector2D Center = Size * FVector2D(i % 2 ? X : 1.f - X, Y * 1.06f - .03f);
		const FVector2D A = FVector2D(FMath::Cos(Phase), FMath::Sin(Phase)) * Scale * 6.;
		const FVector2D B = FVector2D(-A.Y, A.X) * (.34 + .21 * FMath::Sin(Phase * 2.f));
		const auto Color = Colors[(i + i / 5) % 4];
		Triangle(Center - A - B, Center + A - B, Center + A + B, Color);
		Triangle(Center + A + B, Center - A + B, Center - A - B, Color);
	}
	Canvas->K2_DrawTriangle(nullptr, Shapes);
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
		if (!bLobbySettingsOpen && !bStagePickerOpen) DrawControls(true);
		return;
	}
	if (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted)
	{
		if (State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::MomArrival)
			DrawMomAccents(State->ResultElapsed());
		if (State->ResultStyle == ETBResultStyle::TidyRoom && !State->IsResultRevealed())
			DrawTidySparkles(*State);
		else
			DrawResults(*State);
		// 結果の札が出ているときだけ。
		if (bResultsWanted) DrawControls();
	}
	else
	{
		DrawMatch(*State, *PC);
		DrawControls();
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

// 入力の更新は描画回数に依存させない。候補の順序は表示と同じ表から一度だけ作る。
void ATBHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ControlsView.Reset();
	const auto* State = TB::GS(GetWorld());
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	if (PC && State && GuideTable && bShowHUD && !bShowDebugInfo && !UTBGameViewportClient::IsUIHidden(GetWorld()) &&
	    !PC->IsShowingEntranceApproach() && !State->IsIgniting() && !IsStagePickerOpen() && !IsChatBlocked())
		PrepareControls(*State, *PC);
	if (!ControlsView || !TB::UsingGamepad())
	{
		GamepadEmotes = {};
		return;
	}
	GamepadEmotes.Tick(*PC, ControlsView->Emotes);
	ShowEmoteHints(*ControlsView);
}

void ATBHUD::PrepareControls(const ATBGameState& MatchState, ATBController& Controller)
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

	Context.bToyCelebration = Context.Scene == ETBGuideScene::Results && MatchState.ResultStyle == ETBResultStyle::MomArrival &&
	    Character && Character->IsCelebrating();
	ControlsView = TB::Guide::Build(GuideTable, &Controller, Context);
}

void ATBHUD::DrawControls(bool bLobby)
{
	if (!ControlsView) return;
	if (UTBHudControls* Controls = EnsureControlsWidget(bLobby))
	{
		Controls->Show(*ControlsView);
		(bLobby ? bLobbyControlsWanted : bControlsWanted) = true;
	}
}

void ATBHUD::ShowEmoteHints(FTBGuideView& View) const
{
	if (View.Emotes.IsEmpty()) return;
	if (IsChoosingEmote())
	{
		View.bHidden = false;
		View.Emotes[GamepadEmotes.Selection()].Key = TEXT(">");
		View.Emotes.Add({TB::FormatKey(EKeys::Gamepad_FaceButton_Right), TBText::GetLanguage() == TEXT("en") ? TEXT("Cancel") : TEXT("取り消す")});
		View.Emotes.Add({TEXT("RS ↑↓"), TBText::GetLanguage() == TEXT("en") ? TEXT("Choose, then release ↑") : TEXT("選んで十字キー↑を離す")});
		return;
	}
	View.Emotes.Reset();
	View.Emotes.Add({TB::FormatKey(EKeys::Gamepad_DPad_Up), TBText::String(TEXT("Guide.Emote")), true});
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
