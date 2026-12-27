// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Core/TBResultView.h"
#include "Core/TBController.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Data/TBCinematicShots.h"
#include "Data/TBPresentationData.h"
#include "GamePlay/TBBookCamera.h"
#include "GamePlay/TBMomStage.h"
#include "GamePlay/TBBoxLid.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/TBRuleMath.h"
#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "EngineUtils.h"
#include "Engine/World.h"

bool FTBResultView::HidesChat(const ATBGameState& State) const
{
	return State.Phase == ETBPhase::Results && State.ResultStyle == ETBResultStyle::MomArrival && !bResultRevealed;
}

bool FTBResultView::IsSpectatingResults() const
{
	const auto* State = TB::GS(Owner.GetWorld());
	const auto* Mine = Owner.GetPawn<ATBCharacter>();
	return State && State->Phase == ETBPhase::Results && !(Mine && Mine->IsCelebrating());
}

TArray<ATBCharacter*> FTBResultView::ResultViewCandidates() const
{
	TArray<ATBCharacter*> Result;
	if (!IsSpectatingResults()) return Result;
	if (const auto* Book = Cast<ATBBookCamera>(Owner.GetViewTarget()); Book && Book->IsFramingRoom()) return Result;
	for (TActorIterator<ATBCharacter> It(Owner.GetWorld()); It; ++It)
		if (It->IsCelebrating() && !It->TBPS()->IsABot()) Result.Add(*It);
	Result.Sort([](const ATBCharacter& A, const ATBCharacter& B)
	{
		return TBRuleMath::ResultsViewBefore(A.TBPS()->ToyState == ETBToyState::Boxed, false, A.TBPS()->GetPlayerId(),
		                                     B.TBPS()->ToyState == ETBToyState::Boxed, false, B.TBPS()->GetPlayerId());
	});
	return Result;
}

ATBCharacter* FTBResultView::GetResultViewCharacter() const
{
	if (!IsSpectatingResults()) return nullptr;
	for (ATBCharacter* Candidate : ResultViewCandidates())
		if (Candidate->TBPS() == ResultViewPlayer.Get()) return Candidate;
	return nullptr;
}

void FTBResultView::ViewNextResultPlayer(bool bInputBlocked, bool bPrevious)
{
	const auto* State = TB::GS(Owner.GetWorld());
	const auto Candidates = ResultViewCandidates();
	if (Candidates.Num() < 2 || bInputBlocked || !State || !bResultRevealed) return;
	const int32 Current = Candidates.IndexOfByKey(GetResultViewCharacter());
	const int32 Step = bPrevious ? Candidates.Num() - 1 : 1;
	ResultViewPlayer = Candidates[(Current + Step) % Candidates.Num()]->TBPS();
	UpdateResultView();
}

void FTBResultView::UpdateResultView()
{
	const auto* State = TB::GS(Owner.GetWorld());
	if (!State || State->Phase != ETBPhase::Results)
	{
		ResultViewPlayer.Reset();
		EndResultPresentation();
		return;
	}
	if (!UpdateResultPresentation(*State)) return;
	ATBCharacter* Target = nullptr;
	if ((State->ResultStyle == ETBResultStyle::PictureBook || State->ResultStyle == ETBResultStyle::MomArrival) && !IsSpectatingResults())
		Target = Owner.GetPawn<ATBCharacter>();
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
			for (TActorIterator<ATBCharacter> It(Owner.GetWorld()); It && !Target; ++It)
				if (It->IsCelebrating()) Target = *It;
	}
	else
	{
		// 箱にしまわれたおもちゃは箱の中にいる。箱の外の勝者がいれば、そちらを映す。
		auto Before = [this](const ATBCharacter* A, const ATBCharacter* B)
		{
			return TBRuleMath::ResultsViewBefore(A->TBPS()->ToyState == ETBToyState::Boxed, A == Owner.GetPawn(), A->TBPS()->GetPlayerId(),
			                                     B->TBPS()->ToyState == ETBToyState::Boxed, B == Owner.GetPawn(), B->TBPS()->GetPlayerId());
		};
		for (TActorIterator<ATBCharacter> It(Owner.GetWorld()); It; ++It)
			if (It->IsCelebrating() && (!Target || Before(*It, Target))) Target = *It;
	}
	// 決着、舞台、勝者の移動は別々に届く。自由時間に間に合わなければ、試合中の位置が映らなくなるまで待つ。
	if (State->ResultStyle == ETBResultStyle::MomArrival && !bResultRevealed)
	{
		TActorIterator<ATBMomStage> Stage(Owner.GetWorld());
		if (!Stage || !Stage->HasActorBegunPlay() || !Target ||
		    !Stage->GetRootComponent()->Bounds.GetBox().IsInside(Target->GetActorLocation()))
		{
			SetResultDarkness(1.f);
			return;
		}
		bResultCut = true;
		bResultRevealed = true;
		if (Owner.PlayerCameraManager) Owner.PlayerCameraManager->SetGameCameraCutThisFrame();
		if (ResultCamera.IsValid()) ResultCamera->Destroy();
		ResultCamera.Reset();
		SetResultDarkness(0.f);
	}
	if (Target && Owner.GetViewTarget() != Target)
	{
		// 覆いが抜けるときは、覆いの下で切り替えてつながない。
		if (bResultCut) Owner.SetViewTarget(Target);
		else Owner.SetViewTargetWithBlend(Target, .4f);
	}
	bResultCut = false;
}

void FTBResultView::SetResultDarkness(float Darkness)
{
	if (Owner.PlayerCameraManager && Darkness > 0.f)
	{
		Owner.PlayerCameraManager->SetManualCameraFade(Darkness, FLinearColor::Black, false);
		bResultFade = true;
	}
	else if (Owner.PlayerCameraManager && bResultFade)
	{
		Owner.PlayerCameraManager->StopCameraFade();
		bResultFade = false;
	}
}

bool FTBResultView::UpdateResultPresentation(const ATBGameState& State)
{
	const auto& Feel = TB::PresentationData().Result;
	const ETBResultStyle Style = State.ResultStyle;
	if (Style == ETBResultStyle::MomArrival)
	{
		if (bResultRevealed || State.IsResultRevealed()) return true;
		// 先に視点を切り替え、遅れて届いた場合は全員と同じ時刻のカットから映す。
		const bool bReady = ATBMomStage::ShowEntry(Owner, State, ResultCamera);
		SetResultDarkness(bReady ? 1.f - FMath::SmoothStep(.12f, .36f, float(State.ResultElapsed())) : 1.f);
		return false;
	}
	if (Style == ETBResultStyle::TidyRoom)
	{
		bResultRevealed = TB::TidyShot::UpdateCamera(Owner, State, ResultCamera, bResultRevealed);
		return false;
	}
	if (Style == ETBResultStyle::PictureBook)
	{
		bResultCut = !bResultRevealed;
		bResultRevealed = State.IsResultRevealed();
		return bResultRevealed && !ATBBookCamera::HoldFinalView(Owner, ResultCamera);
	}
	if (Style == ETBResultStyle::GardenDrive)
	{
		bResultRevealed = GardenView.Update(Owner, State, ResultCamera, bResultFade);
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
	SetResultDarkness(Dark);
	if (Style == ETBResultStyle::Lid)
		if (auto* Lid = ATBBoxLid::Find(Owner.GetWorld())) Lid->HoldForResult(TBRuleMath::ResultLidOpen(Elapsed, Feel.CoverSeconds, Feel.LidSlamSeconds));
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
		if (!ResultCamera.IsValid()) ResultCamera = Owner.GetWorld()->SpawnActor<ACameraActor>();
		if (ResultCamera.IsValid())
		{
			ResultCamera->SetActorTransform(State.ResultShot);
			if (Owner.GetViewTarget() != ResultCamera.Get()) Owner.SetViewTarget(ResultCamera.Get());
		}
	}
	return false;
}

float FTBResultView::ResultPresentationElapsed(const ATBGameState& State) const
{
	const float Elapsed = float(State.ResultElapsed());
	const float Cover = TB::PresentationData().Result.CoverSeconds;
	if (State.ResultStyle != ETBResultStyle::Car || Elapsed < Cover) return Elapsed;
	// 待っているあいだは覆いきった瞬間で止め、届いてからの秒を足す。
	return ResultPlacedAt < 0.f ? Cover : Cover + (Elapsed - ResultPlacedAt);
}

// 脱出した子がみな車から降り、車が走り終えて止まった様子が、このPCに届いている。
bool FTBResultView::IsCarResultPlacedHere(const ATBGameState& State) const
{
	for (TActorIterator<ATBEscapeVehicle> It(Owner.GetWorld()); It; ++It)
		if (It->IsResultDriving()) return false;
	for (const APlayerState* Escaped : State.EscapedPlayers)
		if (const auto* Toy = Escaped ? Escaped->GetPawn<ATBCharacter>() : nullptr; Toy && Toy->EscapeVehicle) return false;
	return true;
}

void FTBResultView::EndResultPresentation()
{
	if (ResultCamera.IsValid()) ResultCamera->Destroy();
	ResultCamera.Reset();
	if (bResultFade && Owner.PlayerCameraManager) Owner.PlayerCameraManager->StopCameraFade();
	bResultFade = false;
	bResultCut = false;
	bResultRevealed = false;
	GardenView = {};
	ResultPlacedAt = -1.f;
}
