// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "TBController.h"
#include "Data/TBCinematicShots.h"
#include "Character/TBCharacter.h"
#include "Algo/AllOf.h"
#include "Audio/TBAudioEvents.h"
#include "Audio/TBAudioSubsystem.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBGameMode.h"
#include "Core/TBLobbySettings.h"
#include "GamePlay/TBHumanEntrance.h"
#include "GamePlay/TBEntranceCamera.h"
#include "GamePlay/TBBoxLid.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "Data/TBPresentationData.h"
#include "Camera/PlayerCameraManager.h"
#include "GamePlay/TBRuleMath.h"
#include "Core/TBSession.h"
#include "Core/TBLobbyArrivalGate.h"
#include "Core/TBChat.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameUserSettings.h"
#include "Data/TBRuleData.h"
#include "UI/TBChatBox.h"
#include "UI/TBHUD.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "UI/TBGameViewportClient.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/TBInputSettings.h"
#include "Input/TBKeyLabels.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Components/InputComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "UI/TBScreenTransition.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "UObject/UObjectIterator.h"
#include "VoipListenerSynthComponent.h"

namespace
{
	// ほかの人の声を鳴らす部品は、エンジンがステージを移ったあとにしか片付けない。片付けるステージ（移る途中のつなぎの
	// ステージも含む）に登録されたまま残ると、あとで音の処理が消えた音を触って落ちるので、片付けのたびに止めて外す。
	// 声がまた届けば、エンジンが今のステージに作り直す。
	void ReleaseVoicePlayback(UWorld* World, bool, bool)
	{
		for (TObjectIterator<UVoipListenerSynthComponent> It; It; ++It)
		{
			if (It->GetWorld() != World)
			{
				continue;
			}
			It->Stop();
			if (UAudioComponent* Audio = It->GetAudioComponent(); Audio && Audio->IsRegistered())
			{
				Audio->UnregisterComponent();
			}
			if (It->IsRegistered())
			{
				It->UnregisterComponent();
			}
		}
	}
}

void ATBController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel)
{
	TalkReleased();
	Super::PreClientTravel(PendingURL, TravelType, bIsSeamlessTravel);
	bPreparationTravelMask = true;
	bPreparationTravelFailed = false;
	if (EntranceFoley.IsValid()) EntranceFoley->Stop();
	EntranceFoley.Reset();
	if (!UTBLoadingScreenSubsystem::IsClosingOverDeparture(GetWorld()))
	{
		bPreparationBlack = true;
		TBScreen::HoldBlack(this, true);
		SetViewTarget(this);
	}
	ReleaseVoicePlayback(GetWorld(), false, false);
	LobbyCamera.Reset();
	bLobbyCameraSearched = false;
	bLobbyCameraActive = false;
}

void ATBController::ClientRoomClosed_Implementation()
{
	if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>()) Session->RoomClosed();
}

void ATBController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsLocalController())
	{
		return;
	}
	const auto* State = TB::GS(GetWorld());
	const bool InLobby = State && State->Phase == ETBPhase::Lobby;
	if (!State || State->Phase != ETBPhase::Playing || State->IsIgniting()) bLeaveMenuOpen = false;
	UpdateChat();
	const auto* HUD = Cast<ATBHUD>(GetHUD());
	const bool BlockingPanel = HUD && (HUD->IsChatBlocked() || HUD->IsStagePickerOpen());
	const bool ShowMenu = State && (InLobby ? (BlockingPanel || IsChatOpen() || State->bTravelPending) :
	    (State->Phase != ETBPhase::Playing && State->Phase != ETBPhase::Results) || IsChatOpen() || bLeaveMenuOpen || BlockingPanel);
	const bool bClosingCurtain = UTBLoadingScreenSubsystem::IsClosingOverDeparture(GetWorld());
	if (!bClosingCurtain) UpdateLobbyCamera(InLobby || ShouldHidePreparationView());
	UpdateMenuInput(ShowMenu || (State && State->IsLobbyReturnStopped() && HasAuthority()), InLobby);
	if (!bClosingCurtain)
	{
		UpdateScreenTransition();
		UpdateIgnitionView(State);
	}
	UpdateResultView();
	UpdateViewAspect();
	SyncInputContexts();
	if (NoticeExpires > 0 && GetWorld()->GetTimeSeconds() > NoticeExpires)
	{
		Notice.Reset();
		NoticeExpires = 0;
	}
}

void ATBController::UpdateIgnitionView(const ATBGameState* Match)
{
	auto* Vehicle = Match && Match->IsIgniting() && !ShouldHidePreparationView() ? Match->Ignition.Vehicle.Get() : nullptr;
	if (IsValid(Vehicle))
	{
		if (!bWatchingIgnition)
		{
			TBScreen::HoldBlack(this, false);
			SetIgnoreLookInput(true);
			bWatchingIgnition = true;
		}
		if (GetViewTarget() != Vehicle) SetViewTarget(Vehicle);
	}
	else if (bWatchingIgnition)
	{
		SetIgnoreLookInput(false);
		bWatchingIgnition = false;
		if (GetPawn() && (!Match || Match->Phase == ETBPhase::Playing)) SetViewTarget(GetPawn());
	}
}

bool ATBController::IsSpectatingResults() const
{
	const auto* State = TB::GS(GetWorld());
	const auto* Mine = GetPawn<ATBCharacter>();
	return State && State->Phase == ETBPhase::Results && !(Mine && Mine->IsCelebrating());
}

TArray<ATBCharacter*> ATBController::ResultViewCandidates() const
{
	TArray<ATBCharacter*> Result;
	if (!IsSpectatingResults()) return Result;
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
		if (It->IsCelebrating() && !It->TBPS()->IsABot()) Result.Add(*It);
	Result.Sort([](const ATBCharacter& A, const ATBCharacter& B)
	{
		return TBRuleMath::ResultsViewBefore(A.TBPS()->ToyState == ETBToyState::Boxed, false, A.TBPS()->GetPlayerId(),
		                                     B.TBPS()->ToyState == ETBToyState::Boxed, false, B.TBPS()->GetPlayerId());
	});
	return Result;
}

ATBCharacter* ATBController::GetResultViewCharacter() const
{
	if (!IsSpectatingResults()) return nullptr;
	for (ATBCharacter* Candidate : ResultViewCandidates())
		if (Candidate->TBPS() == ResultViewPlayer.Get()) return Candidate;
	return nullptr;
}

void ATBController::ViewNextResultPlayer()
{
	const auto* State = TB::GS(GetWorld());
	const auto Candidates = ResultViewCandidates();
	if (Candidates.Num() < 2 || IsChatOpen() || bLobbyInput || !State || !IsResultShown()) return;
	const int32 Current = Candidates.IndexOfByKey(GetResultViewCharacter());
	ResultViewPlayer = Candidates[(Current + 1) % Candidates.Num()]->TBPS();
	UpdateResultView();
}

void ATBController::UpdateResultView()
{
	const auto* State = TB::GS(GetWorld());
	if (!State || State->Phase != ETBPhase::Results)
	{
		ResultViewPlayer.Reset();
		EndResultPresentation();
		return;
	}
	if (!UpdateResultPresentation(*State)) return;
	ATBCharacter* Target = nullptr;
	if (State->ResultStyle == ETBResultStyle::PictureBook && !IsSpectatingResults())
		Target = GetPawn<ATBCharacter>();
	else if (IsSpectatingResults())
	{
		// 選んだ勝者がいなくなったときだけ選び直す。プレイヤーの勝者がいなければNPCの勝者を映す（切り替えはしない）。
		Target = GetResultViewCharacter();
		if (!Target)
		{
			const auto Candidates = ResultViewCandidates();
			if (!Candidates.IsEmpty()) ResultViewPlayer = Candidates[0]->TBPS();
			Target = Candidates.IsEmpty() ? nullptr : Candidates[0];
		}
		if (!Target)
			for (TActorIterator<ATBCharacter> It(GetWorld()); It && !Target; ++It)
				if (It->IsCelebrating()) Target = *It;
	}
	else
	{
		// 箱にしまわれたおもちゃは箱の中にいる。箱の外の勝者がいれば、そちらを映す。
		auto Before = [this](const ATBCharacter* A, const ATBCharacter* B)
		{
			return TBRuleMath::ResultsViewBefore(A->TBPS()->ToyState == ETBToyState::Boxed, A == GetPawn(), A->TBPS()->GetPlayerId(),
			                                     B->TBPS()->ToyState == ETBToyState::Boxed, B == GetPawn(), B->TBPS()->GetPlayerId());
		};
		for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
			if (It->IsCelebrating() && (!Target || Before(*It, Target))) Target = *It;
	}
	if (Target && GetViewTarget() != Target)
	{
		// 覆いが抜けるときは、覆いの下で切り替えてつながない。
		if (bResultCut) SetViewTarget(Target);
		else SetViewTargetWithBlend(Target, .4f);
	}
	bResultCut = false;
}

bool ATBController::UpdateResultPresentation(const ATBGameState& State)
{
	const auto& Feel = TB::PresentationData().Result;
	const ETBResultStyle Style = State.ResultStyle;
	if (Style == ETBResultStyle::TidyRoom)
	{
		using namespace TB::TidyShot;
		const bool Revealed = State.IsResultRevealed();
		if (Revealed && bResultRevealed && ResultCamera.IsValid() && GetViewTarget() == ResultCamera.Get()) return false;
		const int32 StageId = TBLobbySettings::StageIndex(GetWorld());
		const bool DemoRoom = StageId == TBLobbySettings::DemoStageId;
		const float Time = State.ResultElapsed();
		const float Return = FMath::SmoothStep(PanEnd, FreeTimeStart, Time);
		const bool Residential = TBLobbySettings::IsResidentialStage(StageId);
		const bool MapleRoom = StageId == TBLobbySettings::MapleHouseStageId;
		const FVector PanEye = MapleRoom ? MapleCorner : Residential ? ResidentialCorner : Corner;
		const FVector LandingEye = MapleRoom ? MapleFreeEye : Residential ? ResidentialFreeEye : DemoRoom ? DemoFreeTimeEye : FreeTimeEye;
		FRotator Scan = (Residential ? ResidentialPanAim - PanEye : ScanDirection).Rotation();
		Scan.Yaw += FMath::Lerp(StartYaw, EndYaw, FMath::SmoothStep(PanStart, PanEnd, Time));
		const FVector Eye = FMath::Lerp(PanEye, LandingEye, Return);
		const FVector Look = FMath::Lerp(PanEye + Scan.Vector() * AimDistance, Residential ? ResidentialFreeAim : (DemoRoom ? DemoFreeTimeAim : FreeTimeAim), Return);
		const FTransform Pose = FTransform((Look - Eye).Rotation(), Eye) * State.ResultShot;
		if (!ResultCamera.IsValid())
		{
			ResultCamera = GetWorld()->SpawnActor<ACameraActor>();
			if (ResultCamera.IsValid() && DemoRoom)
			{
				auto& Settings = ResultCamera->GetCameraComponent()->PostProcessSettings;
				Settings.bOverride_AutoExposureBias = true;
				Settings.AutoExposureBias = DemoExposureBias;
				Settings.bOverride_BloomIntensity = true;
				Settings.BloomIntensity = DemoBloomIntensity;
				Settings.bOverride_ColorGamma = true;
				Settings.ColorGamma = FVector4(1.f, 1.f, 1.f, 1.12f);
			}
		}
		if (ResultCamera.IsValid())
		{
			ResultCamera->SetActorTransform(Pose);
			ResultCamera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(PanFOV, Residential ? ResidentialFreeFOV : FreeTimeFOV, Return));
			if (GetViewTarget() != ResultCamera.Get()) SetViewTarget(ResultCamera.Get());
			if (!bResultRevealed && Revealed) SetControlRotation(FRotator(0, Pose.Rotator().Yaw, 0));
		}
		bResultRevealed = Revealed && ResultCamera.IsValid();
		return false;
	}
	if (Style == ETBResultStyle::PictureBook)
	{
		bResultCut = !bResultRevealed;
		bResultRevealed = State.IsResultRevealed();
		return bResultRevealed;
	}
	if (Style == ETBResultStyle::GardenDrive)
	{
		const float Seconds = State.ResultElapsed();
		bResultRevealed = State.IsResultRevealed();
		// Ignition preloads the walk. Cover only clients still waiting for the replicated stage or its scenery.
		const auto* Garden = State.ResultGarden.Get();
		const bool StageVisible = Garden && Garden->IsStageVisible();
		if (!Garden || (!StageVisible && Garden->HasStage()))
		{
			bGardenCameraFixed = false;
			if (PlayerCameraManager && !bResultFade)
			{
				PlayerCameraManager->SetManualCameraFade(1.f, FLinearColor::Black, false);
				bResultFade = true;
			}
			return false;
		}
		if (PlayerCameraManager && bResultFade)
		{
			PlayerCameraManager->StopCameraFade();
			bResultFade = false;
		}
		if (!ResultCamera.IsValid()) ResultCamera = GetWorld()->SpawnActor<ACameraActor>();
		if (ResultCamera.IsValid())
		{
			const bool Fixed = StageVisible && bResultRevealed;
			if (!Fixed || !bGardenCameraFixed || GetViewTarget() != ResultCamera.Get())
			{
				ResultCamera->SetActorTransform(StageVisible ? Garden->CameraPose(Seconds) : State.ResultShot);
				ResultCamera->GetCameraComponent()->SetFieldOfView(ATBGardenDrive::CameraFieldOfView(Seconds));
			}
			bGardenCameraFixed = Fixed;
			if (bResultRevealed) SetControlRotation(FRotator(0, ResultCamera->GetActorRotation().Yaw, 0));
			if (GetViewTarget() != ResultCamera.Get())
			{
				SetViewTarget(ResultCamera.Get());
				if (PlayerCameraManager) PlayerCameraManager->SetGameCameraCutThisFrame();
			}
		}
		return false;
	}
	// 車の演出は、サーバーが覆いきる時刻に降ろして並べる。その様子がこのPCに届くまで真っ暗のまま待ち、届いた時刻から抜ける。
	// 届かないまま（退出など）でも止まり続けないよう、待つのはResultPlaceWaitLimit秒まで。
	constexpr float ResultPlaceWaitLimit = 2.f;
	const float ServerElapsed = float(State.ResultElapsed());
	bool bWaitingPlace = false;
	if (Style != ETBResultStyle::Car || ServerElapsed < Feel.CoverSeconds) ResultPlacedAt = -1.f;
	else if (ResultPlacedAt < 0.f)
	{
		if (IsCarResultPlacedHere(State) || ServerElapsed >= Feel.CoverSeconds + ResultPlaceWaitLimit) ResultPlacedAt = ServerElapsed;
		else bWaitingPlace = true;
	}
	const float Elapsed = ResultPresentationElapsed(State);
	// 車とふたは、覆いきる直前に暗くして、抜けるまでに戻す。
	const float Dark = Style == ETBResultStyle::Car || Style == ETBResultStyle::Lid
	    ? TBRuleMath::ResultDarkness(Elapsed, Feel.CoverSeconds, Feel.DarkenSeconds, Feel.RevealSeconds) : 0.f;
	if (PlayerCameraManager && Dark > 0.f)
	{
		PlayerCameraManager->SetManualCameraFade(Dark, FLinearColor::Black, false);
		bResultFade = true;
	}
	else if (PlayerCameraManager && bResultFade)
	{
		PlayerCameraManager->StopCameraFade();
		bResultFade = false;
	}
	if (Style == ETBResultStyle::Lid)
		if (auto* Lid = ATBBoxLid::Find(GetWorld())) Lid->HoldForResult(TBRuleMath::ResultLidOpen(Elapsed, Feel.CoverSeconds, Feel.LidSlamSeconds));
	if (!bWaitingPlace && (Style == ETBResultStyle::None || Elapsed >= Feel.CoverSeconds))
	{
		if (!bResultRevealed) bResultCut = Style != ETBResultStyle::None;
		bResultRevealed = true;
		if (ResultCamera.IsValid()) ResultCamera->Destroy();
		ResultCamera.Reset();
		return true;
	}
	bResultRevealed = false;
	// 決着の瞬間はそのままの画。その後、車とふたは決められたカメラへ切り替える。
	if (Elapsed >= Feel.DecisiveSeconds && (Style == ETBResultStyle::Car || Style == ETBResultStyle::Lid))
	{
		if (!ResultCamera.IsValid()) ResultCamera = GetWorld()->SpawnActor<ACameraActor>();
		if (ResultCamera.IsValid())
		{
			ResultCamera->SetActorTransform(State.ResultShot);
			if (GetViewTarget() != ResultCamera.Get()) SetViewTarget(ResultCamera.Get());
		}
	}
	return false;
}

float ATBController::ResultPresentationElapsed(const ATBGameState& State) const
{
	const float Elapsed = float(State.ResultElapsed());
	const float Cover = TB::PresentationData().Result.CoverSeconds;
	if (State.ResultStyle != ETBResultStyle::Car || Elapsed < Cover) return Elapsed;
	// 待っているあいだは覆いきった瞬間で止め、届いてからの秒を足す。
	return ResultPlacedAt < 0.f ? Cover : Cover + (Elapsed - ResultPlacedAt);
}

// 脱出した子がみな車から降り、車が走り終えて止まった様子が、このPCに届いている。
bool ATBController::IsCarResultPlacedHere(const ATBGameState& State) const
{
	for (TActorIterator<ATBEscapeVehicle> It(GetWorld()); It; ++It)
		if (It->IsResultDriving()) return false;
	for (const APlayerState* Escaped : State.EscapedPlayers)
		if (const auto* Toy = Escaped ? Escaped->GetPawn<ATBCharacter>() : nullptr; Toy && Toy->EscapeVehicle) return false;
	return true;
}

void ATBController::EndResultPresentation()
{
	if (ResultCamera.IsValid()) ResultCamera->Destroy();
	ResultCamera.Reset();
	if (bResultFade && PlayerCameraManager) PlayerCameraManager->StopCameraFade();
	bResultFade = false;
	bResultCut = false;
	bResultRevealed = false;
	bGardenCameraFixed = false;
	ResultPlacedAt = -1.f;
}

// 画面比を測る。基準より横長なら黒帯を出し（ATBCharacter::CalcCamera）、画面が狭い人の視界の判定を映っている
// 範囲に合わせられるよう、変わったときだけサーバーへ伝える。
void ATBController::UpdateViewAspect()
{
	int32 SizeX = 0;
	int32 SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || SizeY <= 0)
	{
		return; // 最小化中など
	}
	const float Aspect = FMath::Clamp(float(SizeX) / SizeY, .25f, 8.f);
	if (FMath::IsNearlyEqual(Aspect, ViewAspect, .001f))
	{
		return;
	}
	ViewAspect = Aspect;
	if (!HasAuthority())
	{
		ServerSetViewAspect(Aspect);
	}
}

void ATBController::ServerSetViewAspect_Implementation(float Aspect)
{
	// 判定では基準の画面比より広げる方向には使わないので、ここでは壊れた値だけ弾く。
	if (FMath::IsFinite(Aspect))
	{
		ViewAspect = FMath::Clamp(Aspect, .25f, 8.f);
	}
}

void ATBController::ClientPreparationBegin_Implementation(uint32 Round)
{
	PreparationStartRound = Round;
	bPreparationStartMask = true;
	bPreparationBlack = true;
	TBScreen::HoldBlack(this, true);
}

void ATBController::ClientPreparationCancelled_Implementation(uint32 Round)
{
	if (Round != PreparationStartRound) return;
	bPreparationStartMask = false;
	bPreparationTravelMask = false;
}

void ATBController::ClientPreparationTravelCancelled_Implementation()
{
	// Does not cancel a newer start. Only releases the old travel mask once pending really ends.
	bPreparationTravelFailed = true;
}

void ATBController::PreparationTravelFailed(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (World != GetWorld()) return;
	if (HasAuthority()) ClientPreparationTravelCancelled();
	else if (IsLocalController()) bPreparationTravelFailed = true;
}

void ATBController::ClientPreparationRole_Implementation(uint32 Round, ETBTeam Team)
{
	PreparationViewRound = Round;
	PreparationViewTeam = Team;
}

bool ATBController::ShouldHidePreparationView() const
{
	if (GetWorld()->GetMapName().EndsWith(TEXT("Title"))) return false;
	const auto* State = TB::GS(GetWorld());
	const auto* Info = GetPlayerState<ATBPlayerState>();
	if (!State) return true;
	// A released round with a powered car is already past the hidden entrance.
	// A Begin for a newer round must still cover any older replicated snapshot.
	if (State->Phase == ETBPhase::Playing && !State->bTravelPending && !State->IsPreparing() &&
	    State->Ignition.StartsAt >= 0 && Info && Info->Team != ETBTeam::None &&
	    (!bPreparationStartMask || PreparationStartRound == State->HidePreparation.Round))
		return false;
	if (bPreparationStartMask && (State->Phase != ETBPhase::Playing || !State->HidePreparation.bValid ||
	    State->HidePreparation.Round != PreparationStartRound || PreparationViewRound != PreparationStartRound ||
	    !Info || Info->Team != PreparationViewTeam)) return true;
	if (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted) return false;
	if (State->Phase == ETBPhase::Lobby)
		return State->bTravelPending || (bPreparationTravelMask && !bPreparationTravelFailed && !TBLobbySettings::IsLobby(GetWorld()));
	if (!Info || Info->Team == ETBTeam::None || !State->HidePreparation.bValid) return true;
	if (State->HidePreparation.Round != PreparationViewRound || Info->Team != PreparationViewTeam) return true;
	if (LastPhase != ETBPhase::Playing && State->HidePreparation.Round == LastCompletedPreparationRound) return true;
	return State->HidePreparation.bHiding && Info->Team == ETBTeam::Human;
}

// 切替はサーバーで確定して届くので、自分の状態を見てから演出を出す。
void ATBController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
	Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
	if (!bEntranceApproach) return;
	if (EntranceCamera.IsValid()) EntranceCamera->HideOriginalDoor(HiddenComponents);
	for (TActorIterator<ATBCharacter> It(GetWorld()); It; ++It)
	{
		const auto* Info = It->TBPS();
		if (!Info || Info->Team != ETBTeam::Human) continue;
		TInlineComponentArray<UPrimitiveComponent*> Parts;
		It->GetComponents(Parts, true);
		for (const auto* Part : Parts) HiddenComponents.Add(Part->GetPrimitiveSceneId());
	}
}

void ATBController::UpdateScreenTransition()
{
	const auto* State = TB::GS(GetWorld());
	const auto* Info = GetPlayerState<ATBPlayerState>();
	const bool WasApproach = bEntranceApproach;
	bEntranceApproach = false;
	const bool Hold = ShouldHidePreparationView();
	if (Hold)
	{
		bPreparationBlack = true;
		if (State && State->Phase == ETBPhase::Playing && State->HidePreparation.bValid &&
		    State->HidePreparation.bHiding && Info && Info->Team == ETBTeam::Human &&
		    PreparationViewTeam == Info->Team && PreparationViewRound == State->HidePreparation.Round &&
		    (!bPreparationStartMask || PreparationStartRound == State->HidePreparation.Round))
		{
			if (!ApproachEntrance.IsValid()) ApproachEntrance = ATBHumanEntrance::Find(GetWorld());
			if (auto* Entrance = ApproachEntrance.Get())
			{
				FVector Location; FRotator Rotation;
				using namespace TB::EntranceShot;
				const float Seconds = Time(State->HideProgress());
				// Let the door close first. The remaining preparation time belongs to this player's own eyes.
				const float Blend = FMath::SmoothStep(HandoffStart, AuthoredSeconds, Seconds);
				if (GetPawn() && Entrance->CameraPose(FMath::SmoothStep(ApproachStart, ApproachEnd, Seconds), Location, Rotation))
				{
					if (!EntranceCamera.IsValid())
					{
						EntranceCamera = GetWorld()->SpawnActor<ATBEntranceCamera>();
						if (EntranceCamera.IsValid()) EntranceCamera->Stage(*Entrance);
					}
					if (EntranceCamera.IsValid())
					{
						float FOV;
						const bool bDoorJustClosed = EntranceCamera->Pose(Seconds, Location, Rotation, FOV);
						if (bDoorJustClosed) Entrance->PlayLocalDoorCloseSound(State->HidePreparation.Round);
						FMinimalViewInfo Eyes;
						GetPawn()->CalcCamera(0.f, Eyes);
						EntranceCamera->SetActorLocationAndRotation(FMath::Lerp(Location, Eyes.Location, Blend),
						    FQuat::Slerp(Rotation.Quaternion(), Eyes.Rotation.Quaternion(), Blend));
						EntranceCamera->GetCameraComponent()->SetFieldOfView(FMath::Lerp(FOV, Eyes.FOV, Blend));
						if (GetViewTarget() != EntranceCamera.Get()) SetViewTarget(EntranceCamera.Get());
						bEntranceApproach = true;
						TBScreen::HoldBlack(this, false);
						if (!WasApproach && Seconds < PeekEnd)
						{
							const auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>();
							const float Volume = Audio ? Audio->GetMasterVolume() * Audio->GetEffectsVolume() : 1.f;
							if (auto* Sound = LoadObject<USoundBase>(nullptr, TEXT("/Game/UI/Endings/Entrance/S_HumanPeek.S_HumanPeek")))
							{
								const double PreparationSeconds = State->HidePreparation.EndsAt - State->HidePreparation.StartsAt;
								const float SourceRate = RecordedPeekSeconds / PeekEnd;
								const float Pitch = SourceRate * AuthoredSeconds / FMath::Max(.1, PreparationSeconds);
								EntranceFoley = UGameplayStatics::SpawnSound2D(this, Sound, Volume, Pitch, Seconds * SourceRate);
							}
						}
						return;
					}
				}
			}
		}
	}
	if (WasApproach)
	{
		ApproachEntrance.Reset();
		if (EntranceFoley.IsValid()) EntranceFoley->Stop();
		EntranceFoley.Reset();
		if (GetPawn()) SetViewTarget(GetPawn());
		if (State && State->Phase == ETBPhase::Playing && !State->IsPreparing())
			if (const auto* Entrance = ATBHumanEntrance::Find(GetWorld()); Entrance && Entrance->DoorSound)
			{
				const auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>();
				const float Volume = Audio ? Audio->GetMasterVolume() * Audio->GetEffectsVolume() : 1.f;
				UGameplayStatics::PlaySound2D(this, Entrance->DoorSound, Volume);
			}
		if (EntranceCamera.IsValid()) EntranceCamera->Destroy();
		EntranceCamera.Reset();
	}
	if (Hold)
	{
		TBScreen::HoldBlack(this, true);
		return;
	}
	if (bPreparationBlack)
	{
		TBScreen::HoldBlack(this, false);
		bPreparationBlack = false;
	}
	bPreparationTravelMask = false;
	bPreparationStartMask = false;
	if (State && State->Phase == ETBPhase::Playing && State->HidePreparation.bValid && !State->HidePreparation.bHiding)
		LastCompletedPreparationRound = State->HidePreparation.Round;
	if (!State || !Info)
	{
		return;
	}
	// ロビーに戻る
	const bool bReturnedToLobby = State->Phase == ETBPhase::Lobby && LastPhase != ETBPhase::Lobby;
	// 箱に入れられる、助け出される、はどちらも箱の部屋との間を瞬間移動する。
	const bool bBoxed = Info->ToyState == ETBToyState::Boxed;
	const bool bWasBoxed = LastToyState == ETBToyState::Boxed;
	// 最後の1体の収納はそのまま試合終了になるので、ロビー以外なら出す。
	const bool bEnteredBox = bBoxed && !bWasBoxed && State->Phase != ETBPhase::Lobby;
	// 救助は試合中だけ。ロビーへ戻る時の状態リセットが先に届いても出さない（二重の暗転を防ぐ）。
	const bool bLeftBox = !bBoxed && bWasBoxed && State->Phase == ETBPhase::Playing;
	// 箱に入れられる時とロビーへの移動は暗転。助け出される時はフタが開く光を白で表す。
	if (bLeftBox)
	{
		TBScreen::PlayTransition(this, FLinearColor::White);
	}
	else if (bEnteredBox || bReturnedToLobby)
	{
		TBScreen::PlayTransition(this);
	}
	LastPhase = State->Phase;
	LastToyState = Info->ToyState;
}

void ATBController::UpdateLobbyCamera(bool InLobby)
{
	// Pawn の所持で視点が戻る場合も、ロビーではマップの固定カメラを維持する。
	if (InLobby)
	{
		if (!bLobbyCameraSearched)
		{
			bLobbyCameraSearched = true;
			for (TActorIterator<ACameraActor> It(GetWorld()); It; ++It)
			{
				if (It->ActorHasTag(TEXT("TBLobbyCamera")))
				{
					LobbyCamera = *It;
					It->GetCameraComponent()->bConstrainAspectRatio = false;
					break;
				}
			}
		}
		if (LobbyCamera.IsValid())
		{
			if (GetViewTarget() != LobbyCamera.Get()) SetViewTarget(LobbyCamera.Get());
			bLobbyCameraActive = true;
		}
	}
	else if (bLobbyCameraActive && GetPawn())
	{
		if (bPreparationBlack) SetViewTarget(GetPawn());
		else SetViewTargetWithBlend(GetPawn(), .35f);
		bLobbyCameraActive = false;
	}
}

void ATBController::UpdateMenuInput(bool ShowMenu, bool LobbyPointer)
{
	const bool ShowPointer = ShowMenu || LobbyPointer;
	if (!bInputModeInitialized || bLobbyInput != ShowMenu || bShowMouseCursor != ShowPointer)
	{
		if (ShowMenu) TalkReleased();
		const bool WasMenuOpen = bLobbyInput;
		bInputModeInitialized = true;
		bLobbyInput = ShowMenu;
		// The lobby camera is fixed: its controls and the moving pawn can share input.
		bShowMouseCursor = ShowPointer;
		bEnableClickEvents = ShowPointer;
		if (WasMenuOpen != ShowMenu)
		{
			SetIgnoreLookInput(ShowMenu);
			SetIgnoreMoveInput(ShowMenu);
			if (ShowMenu)
				if (auto* Body = Cast<ATBCharacter>(GetPawn()); Body && Body->TBPS() && Body->TBPS()->Team == ETBTeam::Toy)
					Body->UnCrouch(); // UI focus can consume the physical key-up; end the held fall now.
		}
		ApplyMenuInputMode();
	}
}

void ATBController::ApplyMenuInputMode()
{
	if (bShowMouseCursor)
	{
		FInputModeGameAndUI Mode;
		Mode.SetHideCursorDuringCapture(false);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		SetInputMode(Mode);
	}
	else
	{
		SetInputMode(FInputModeGameOnly());
	}
}

void ATBController::ClientEnableNetworkVoice_Implementation(bool bEnable)
{
	bVoiceInitialized = true;
	bOpenMicAllowed = bEnable;
	// Session registration may already have started the OSS microphone.
	LastVoiceTransmission.Reset();
	UpdateVoiceTransmission();
}

bool ATBController::IsOpenMic() const
{
	const auto* Settings = UTBGameUserSettings::Get();
	return Settings && bVoiceInitialized && bOpenMicAllowed && !Settings->UsesPushToTalk();
}

void ATBController::TalkPressed()
{
	const auto* HUD = GetHUD<ATBHUD>();
	if (bLobbyInput || IsChatOpen() || IsLeaveMenuOpen() || (HUD && HUD->IsChatBlocked()) ||
	    !FSlateApplication::IsInitialized() || !FSlateApplication::Get().IsActive()) return;
	bTalkKeyHeld = true;
	UpdateVoiceTransmission();
}

void ATBController::TalkReleased()
{
	if (!bTalkKeyHeld) return;
	bTalkKeyHeld = false;
	UpdateVoiceTransmission();
}

// チャットやメニューの最中は反応しない。選んだ状態は保存して、次の試合や起動でもそのまま。
void ATBController::ToggleGuide()
{
	const auto* HUD = GetHUD<ATBHUD>();
	auto* Settings = UTBGameUserSettings::Get();
	// 途中終了の結果画面は入力がメニュー扱いになるが、ガイドは切り替えられる。
	const auto* State = TB::GS(GetWorld());
	const bool bMenu = bLobbyInput && !(State && State->Phase == ETBPhase::Aborted);
	if (!Settings || bMenu || IsChatOpen() || IsLeaveMenuOpen() || (HUD && HUD->IsChatBlocked())) return;
	Settings->SetGuideHidden(!Settings->IsGuideHidden());
	Settings->SaveSettings();
}

void ATBController::FlushPressedKeys()
{
	Super::FlushPressedKeys();
	TalkReleased();
}

void ATBController::UpdateVoiceTransmission()
{
	if (!bVoiceInitialized || !GetLocalPlayer()) return;
	const auto* Settings = UTBGameUserSettings::Get();
	const bool bTransmit = Settings && Settings->ShouldTransmitVoice(bOpenMicAllowed, bTalkKeyHeld);
	// マイクの起動は重いので、部屋に入った直後は幕が閉じきってから。止めるほうは待たない。
	if (auto* Gate = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>() : nullptr; bTransmit && Gate && Gate->IsHeld())
	{
		if (!VoiceGateHandle.IsValid())
		{
			VoiceGateHandle = Gate->OnReleased.AddWeakLambda(this, [this, Gate]()
			{
				Gate->OnReleased.Remove(VoiceGateHandle);
				VoiceGateHandle.Reset();
				UpdateVoiceTransmission();
			});
		}
		return;
	}
	if (!LastVoiceTransmission.IsSet() || LastVoiceTransmission.GetValue() != bTransmit)
	{
		ToggleSpeaking(bTransmit);
		LastVoiceTransmission = bTransmit;
	}
}

void ATBController::BeginPlay()
{
	Super::BeginPlay();
	if (GEngine)
		PreparationTravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ATBController::PreparationTravelFailed);
	// 切断でタイトルへ戻るときや、移る途中のつなぎのステージの片付けでも外すよう、片付けの通知に一度だけ登録する。
	static const FDelegateHandle VoiceCleanup = FWorldDelegates::OnWorldCleanup.AddStatic(&ReleaseVoicePlayback);
	if (IsLocalController())
	{
		if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>())
		{
			Session->Activate();
		}
	}
}

void ATBController::EndPlay(const EEndPlayReason::Type Reason)
{
	if (auto* Settings = UTBGameUserSettings::Get()) Settings->OnVoiceModeChanged.RemoveAll(this);
	bTalkKeyHeld = false;
	if (bVoiceInitialized && GetLocalPlayer()) StopTalking();
	bVoiceInitialized = false;
	if (GEngine) GEngine->OnTravelFailure().Remove(PreparationTravelFailureHandle);
	if (EntranceFoley.IsValid()) EntranceFoley->Stop();
	if (EntranceCamera.IsValid()) EntranceCamera->Destroy();
	ClearInputContexts();
	Super::EndPlay(Reason);
}

// 陣営はPlayerStateのTeamで決まる。ホストでは通知なしに書き換わるので、Pawnの持ち替えではなくTeamを毎フレーム見る。
void ATBController::SyncInputContexts()
{
	const auto* Settings = GetDefault<UTBInputSettings>();
	const auto* Info = GetPlayerState<ATBPlayerState>();
	const ETBTeam Team = Info ? Info->Team : ETBTeam::None;
	// リザルトで観戦している間は、陣営のキーの代わりに観戦のキーを付ける（右クリックが凝視とかぶらない）。
	const auto& RoleContext = IsSpectatingResults() ? Settings->ResultsContext
	                        : Team == ETBTeam::Human ? Settings->HumanContext
	                        : Team == ETBTeam::Toy   ? Settings->ToyContext
	                                                 : TSoftObjectPtr<UInputMappingContext>();
	// ロビーのキーはロビーの間だけ。GameStateが無いときは付けない。
	const auto* State = TB::GS(GetWorld());
	const auto& LobbyContext = State && State->Phase == ETBPhase::Lobby ? Settings->LobbyContext
	                                                                     : TSoftObjectPtr<UInputMappingContext>();
	TArray<TWeakObjectPtr<const UInputMappingContext>> Wanted;
	for (const auto* Soft : {&Settings->CommonContext, &LobbyContext, &RoleContext})
	{
		if (const auto* Context = Soft->IsNull() ? nullptr : Soft->LoadSynchronous())
		{
			Wanted.Add(Context);
		}
	}
	auto* Input = IsLocalController() ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()) : nullptr;
	// 記録が同じでも、エンジン側で外されていたら付け直す。
	if (Wanted == AppliedContexts &&
	    (!Input || Algo::AllOf(AppliedContexts, [Input](const auto& Context) { return Context.IsValid() && Input->HasMappingContext(Context.Get()); })))
	{
		return;
	}
	ClearInputContexts();
	if (!Input)
	{
		return;
	}
	for (int32 Index = 0; Index < Wanted.Num(); ++Index)
	{
		Input->AddMappingContext(Wanted[Index].Get(), Index);
		AppliedContexts.Add(Wanted[Index]);
	}
}

void ATBController::ClearInputContexts()
{
	TalkReleased();
	if (auto* Input = AppliedContexts.IsEmpty() ? nullptr : ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer()))
	{
		for (const auto& Context : AppliedContexts)
		{
			if (Context.IsValid()) Input->RemoveMappingContext(Context.Get());
		}
	}
	AppliedContexts.Reset();
}

// UserSettingsはSuper::ReceivedPlayerで作られる。直後の最初のGCより前に、キー設定用にIMCを登録する。
void ATBController::ReceivedPlayer()
{
	Super::ReceivedPlayer();
	if (IsLocalController())
	{
		UTBInputSettings::RegisterContexts(GetLocalPlayer());
		if (auto* Settings = UTBGameUserSettings::Get(); Settings && !Settings->OnVoiceModeChanged.IsBoundToObject(this))
			Settings->OnVoiceModeChanged.AddUObject(this, &ATBController::UpdateVoiceTransmission);
		UpdateVoiceTransmission();
	}
}

void ATBController::SetupInputComponent()
{
	Super::SetupInputComponent();
	auto* Enhanced = Cast<UEnhancedInputComponent>(InputComponent);
	if (!Enhanced)
	{
		return;
	}
	const auto* Settings = GetDefault<UTBInputSettings>();
	if (const UInputAction* Talk = Settings->PushToTalkAction.LoadSynchronous())
	{
		Enhanced->BindAction(Talk, ETriggerEvent::Started, this, &ATBController::TalkPressed);
		Enhanced->BindAction(Talk, ETriggerEvent::Completed, this, &ATBController::TalkReleased);
		Enhanced->BindAction(Talk, ETriggerEvent::Canceled, this, &ATBController::TalkReleased);
	}
	if (const UInputAction* Guide = Settings->GuideToggleAction.LoadSynchronous())
	{
		Enhanced->BindAction(Guide, ETriggerEvent::Started, this, &ATBController::ToggleGuide);
	}
	if (const UInputAction* Menu = Settings->MenuAction.LoadSynchronous())
	{
		Enhanced->BindAction(Menu, ETriggerEvent::Started, this, &ATBController::ToggleLeaveMenu);
	}
	if (const UInputAction* Ready = Settings->ReadyAction.LoadSynchronous())
	{
		Enhanced->BindAction(Ready, ETriggerEvent::Started, this, &ATBController::TBReady);
	}
	if (const UInputAction* Start = Settings->StartAction.LoadSynchronous())
	{
		Enhanced->BindAction(Start, ETriggerEvent::Started, this, &ATBController::TBStart);
	}
	if (const UInputAction* Next = Settings->ResultNextAction.LoadSynchronous())
	{
		Enhanced->BindAction(Next, ETriggerEvent::Started, this, &ATBController::ViewNextResultPlayer);
	}
}

void ATBController::ToggleLeaveMenu()
{
	if (UTBLoadingScreenSubsystem::IsCovering(GetGameInstance())) return;
	if (auto* HUD = Cast<ATBHUD>(GetHUD()); HUD && HUD->DismissConfirmation()) return;
	const auto* State = TB::GS(GetWorld());
	if (State && State->Phase == ETBPhase::Lobby && !State->bTravelPending && !IsChatOpen())
	{
		if (auto* HUD = Cast<ATBHUD>(GetHUD()))
		{
			if (HUD->IsStagePickerOpen()) HUD->NotifyHitBoxClick(TEXT("CancelStage"));
			else if (HUD->IsLobbySettingsOpen()) HUD->NotifyHitBoxClick(TEXT("CloseSettings"));
			else if (!HUD->IsChatBlocked()) HUD->NotifyHitBoxClick(TEXT("OpenSettings"));
		}
		return;
	}
	if (State && State->Phase == ETBPhase::Playing && !State->IsIgniting()) bLeaveMenuOpen = !bLeaveMenuOpen;
}

void ATBController::TBHost()
{
	if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>())
	{
		Session->Host();
	}
}

void ATBController::TBFind()
{
	if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>())
	{
		Session->Find();
	}
}

void ATBController::TBJoin(int32 Index)
{
	if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>())
	{
		Session->Join(Index);
	}
}

void ATBController::TBLeave()
{
	if (auto* Session = GetGameInstance()->GetSubsystem<UTBSession>())
	{
		Session->Leave();
	}
}

void ATBController::TBQuit()
{
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

bool ATBController::CanUseLobbyShortcuts() const
{
	const auto* State = TB::GS(GetWorld());
	const auto* HUD = Cast<ATBHUD>(GetHUD());
	return State && State->Phase == ETBPhase::Lobby && !State->bTravelPending &&
	    !UTBLoadingScreenSubsystem::IsCovering(GetGameInstance()) && !(HUD && HUD->IsChatBlocked());
}

void ATBController::TBReady()
{
	if (CanUseLobbyShortcuts()) ServerReady();
}

void ATBController::TBLobby()
{
	ServerReturnToLobby();
}

void ATBController::ServerReturnToLobby_Implementation()
{
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ATBGameMode>())
	{
		GameMode->ReturnToLobby(this);
	}
}

void ATBController::TBStart()
{
	if (CanUseLobbyShortcuts()) ServerStart();
}

void ATBController::TBRules(int32 HumanCount, int32 ToyCount, float Seconds, int32 Items)
{
	FTBSettings Settings;
	if (const auto* State = TB::GS(GetWorld())) Settings = State->Settings;
	Settings.Humans = HumanCount;
	Settings.Toys = ToyCount;
	Settings.Duration = Seconds;
	Settings.RequiredItems = Items;
	ServerRules(Settings);
}

void ATBController::TBPrefer(int32 Team)
{
	ServerPreference(Team == 1 ? ETBTeam::Human : Team == 2 ? ETBTeam::Toy : ETBTeam::None);
}

void ATBController::ServerReady_Implementation()
{
	auto* MatchInfo = TB::GS(GetWorld());
	auto* ToyPlayerInfo = GetPlayerState<ATBPlayerState>();
	if (MatchInfo && MatchInfo->Phase == ETBPhase::Lobby && !MatchInfo->bTravelPending && ToyPlayerInfo)
	{
		ToyPlayerInfo->bReady = !ToyPlayerInfo->bReady;
		ToyPlayerInfo->ForceNetUpdate();
		UTBAudioEvents::Emit(this, ToyPlayerInfo->bReady ? ETBSoundEvent::Ready : ETBSoundEvent::Unready, ToyPlayerInfo, FVector::ZeroVector);
	}
}

void ATBController::ServerStart_Implementation()
{
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ATBGameMode>())
	{
		GameMode->StartRound(this);
	}
}

void ATBController::ServerRules_Implementation(FTBSettings Rules)
{
	if (auto* GameMode = GetWorld()->GetAuthGameMode<ATBGameMode>())
	{
		GameMode->SetRules(this, Rules);
	}
}

void ATBController::ServerPreference_Implementation(ETBTeam Team)
{
	auto* MatchInfo = TB::GS(GetWorld());
	auto* ToyPlayerInfo = GetPlayerState<ATBPlayerState>();
	if (MatchInfo && MatchInfo->Phase == ETBPhase::Lobby && !MatchInfo->bTravelPending && ToyPlayerInfo &&
	    (Team == ETBTeam::None || Team == ETBTeam::Human || Team == ETBTeam::Toy))
	{
		if (ToyPlayerInfo->Preference != Team) ClientPlaySoundEvent(ETBSoundEvent::UIChange, FVector::ZeroVector);
		ToyPlayerInfo->Preference = Team;
		ToyPlayerInfo->ForceNetUpdate();
		if (auto* Mode = GetWorld()->GetAuthGameMode<ATBGameMode>()) Mode->SyncLobbyCounts();
	}
}

void ATBController::ClientNotice_Implementation(const FString& Message, bool bError)
{
	// キー名は{Mappable名}の印で届く。自分の割り当てに置き換える。
	Notice = TB::ExpandKeyTokens(this, Message);
	NoticeExpires = GetWorld()->GetTimeSeconds() + 5;
	if (bError) ClientPlaySoundEvent(ETBSoundEvent::UIError, FVector::ZeroVector);
}

bool ATBController::CanUseChat() const
{
	const auto* State = TB::GS(GetWorld());
	if (!IsLocalController() || !State || !TB::Chat::IsAvailable(State->Phase) || ShouldHidePreparationView() ||
	    UTBLoadingScreenSubsystem::IsCovering(GetGameInstance()) || UTBGameViewportClient::IsUIHidden(GetWorld()))
	{
		return false;
	}
	const auto* HUD = Cast<ATBHUD>(GetHUD());
	return !HUD || !HUD->IsChatBlocked();
}

bool ATBController::IsChatOpen() const
{
	return ChatBox && ChatBox->IsOpen();
}

// 使える間だけ画面に置く。使えなくなったら（試合開始、設定やオプションを開いた）閉じて外す。履歴はUTBChatLogに残る。
void ATBController::UpdateChat()
{
	if (!CanUseChat())
	{
		if (ChatBox)
		{
			CloseChat();
			if (UTBLoadingScreenSubsystem::IsClosingOverDeparture(GetWorld()))
			{
				// Keep the old lobby composition behind the travelling fabric, with input closed.
				ChatBox->SetVisibility(ESlateVisibility::HitTestInvisible);
				return;
			}
			ChatBox->RemoveFromParent();
			ChatBox = nullptr;
		}
		return;
	}
	if (!ChatBox)
	{
		ChatBox = UTBChatBox::Create(this);
		if (!ChatBox)
		{
			return;
		}
		// オプション画面（50）より奥。
		ChatBox->AddToViewport(40);
	}
	ChatBox->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	ChatBox->SetResultsLayout(TB::GS(GetWorld())->Phase != ETBPhase::Lobby);
}

bool ATBController::InputKey(const FInputKeyEventArgs& Params)
{
	// 開いている間のEnterは入力欄が受け取るので、ここへは閉じているときだけ来る。
	if (Params.Key == EKeys::Enter && Params.Event == IE_Pressed && ChatBox && !ChatBox->IsOpen())
	{
		OpenChat();
		return true;
	}
	return Super::InputKey(Params);
}

void ATBController::OpenChat()
{
	if (ChatBox && !ChatBox->IsOpen() && CanUseChat())
	{
		UpdateMenuInput(true);
		ChatBox->SetOpen(true);
	}
}

void ATBController::CloseChat()
{
	if (!IsChatOpen())
	{
		return;
	}
	ChatBox->SetOpen(false);
	// 試合が始まった同じフレームで閉じることもあるので、入力モードはロビー用と決めつけない。
	ApplyMenuInputMode();
	// ロビー用の入力モードはフォーカスを動かさないので、隠した入力欄から画面へ戻す。戻さないとEnterやロビーのキーが効かない。
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().SetAllUserFocusToGameViewport();
	}
}

bool ATBController::SendChat(const FString& Text)
{
	const double Now = FPlatformTime::Seconds();
	if (TB::Chat::IsTooSoon(LastChatSent, Now, TB::Rules().Chat.SendIntervalSeconds))
	{
		return false;
	}
	LastChatSent = Now;
	ServerSendChat(Text);
	return true;
}

void ATBController::ServerSendChat_Implementation(const FString& Text)
{
	const auto* State = TB::GS(GetWorld());
	const FString Message = TB::Chat::Clean(Text);
	const double Now = FPlatformTime::Seconds();
	if (!State || !TB::Chat::IsAvailable(State->Phase) || !PlayerState || Message.IsEmpty() ||
	    TB::Chat::IsTooSoon(LastChatAccepted, Now, TB::Rules().Chat.SendIntervalSeconds * TB::Chat::ServerSlack))
	{
		return;
	}
	LastChatAccepted = Now;
	const FString Name = TB::Chat::DisplayName(PlayerState);
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		if (auto* PC = Cast<ATBController>(It->Get()))
		{
			PC->ClientReceiveChat(Name, Message, PlayerState->GetPlayerId(), PlayerState->GetUniqueId().ToString());
		}
	}
}

void ATBController::ClientReceiveChat_Implementation(const FString& Name, const FString& Text, int32 SenderId,
                                                     const FString& SenderNetId)
{
	auto* Log = GetGameInstance()->GetSubsystem<UTBChatLog>();
	if (!Log)
	{
		return;
	}
	const bool bSelf = PlayerState && PlayerState->GetPlayerId() == SenderId;
	Log->Add(Name, TB::Chat::Filter(GetWorld(), TB::Chat::Clean(Text), SenderNetId), bSelf);
	// 画面のほかの所を見ていても届いたと分かるよう、ほかの人の発言だけ鳴らす。
	if (!bSelf)
	{
		ClientPlaySoundEvent(ETBSoundEvent::ChatMessage, FVector::ZeroVector);
	}
}

// 出入りの音はロビーの人数の変化で別に鳴るので、ここでは鳴らさない。
void ATBController::ClientReceiveChatNotice_Implementation(ETBChatNotice Kind, const FString& Name)
{
	if (auto* Log = GetGameInstance()->GetSubsystem<UTBChatLog>())
	{
		Log->AddNotice(TB::Chat::NoticeText(Kind, TB::Chat::Clean(Name)));
	}
}

void ATBController::ClientPlaySoundEvent_Implementation(ETBSoundEvent Event, FVector Location)
{
	// A shared output uses the same primary listener as voice, BGM and team-only loops.
	if (!IsLocalController() || !GetGameInstance() ||
	    GetGameInstance()->GetFirstLocalPlayerController(GetWorld()) != this)
	{
		return;
	}
	if (auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>())
	{
		Audio->PlaySoundEvent(Event, Location);
	}
}
