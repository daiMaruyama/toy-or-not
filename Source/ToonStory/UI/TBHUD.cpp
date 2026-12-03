// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "TBHUD.h"
#include "UI/TBGameViewportClient.h"
#include "UI/TBHudConfirm.h"
#include "UI/TBHudPlayers.h"
#include "UI/TBHudResults.h"
#include "UI/TBHudPause.h"
#include "UI/TBHudBlackout.h"
#include "UI/TBHudGazeShade.h"
#include "UI/TBHudGuides.h"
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
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBController.h"
#include "Core/TBSession.h"
#include "Core/TBGameHelpers.h"
#include "GamePlay/TBBox.h"
#include "Components/SceneComponent.h"
#include "Engine/Canvas.h"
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
	bGazeShadeWanted = false;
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
	if (GazeShadeWidget && !bGazeShadeWanted) GazeShadeWidget->Hide();
}

// HUDは状態の表示だけを行う。勝敗や取得の判定はサーバー側で行う。
void ATBHUD::DrawTidySparkles(const ATBGameState& State)
{
	// Points on the moulding, furniture and floor in the original 960 x 540 corner view.
	struct FGlint { float Peak, X, Y, Radius; };
	static constexpr FGlint Glints[] = {
		{0.64f, 27, 102, 17}, {0.95f, 187, 174, 33}, {1.06f, 225, 361, 22}, {1.18f, 80, 313, 14},
		{1.57f, 269, 98, 22}, {1.72f, 325, 402, 36}, {1.85f, 177, 446, 14}, {2.14f, 355, 119, 19},
		{2.42f, 305, 322, 18}, {2.65f, 371, 442, 29}, {2.87f, 462, 171, 25}, {3.04f, 612, 382, 31},
		{3.18f, 340, 466, 16}, {3.49f, 644, 221, 23}, {3.72f, 553, 430, 23}, {3.93f, 696, 163, 27},
		{4.16f, 658, 307, 15}, {4.42f, 745, 196, 31}, {4.57f, 687, 426, 20}, {4.91f, 814, 140, 22},
		{5.10f, 883, 296, 37}, {5.21f, 750, 354, 18}, {5.53f, 944, 212, 25}, {5.76f, 864, 274, 21},
		{5.93f, 951, 402, 16},
	};
	const float Time = State.ResultElapsed();
	if (Time > 6.15f) return;
	const FRotationMatrix Axes(FVector(-331, 497, -166).Rotation());
	const FVector Corner(280, -402, 237);
	const float Focal = 480.f / FMath::Tan(FMath::DegreesToRadians(41.f));
	TArray<FCanvasUVTri> Triangles;
	for (const FGlint& Glint : Glints)
	{
		const float Delta = (Time - Glint.Peak) / .48f;
		if (FMath::Abs(Delta) >= 1.f) continue;
		const FVector Ray = Axes.TransformVector(FVector(1, (Glint.X - 480) / Focal, (270 - Glint.Y) / Focal));
		const FVector Pixel = Project(State.ResultShot.TransformPosition(Corner + Ray * 600));
		if (Pixel.Z <= 0) continue;
		const float Alpha = .5f + .5f * FMath::Cos(PI * Delta);
		const float Radius = Glint.Radius * (.35f + .65f * Alpha) * Canvas->ClipX / 1280.f;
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
	}
	if (!Triangles.IsEmpty()) Canvas->K2_DrawTriangle(nullptr, Triangles);
}

void ATBHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas || UTBGameViewportClient::IsUIHidden(GetWorld()))
	{
		return;
	}
	const auto* State = TB::GS(GetWorld());
	auto* PC = Cast<ATBController>(GetOwningPlayerController());
	if (!State || !PC)
	{
		return;
	}
	if (State->Phase == ETBPhase::Results && State->ResultStyle == ETBResultStyle::PictureBook && !State->IsResultRevealed())
	{
		DrawPictureBook(State->ResultElapsed());
		return;
	}
	BookPicture = nullptr;
	if (State->Phase != ETBPhase::Lobby || State->bTravelPending)
	{
		bLobbySettingsOpen = false;
		bStagePickerOpen = false;
		DraftStage = INDEX_NONE;
		StageDraftNotice = NAME_None;
	}
	if (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted ||
	    (State->Phase == ETBPhase::Playing && !PC->IsLeaveMenuOpen()))
	{
		bConfirmingLeave = false;
		bPlayersOpen = false;
		KickSelection.Reset();
		if (Options.IsValid() && Options->IsInViewport())
		{
			Options->Dismiss();
		}
	}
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
		return;
	}
	if (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted)
	{
		if (State->ResultStyle == ETBResultStyle::TidyRoom && !State->IsResultRevealed())
			DrawTidySparkles(*State);
		else if (State->ResultStyle == ETBResultStyle::TidyRoom && TidyFreeTime &&
		         !State->bTravelPending && State->LobbyReturnError.IsEmpty())
		{
			const int32 Seconds = FMath::Clamp(FMath::CeilToInt(State->EndTime - State->GetServerWorldTimeSeconds()), 0, 10);
			const int32 Cell = Seconds + (TBText::GetLanguage() == TEXT("en") ? 11 : 0);
			const float Width = FMath::Min(Canvas->ClipX * .83f, Canvas->ClipY * .76f);
			DrawTexture(TidyFreeTime, (Canvas->ClipX - Width) * .5f, Canvas->ClipY * .018f, Width, Width / 8.f,
			    (Cell % 2) * .5f, (Cell / 2) / 16.f, .5f, 1.f / 16.f);
		}
		else
			DrawResults(*State);
	}
	else
	{
		DrawMatch(*State, *PC);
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
