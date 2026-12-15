// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Character/TBCharacterEmotes.h"
#include "Character/TBCharacter.h"
#include "Character/TBToyCarVisual.h"
#include "Character/TBToyPresentation.h"
#include "Character/TBToyCharacter.h"
#include "Core/TBGameState.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBPlayerState.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	bool NewerEmoteRevision(uint32 A, uint32 B)
	{
		return A != 0 && (B == 0 || (A != B && uint32(A - B) <= uint32(MAX_int32)));
	}
}

double FTBCharacterEmotes::EmoteDuration(ETBEmoteKind Kind)
{
	switch (Kind)
	{
	case ETBEmoteKind::Wave: return 1.6;
	case ETBEmoteKind::Cheer: return 2.;
	case ETBEmoteKind::Dance: return 3.;
	case ETBEmoteKind::WildDance: return 6.;
	case ETBEmoteKind::Surprise: return 2.4;
	case ETBEmoteKind::HairDisappear: return 3.;
	default: return 0;
	}
}

int32 FTBCharacterEmotes::EmoteVisualIndex() const
{
	const auto* Toy = Cast<ATBToyCharacter>(&Owner);
	return Owner.TBPS() && Owner.TBPS()->Team == ETBTeam::Toy && Toy ? Toy->SelectedToyIndex : INDEX_NONE;
}

bool FTBCharacterEmotes::SupportsEmotes() const
{
	if (Owner.TBPS() && Owner.TBPS()->Team != ETBTeam::Toy) return TBToyPresentation::SupportsEmoteMesh(Owner.GetMesh()->GetSkeletalMeshAsset());
	const auto* Toy = Cast<ATBToyCharacter>(&Owner);
	if (!Toy || !Toy->ToyCatalogue.IsValidIndex(Toy->SelectedToyIndex) ||
	    !TBToyPresentation::SupportsEmoteClass(Toy->ToyCatalogue[Toy->SelectedToyIndex].Get())) return false;
	if (Owner.GetNetMode() == NM_DedicatedServer) return true;
	auto* Visual = Toy->ToyVisual->GetChildActor();
	if (!IsValid(Visual)) return false;
	if (Visual->IsA<ATBToyCarVisual>()) return true;
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
	for (auto* Part : Parts)
		if (!Part->LeaderPoseComponent.IsValid() && TBToyPresentation::SupportsEmoteMesh(Part->GetSkeletalMeshAsset())) return true;
	return false;
}

bool FTBCharacterEmotes::EmoteGameplayEligible() const
{
	const auto* State = TB::GS(Owner.GetWorld());
	const auto* Movement = Owner.GetCharacterMovement();
	const auto* Player = Owner.TBPS();
	const auto* OwnerController = Owner.GetController();
	const double Now = State ? State->GetServerWorldTimeSeconds() : 0;
	const bool Lobby = State && State->Phase == ETBPhase::Lobby && !State->bTravelPending;
	const bool Playing = State && Owner.CanAct() && FMath::IsFinite(State->EndTime) && State->EndTime > Now;
	const bool Results = State && Owner.IsCelebrating() && !State->bTravelPending;
	if (!State || !IsValid(Player) || (!Lobby && !Playing && !Results) || Owner.IsMovementLocked() || Owner.IsActorBeingDestroyed() ||
	    !State->PlayerArray.Contains(Player) || !FMath::IsFinite(Now) ||
	    !Movement || Owner.bIsCrouched || Movement->bWantsToCrouch || !Movement->IsMovingOnGround() || Owner.GetVelocity().ContainsNaN() || Owner.GetVelocity().Size2D() > 2.f ||
	    Owner.Carrier || Owner.HasCarriedToy() || Owner.bHoldingInteract || Owner.bRescuing || Owner.StoreStarted >= 0) return false;
	if ((Owner.HasAuthority() || Owner.IsLocallyControlled()) && (!IsValid(OwnerController) || OwnerController->GetPawn() != &Owner ||
	    OwnerController->GetPlayerState<ATBPlayerState>() != Player)) return false;
	return true;
}

bool FTBCharacterEmotes::EmoteEligible() const
{
	return EmoteGameplayEligible() && SupportsEmotes();
}

bool FTBCharacterEmotes::CanRequestEmote() const
{
	if (!Owner.IsLocallyControlled() || !EmoteEligible()) return false;
	const auto* State = TB::GS(Owner.GetWorld());
	return (Owner.HasAuthority() || (Owner.Emote.Player == Owner.TBPS() && Owner.Emote.Round == State->HidePreparation.Round &&
	      Owner.Emote.Possession != 0 && Owner.Emote.Possession == Owner.HumanLook.Possession && !bEmoteRejected));
}

bool FTBCharacterEmotes::SupportsEmoteKind(ETBEmoteKind Kind) const
{
	const auto* Player = Owner.TBPS();
	const auto* State = TB::GS(Owner.GetWorld());
	const bool HumanAppearance = Player && (Player->Team == ETBTeam::Human ||
	    (Player->Team == ETBTeam::None && State && State->Phase == ETBPhase::Lobby));
	return EmoteDuration(Kind) > 0 &&
	    (Kind != ETBEmoteKind::HairDisappear || HumanAppearance);
}

bool FTBCharacterEmotes::TryEmote(ETBEmoteKind Kind)
{
	if (!Owner.HasAuthority() || !SupportsEmoteKind(Kind)) return false;
	UpdateEmote(); // Cancellation always precedes a new request in the same frame.
	const auto* State = TB::GS(Owner.GetWorld());
	const double Duration = EmoteDuration(Kind);
	if (!EmoteEligible() || LastEmoteCancelFrame == GFrameCounter ||
	    (Owner.Emote.bActive && Owner.Emote.Kind == Kind)) return false;
	Owner.Emote.bActive = true; Owner.Emote.Kind = Kind;
	if (++Owner.Emote.Revision == 0) ++Owner.Emote.Revision;
	Owner.Emote.Player = Owner.TBPS(); Owner.Emote.Team = Owner.TBPS()->Team; Owner.Emote.Round = State->HidePreparation.Round;
	Owner.Emote.Phase = State->Phase;
	Owner.Emote.Possession = Owner.HumanLookPossession; Owner.Emote.Visual = EmoteVisualIndex();
	Owner.Emote.StartsAt = State->GetServerWorldTimeSeconds(); Owner.Emote.EndsAt = Owner.Emote.StartsAt + Duration;
	Owner.Emote.NextAllowedAt = 0; // Different gestures can replace this one; expiry has no recovery delay.
	Owner.ForceNetUpdate(); return true;
}

void FTBCharacterEmotes::CancelEmote(bool bInterrupted)
{
	if (!Owner.HasAuthority() || !Owner.Emote.bActive) return;
	Owner.Emote.bActive = false; Owner.Emote.Kind = ETBEmoteKind::None;
	if (++Owner.Emote.Revision == 0) ++Owner.Emote.Revision;
	if (bInterrupted) LastEmoteCancelFrame = GFrameCounter;
	Owner.ForceNetUpdate();
}

void FTBCharacterEmotes::UpdateEmote()
{
	if (!Owner.HasAuthority())
	{
		// GT safety observation is independent of visibility, animation evaluation and bPauseAnims.
		FTBEmoteSample Ignored;
		GetEmoteSample(Ignored);
		return;
	}
	const auto* State = TB::GS(Owner.GetWorld());
	const uint32 Round = State ? State->HidePreparation.Round : 0;
	const ETBTeam Team = Owner.TBPS() ? Owner.TBPS()->Team : ETBTeam::None;
	const ETBPhase Phase = State ? State->Phase : ETBPhase::Lobby;
	const bool Changed = Owner.Emote.Player != Owner.TBPS() || Owner.Emote.Team != Team || Owner.Emote.Round != Round ||
	    Owner.Emote.Phase != Phase || Owner.Emote.Possession != Owner.HumanLookPossession || Owner.Emote.Visual != EmoteVisualIndex();
	if (Owner.Emote.bActive)
	{
		if (Changed || !EmoteEligible() || !State) CancelEmote();
		else if (State->GetServerWorldTimeSeconds() >= Owner.Emote.EndsAt) CancelEmote(false);
	}
	if (Changed)
	{
		if (++Owner.Emote.Revision == 0) ++Owner.Emote.Revision;
		Owner.Emote.Player = Owner.TBPS(); Owner.Emote.Team = Team; Owner.Emote.Round = Round; Owner.Emote.Possession = Owner.HumanLookPossession;
		Owner.Emote.Phase = Phase;
		Owner.Emote.Visual = EmoteVisualIndex(); Owner.Emote.NextAllowedAt = 0;
		Owner.ForceNetUpdate();
	}
}

void FTBCharacterEmotes::OnRep_Emote()
{
	bEmoteRejected = Owner.Emote.Revision == 0 || (Owner.Emote.Revision != ObservedEmoteRevision && !NewerEmoteRevision(Owner.Emote.Revision, ObservedEmoteRevision));
	if (!bEmoteRejected) ObservedEmoteRevision = Owner.Emote.Revision;
	if (!Owner.Emote.bActive && NewerEmoteRevision(Owner.Emote.Revision, BlockedEmoteRevision)) BlockedEmoteRevision = Owner.Emote.Revision;
}

bool FTBCharacterEmotes::GetEmoteSample(FTBEmoteSample& Out) const
{
	Out = FTBEmoteSample();
	if (!Owner.Emote.bActive || !SupportsEmoteKind(Owner.Emote.Kind)) return false;
	const auto* State = TB::GS(Owner.GetWorld());
	const double Now = State ? State->GetServerWorldTimeSeconds() : 0;
	if (bEmoteRejected || (!Owner.HasAuthority() && Owner.Emote.Revision != ObservedEmoteRevision) || !NewerEmoteRevision(Owner.Emote.Revision, BlockedEmoteRevision)) return false;
	const bool Ready = State && IsValid(Owner.TBPS()) && State->PlayerArray.Contains(Owner.TBPS()) && IsValid(Owner.Emote.Player) && Owner.Emote.Player == Owner.TBPS() &&
	    Owner.Emote.Team == Owner.TBPS()->Team && Owner.Emote.Round == State->HidePreparation.Round &&
	    Owner.Emote.Possession != 0 && (Owner.HasAuthority() ? Owner.Emote.Possession == Owner.HumanLookPossession : Owner.Emote.Possession == Owner.HumanLook.Possession) &&
	    Owner.Emote.Phase == State->Phase && !State->IsPreparing() &&
	    (State->Phase == ETBPhase::Playing || ((State->Phase == ETBPhase::Lobby || Owner.IsCelebrating()) && !State->bTravelPending));
	if (!Ready)
	{
		// Actor/PS/round properties may arrive in either order. Wait before first presentation,
		// but an already presented revision must never return after a local interruption.
		if (PresentedEmoteRevision == Owner.Emote.Revision) BlockedEmoteRevision = Owner.Emote.Revision;
		return false;
	}
	if (!FMath::IsFinite(Now) || !FMath::IsFinite(Owner.Emote.StartsAt) || !FMath::IsFinite(Owner.Emote.EndsAt) ||
	    Owner.Emote.EndsAt <= Owner.Emote.StartsAt || EmoteDuration(Owner.Emote.Kind) <= 0 || Now >= Owner.Emote.EndsAt)
	{
		if (NewerEmoteRevision(Owner.Emote.Revision, BlockedEmoteRevision)) BlockedEmoteRevision = Owner.Emote.Revision;
		return false;
	}
	if (Now < Owner.Emote.StartsAt) return false; // Clock smoothing is not a cancellation.
	if (!EmoteGameplayEligible())
	{
		// Movement/role replication may trail the first emote payload. Once presented,
		// a local interruption remains final even if eligibility later recovers.
		if (PresentedEmoteRevision == Owner.Emote.Revision) BlockedEmoteRevision = Owner.Emote.Revision;
		return false;
	}
	if (Owner.Emote.Visual != EmoteVisualIndex() || !SupportsEmotes())
	{
		// A first relevance snapshot can precede child-actor/mesh creation. Do not poison it.
		if (PresentedEmoteRevision == Owner.Emote.Revision) BlockedEmoteRevision = Owner.Emote.Revision;
		return false;
	}
	PresentedEmoteRevision = Owner.Emote.Revision;
	Out.Kind = Owner.Emote.Kind; Out.Progress = float((Now - Owner.Emote.StartsAt) / (Owner.Emote.EndsAt - Owner.Emote.StartsAt));
	Out.Weight = FMath::SmoothStep(0.f, .15f, Out.Progress) * (1.f - FMath::SmoothStep(.85f, 1.f, Out.Progress));
	return true;
}

void FTBCharacterEmotes::RestoreEmoteHair()
{
	for (const auto& Entry : EmoteHairVisibility)
		if (auto* Hair = Entry.Key.Get())
		{
			Hair->SetHiddenInGame(Entry.Value.bHiddenInGame);
			Hair->SetCastHiddenShadow(Entry.Value.bCastHiddenShadow);
		}
	EmoteHairVisibility.Reset();
}

void FTBCharacterEmotes::UpdateHairEmote()
{
	FTBEmoteSample Sample;
	auto* Assembly = Owner.HumanVisual->GetChildActor();
	if (!Assembly || !Owner.TBPS() || Owner.TBPS()->Team == ETBTeam::Toy ||
	    !GetEmoteSample(Sample) || Sample.Kind != ETBEmoteKind::HairDisappear)
	{
		RestoreEmoteHair();
		return;
	}
	// Hide only scalp hair, preserving eyebrows, lashes and the original visibility.
	// Use the replicated emote clock so every viewer restores it on expiry/cancellation.
	for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Assembly))
		if (Part->GetFName() == TEXT("Hair"))
		{
			if (!EmoteHairVisibility.Contains(Part))
				EmoteHairVisibility.Add(Part, FEmoteHairState{bool(Part->bHiddenInGame), bool(Part->bCastHiddenShadow)});
			Part->SetCastHiddenShadow(false);
			Part->SetHiddenInGame(true);
		}
}
