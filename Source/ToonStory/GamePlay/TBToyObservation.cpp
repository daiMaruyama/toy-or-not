// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/TBToyObservation.h"
#include "Character/TBCharacter.h"
#include "Character/TBNPCController.h"
#include "Components/CapsuleComponent.h"
#include "Core/TBController.h"
#include "Core/TBGameHelpers.h"
#include "Data/TBRuleData.h"
#include "GamePlay/Items/TBMirror.h"
#include "GamePlay/TBRuleMath.h"
#include "Math/RotationMatrix.h"
#include "EngineUtils.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "GamePlay/TBBoxEscapeCourse.h"
#include "GamePlay/TBRoundAchievements.h"

namespace
{
	// 頭・胴・足の3点について、視野の範囲と壁による遮蔽を確認する。凝視中なら、画面の中心の円に入っているかも見る。
	void EvaluateObservation(ATBCharacter* Toy, ATBCharacter* Human, bool& bSeen, bool& bGazed, bool* bMirrorOnlyGaze)
	{
		bSeen = bGazed = false;
		if (bMirrorOnlyGaze) *bMirrorOnlyGaze = false;
		if (!Toy || !Human || !Human->GetController())
		{
			return;
		}
		// NPCは追跡しているおもちゃだけを止められる。
		const auto* NPC = Cast<ATBNPCController>(Human->GetController());
		if (NPC && !NPC->IsTracking(Toy)) return;
		const FVector Eye = Human->GetPawnViewLocation();
		const FRotationMatrix Basis(Human->GetControlRotation());
		const FVector View = Basis.GetUnitAxis(EAxis::X);
		const FVector Right = Basis.GetUnitAxis(EAxis::Y);
		const FVector Up = Basis.GetUnitAxis(EAxis::Z);
		// 視野角と画面比率から、画面の端より少し内側を判定範囲にする。
		const auto& Vision = TB::Rules().Vision;
		// 画面が基準より狭い人は、映っている範囲まで判定を狭める。画面比は本人のPCから届いた値（届く前は基準の画面比）で、
		// 嘘で得をできないよう基準より広げる方向には使わない。
		const auto* HumanController = Cast<ATBController>(Human->GetController());
		// 凝視中はカメラが寄るので、寄った後の視野で判定する。寄るまでの短いずれは許す。
		const auto& GazeRules = TB::Rules().Gaze;
		const float FieldOfView = !NPC && Human->IsGazing() ? GazeRules.FieldOfView : Vision.FieldOfView;
		const auto Half = TBRuleMath::JudgeHalfAngles(FieldOfView, Vision.AspectWidth, Vision.AspectHeight,
		                                              Vision.EdgeMargin, HumanController ? HumanController->ViewAspect : 0.f);
		const float TanH = FMath::Tan(FMath::DegreesToRadians(Half.Horizontal));
		const float TanV = FMath::Tan(FMath::DegreesToRadians(Half.Vertical));
		// NPCは見つめているおもちゃを凝視しているとみなすので、円は見ない。
		const float GazeAngle = GazeRules.HalfAngle;
		const bool bGazing = !NPC && Human->IsGazing() && GazeAngle > 0.f;
		const float TanG = FMath::Tan(FMath::DegreesToRadians(FMath::Min(GazeAngle, 89.f)));
		const float SampleHeight = Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * Vision.BodySampleRatio;
		bool bDirectGazed = false;
		for (float HeightOffset : {SampleHeight, 0.f, -SampleHeight})
		{
			const FVector SamplePosition = Toy->GetActorLocation() + FVector(0, 0, HeightOffset);
			const FVector Delta = SamplePosition - Eye;
			const float Depth = FVector::DotProduct(View, Delta);
			const float Side = FVector::DotProduct(Right, Delta);
			const float Rise = FVector::DotProduct(Up, Delta);
			// 画面外のおもちゃを凍結させないよう、縦横の視野を判定する。
			const bool bOnScreen = Depth > 0 && FMath::Abs(Side) <= Depth * TanH && FMath::Abs(Rise) <= Depth * TanV;
			// 凝視は画面に映っているときだけ。円を広げても画面の外は止めない。
			const bool bInCone = bOnScreen && bGazing && TBRuleMath::InGazeCone(Depth, Side, Rise, GazeAngle);
			if (((bOnScreen && (!bSeen || (NPC && bMirrorOnlyGaze))) ||
			    (bInCone && (!bGazed || (bMirrorOnlyGaze && !bDirectGazed)))) &&
			    TB::ClearPath(Human, Toy, Eye, SamplePosition))
			{
				bSeen = true;
				bGazed |= bInCone;
				bDirectGazed |= bInCone || NPC != nullptr;
			}
			FVector MirrorHit;
			if (!bSeen && ATBMirror::FindView(Human,Toy,Eye,Human->GetControlRotation(),SamplePosition,TanH,TanV,MirrorHit)) bSeen = true;
			// 鏡は凝視の範囲も四角で見る。画面からはみ出す分は削る。
			if (bGazing && !bGazed && ATBMirror::FindView(Human,Toy,Eye,Human->GetControlRotation(),SamplePosition,
			                                              FMath::Min(TanG,TanH),FMath::Min(TanG,TanV),MirrorHit))
				bSeen = bGazed = true;
			if (bSeen && (bGazed || !bGazing) &&
			    (!bMirrorOnlyGaze || bDirectGazed || (!bGazing && !NPC))) break;
		}
		if (NPC) bGazed = bSeen;
		if (bMirrorOnlyGaze) *bMirrorOnlyGaze = bGazed && !bDirectGazed;
	}
}

void TB::ObserveToy(ATBCharacter* Toy, ATBCharacter* Human, bool& bSeen, bool& bGazed)
{
	EvaluateObservation(Toy, Human, bSeen, bGazed, nullptr);
}

TB::EToyGazeSource TB::ClassifyToyGaze(ATBCharacter* Toy, ATBCharacter* Human)
{
	bool bSeen = false, bGazed = false, bMirrorOnly = false;
	EvaluateObservation(Toy, Human, bSeen, bGazed, &bMirrorOnly);
	return !bGazed ? EToyGazeSource::None : bMirrorOnly ? EToyGazeSource::Mirror : EToyGazeSource::Direct;
}

// 視界に入るだけでは止めない。誰か1人にでも凝視され続けたら止める。
void TB::UpdateToyGaze(UWorld* World, UTBRoundAchievements& Achievements, float DeltaSeconds)
{
	using TBRuleMath::EGazeState;
	static_assert(uint8(ETBGazeState::Frozen) == uint8(EGazeState::Frozen) && uint8(ETBGazeState::Gazed) == uint8(EGazeState::Gazed));
	if (const auto* State = TB::GS(World); State && State->IsPreparing()) return;
	TArray<ATBCharacter*> Humans, Toys;
	for (TActorIterator<ATBCharacter> It(World); It; ++It)
	{
		auto* ToyPlayerInfo = It->TBPS();
		if (!ToyPlayerInfo)
		{
			continue;
		}
		if (ToyPlayerInfo->Team == ETBTeam::Human)
		{
			Humans.Add(*It);
		}
		else if (ToyPlayerInfo->Team == ETBTeam::Toy &&
		         (ToyPlayerInfo->ToyState == ETBToyState::Free || ToyPlayerInfo->ToyState == ETBToyState::Boxed))
		{
			Toys.Add(*It);
		}
		else if (ToyPlayerInfo->Team == ETBTeam::Toy)
		{
			ToyPlayerInfo->SetGaze(ETBGazeState::None);
		}
	}
	const auto& Gaze = TB::Rules().Gaze;
	for (auto* Toy : Toys)
	{
		auto* Info = Toy->TBPS();
		if (Toy->EscapeVehicle) { Toy->SetFrozen(false); Info->SetGaze(ETBGazeState::None); continue; }
		if (Info->ToyState == ETBToyState::Boxed)
		{
			const auto* State = TB::GS(World);
			const auto* Course = State ? ATBBoxEscapeCourse::Find(World, State->Box) : nullptr;
			if (Course && Course->Protects(Toy)) { Toy->SetFrozen(false); Info->SetGaze(ETBGazeState::None); continue; }
		}
		bool bSeen = false, bGazed = false;
		for (auto* Human : Humans)
		{
			if (!Toy->CanBeFrozenBy(Human)) continue;
			bool bHumanSeen = false, bHumanGazed = false;
			TB::ObserveToy(Toy, Human, bHumanSeen, bHumanGazed);
			bSeen |= bHumanSeen;
			bGazed |= bHumanGazed;
			if (bGazed) break;
		}
		// 止まっているかはbFrozenに合わせる。運搬などで外から解かれたら数え直す。
		TBRuleMath::FGazeStep Current{static_cast<EGazeState>(Info->GazeState), Info->GazedSeconds};
		if (Info->bFrozen) Current = {EGazeState::Frozen, 0.f};
		else if (Current.State == EGazeState::Frozen) Current = {};
		const auto Next = TBRuleMath::AdvanceGaze(Current, bSeen, bGazed, DeltaSeconds, Gaze.FreezeDelaySeconds,
		                                          Gaze.bReleaseWhenGazeEnds);
		Info->SetGaze(static_cast<ETBGazeState>(Next.State), Next.GazedSeconds);
		if (!Info->bFrozen && Next.State == EGazeState::Frozen && bGazed)
			Achievements.OnMirrorFreeze(Toy, Humans);
		Toy->SetFrozen(Next.State == EGazeState::Frozen);
	}
}
