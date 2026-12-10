// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "GamePlay/Items/TBCarryableItem.h"
#include "Character/TBCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Data/TBRuleData.h"
#include "Engine/World.h"
#include "UI/TBUIText.h"

ATBCarryableItem::ATBCarryableItem()
{
	SetReplicateMovement(true);
	Actions[0].AllowedTeams = ETBInteractionTeams::HumanOnly;
}

void ATBCarryableItem::BeginPlay()
{
	Super::BeginPlay();
	Actions[0].Label = TBText::Get(TEXT("Item.CarryablePickUp"));
	if (HasAuthority()) InitialPlacement = LastPlacement = GetActorTransform();
}

void ATBCarryableItem::EndPlay(const EEndPlayReason::Type Reason)
{
	ReleaseHolder();
	Super::EndPlay(Reason);
}

bool ATBCarryableItem::CanPerformAction_Implementation(const FTBInteractionContext& Context) const
{
	const auto* Character = Context.InstigatorCharacter.Get();
	return Character && !GetAttachParentActor() && !Character->CarriedItem && !Character->HasCarriedToy();
}

bool ATBCarryableItem::PerformAction_Implementation(const FTBInteractionContext& Context)
{
	auto* Character = Context.InstigatorCharacter.Get();
	if (!AttachToComponent(Character->CarryAnchor, FAttachmentTransformRules::SnapToTargetNotIncludingScale)) return false;
	Holder = Character;
	Character->CarriedItem = this;
	OnPickedUp();
	Character->ForceNetUpdate();
	ForceNetUpdate();
	return true;
}

bool ATBCarryableItem::PutDown(ATBCharacter* Character)
{
	if (!HasAuthority() || !Character || Holder.Get() != Character ||
	    Character->CarriedItem != this || !Character->CanAct()) return false;

	const FVector From = Character->GetPawnViewLocation();
	const FVector Forward = FRotator(0, Character->GetControlRotation().Yaw, 0).Vector();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(TBCarryablePlacement), false, Character);
	Query.AddIgnoredActor(this);
	const FTransform Upright(FRotator::ZeroRotator, FVector::ZeroVector, GetActorScale3D());
	const FBoxSphereBounds Bounds = Mesh->CalcBounds(Mesh->GetRelativeTransform() * Upright);
	const FVector Extent = Bounds.BoxExtent.ComponentMax(FVector(1));
	const auto Shape = FCollisionShape::MakeBox(Extent);
	const double FeetZ = Character->GetActorLocation().Z - Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	for (const double Distance : {static_cast<double>(TB::Rules().Aim.DropDistance), 0.0})
	{
		const FVector Start = From + Forward * Distance + FVector(Bounds.Origin.X, Bounds.Origin.Y, 0);
		FHitResult Hit;
		if (!From.Equals(Start) &&
		    GetWorld()->SweepSingleByChannel(Hit, From, Start, FQuat::Identity, ECC_Visibility, Shape, Query)) continue;
		const FVector End(Start.X, Start.Y, FeetZ - 100.f);
		if (!GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, Shape, Query) ||
		    Hit.bStartPenetrating || Hit.ImpactNormal.Z < .9f) continue;
		const FVector Position = Hit.Location - Bounds.Origin + FVector(0, 0, .5f);
		FinishPlacement(FTransform(FRotator::ZeroRotator, Position, GetActorScale3D()));
		return true;
	}
	return false;
}

void ATBCarryableItem::ReleaseHolder()
{
	if (auto* Character = Holder.Get(); Character && Character->CarriedItem == this)
	{
		Character->CarriedItem = nullptr;
		Character->ForceNetUpdate();
	}
	Holder.Reset();
}

void ATBCarryableItem::FinishPlacement(const FTransform& Placement)
{
	ReleaseHolder();
	DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
	SetActorTransform(Placement, false, nullptr, ETeleportType::TeleportPhysics);
	LastPlacement = Placement;
	OnPlaced();
	ForceNetUpdate();
}

void ATBCarryableItem::ReturnToPlacement()
{
	if (HasAuthority()) FinishPlacement(LastPlacement);
}

void ATBCarryableItem::ResetForRound()
{
	if (HasAuthority()) FinishPlacement(InitialPlacement);
}
