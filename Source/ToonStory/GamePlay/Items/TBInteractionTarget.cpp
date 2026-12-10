// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/Items/TBInteractionTarget.h"
#include "GamePlay/Items/TBInteractable.h"
#include "GamePlay/Items/TBDecoyToy.h"
#include "GamePlay/TBDummyToy.h"
#include "Character/TBCharacter.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBPlayerState.h"
#include "Data/TBRuleData.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"

namespace
{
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

FTBInteractionTarget TB::FindInteractionTarget(ATBCharacter* Character)
{
	if (!IsValid(Character) || !Character->CanAct() || Character->HasCarriedToy()) return {};
	const FVector Eye = Character->GetPawnViewLocation();
	const FVector Aim = Character->GetControlRotation().Vector();
	const auto& AimRules = TB::Rules().Aim;
	const float MinAlignment = FMath::Cos(FMath::DegreesToRadians(AimRules.AimAngle));
	FAimedTarget Best, BestGrabbable;
	auto Consider = [&](FTBInteractionTarget Target, const FVector& Location, bool bGrabbable)
	{
		const FVector Delta = Location - Eye;
		if (Delta.ContainsNaN()) return;
		const float Alignment = FVector::DotProduct(Aim, Delta.GetSafeNormal());
		const double DistanceSquared = Delta.SizeSquared();
		if (Alignment < MinAlignment) return;
		Best.Consider(Target, Alignment, DistanceSquared);
		if (bGrabbable) BestGrabbable.Consider(Target, Alignment, DistanceSquared);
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
					Consider({Actor, Action.Id, Character->IsHuman() && Actor->IsA<ATBDecoyToy>()}, Item->GetInteractionLocation(), false);
			}
		}
		else if (Character->IsHuman())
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
				FVector Extent;
				Actor->GetActorBounds(false, Location, Extent);
			}
			else continue;
			if (FVector::DistSquared(Character->GetActorLocation(), Location) <= FMath::Square(AimRules.CaptureDistance) &&
			    TB::ClearPath(Character, Actor, Eye, Location)) Consider({Actor, NAME_None, bDecoration}, Location, !bDecoration);
		}
	}
	return Best.Target.bUncarryableToy && BestGrabbable.Target.Actor ? BestGrabbable.Target : Best.Target;
}
