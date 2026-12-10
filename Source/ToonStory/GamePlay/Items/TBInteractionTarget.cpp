// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/Items/TBInteractionTarget.h"
#include "GamePlay/Items/TBInteractable.h"
#include "GamePlay/Items/TBDecoyToy.h"
#include "GamePlay/TBDummyToy.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBPlayerState.h"
#include "Data/TBRuleData.h"
#include "Input/TBKeyLabels.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"

namespace
{
	FVector DecorationCenter(const AActor& Decoration)
	{
		// 単一メッシュの人形は、登録済みコンポーネントの境界をそのまま使える。
		const auto* Root = Cast<UPrimitiveComponent>(Decoration.GetRootComponent());
		if (Root && Root->IsRegistered() && Decoration.GetComponents().Num() == 1) return Root->Bounds.Origin;
		FVector Center, Extent;
		Decoration.GetActorBounds(false, Center, Extent);
		return Center;
	}

	struct FAimedTarget
	{
		FTBInteractionTarget Target;
		double Alignment = -1.;
		double DistanceSquared = TNumericLimits<double>::Max();

		void Consider(FTBInteractionTarget Candidate, double Dot, double Distance)
		{
			if (Dot < Alignment || (FMath::IsNearlyEqual(Dot, Alignment) && Distance >= DistanceSquared)) return;
			Target = Candidate;
			Alignment = Dot;
			DistanceSquared = Distance;
		}
	};
}

bool FTBInteractionTarget::HandleItemInteraction(ATBCharacter& Character) const
{
	if (bUncarryableToy) TB::Notice(&Character, TB::Notices::WrongToy);
	if (auto* Item = Cast<ITBInteractable>(Actor))
	{
		FTBInteractionContext Context;
		Context.InstigatorCharacter = &Character;
		Context.ActionId = ActionId;
		Item->TryInteract(Context);
		return true;
	}
	return bUncarryableToy;
}

bool TB::IsWrongToyNoticeObsolete(const FString& Notice, const APawn* Pawn)
{
	if (Notice != TB::Notices::WrongToy) return false;
	const auto* Character = Cast<ATBCharacter>(Pawn);
	return Character && Character->HasCarriedToy();
}

FTBInteractionTarget TB::FindInteractionTarget(ATBCharacter* Character)
{
	if (!IsValid(Character) || !Character->CanAct() || Character->HasCarriedToy()) return {};
	const FVector Eye = Character->GetPawnViewLocation();
	const FVector Aim = Character->GetControlRotation().Vector();
	const auto& AimRules = TB::Rules().Aim;
	const float MinAlignment = FMath::Cos(FMath::DegreesToRadians(AimRules.AimAngle));
	const bool bHuman = Character->IsHuman();
	FAimedTarget BestUsable, BestLookalike;
	auto Consider = [&](FTBInteractionTarget Target, const FVector& Location)
	{
		const FVector Delta = Location - Eye;
		if (Delta.ContainsNaN()) return;
		const float Alignment = FVector::DotProduct(Aim, Delta.GetSafeNormal());
		const double DistanceSquared = Delta.SizeSquared();
		if (Alignment < MinAlignment) return;
		FAimedTarget& Best = Target.bUncarryableToy ? BestLookalike : BestUsable;
		Best.Consider(Target, Alignment, DistanceSquared);
	};
	for (TActorIterator<AActor> It(Character->GetWorld()); It; ++It)
	{
		AActor* Actor = *It;
		if (Actor == Character || Actor->IsActorBeingDestroyed()) continue;
		if (auto* Item = Cast<ITBInteractable>(Actor))
		{
			FTBInteractionContext Context;
			Context.InstigatorCharacter = Character;
			for (const auto& Action : Item->GetInteractionActions())
			{
				Context.ActionId = Action.Id;
				// CanInteract owns the action's reach and optional obstruction policy; no second range cap.
				if (Item->CanInteract(Context))
					Consider({Actor, Action.Id, bHuman && Actor->IsA<ATBDecoyToy>()}, Item->GetInteractionLocation());
			}
		}
		else if (bHuman)
		{
			FVector Location;
			bool bDecoration = false;
			if (auto* Toy = Cast<ATBCharacter>(Actor))
			{
				const auto* Player = Toy->TBPS();
				if (!Player || Player->Team != ETBTeam::Toy || Player->ToyState != ETBToyState::Free || Toy->Carrier || Toy->EscapeVehicle) continue;
				Location = Toy->GetActorLocation();
			}
			else if (auto* Dummy = Cast<ATBDummyToy>(Actor))
			{
				if (Dummy->Holder || Dummy->StoredBox) continue;
				Location = Dummy->Collision->GetComponentLocation();
			}
			else if (Actor->ActorHasTag(DecorativeToyTag) && !Actor->IsHidden())
			{
				bDecoration = true;
				Location = DecorationCenter(*Actor);
			}
			else continue;
			if (FVector::DistSquared(Character->GetActorLocation(), Location) <= FMath::Square(AimRules.CaptureDistance) &&
			    TB::ClearPath(Character, Actor, Eye, Location)) Consider({Actor, NAME_None, bDecoration}, Location);
		}
	}
	return BestUsable.Target.Actor ? BestUsable.Target : BestLookalike.Target;
}
