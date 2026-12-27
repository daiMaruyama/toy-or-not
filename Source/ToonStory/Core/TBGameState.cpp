// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBGameState.h"
#include "Core/TBPlayerState.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "Audio/TBAudioEvents.h"
#include "Core/TBLobbySettings.h"
#include "Data/TBPresentationData.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Engine/Level.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "GamePlay/TBBox.h"
#include "GamePlay/TBPushableProps.h"
#include "GamePlay/TBRoomLighting.h"
#include "Net/UnrealNetwork.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"

ATBGameState::ATBGameState()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ATBGameState::RefreshSuccessor()
{
	if (!HasAuthority() || GetNetMode() != NM_ListenServer) return;
	TArray<const APlayerState*> Players;
	for (APlayerState* Player : PlayerArray)
	{
		if (!IsValid(Player) || Player->IsABot()) continue;
		const auto* PC = Cast<APlayerController>(Player->GetOwner());
		if (!IsValid(PC) || PC->IsLocalController()) continue;
		Players.Add(Player);
	}
	Players.Sort([](const APlayerState& A, const APlayerState& B) { return A.GetPlayerId() < B.GetPlayerId(); });
	TArray<FTBHostCandidate> Next;
	bool bChanged = Players.Num() != HostCandidates.Num();
	for (const auto* Player : Players)
	{
		const int32 Index = Next.Num();
		auto& Entry = Next.AddDefaulted_GetRef();
		Entry.PlayerId = Player->GetPlayerId();
		if (Player->GetUniqueId().IsValid()) Entry.SteamId = Player->GetUniqueId().ToString();
		bChanged = bChanged || HostCandidates[Index].PlayerId != Entry.PlayerId || HostCandidates[Index].SteamId != Entry.SteamId;
	}
	if (!bChanged) return;
	// 前回の辞退通知を、新しい参加者構成に持ち込まない。
	for (auto& Entry : Next) Entry.Withdrawal = FGuid::NewGuid();
	HostCandidates = MoveTemp(Next);
	MigrationTicket = HostCandidates.IsEmpty() ? FGuid() : FGuid::NewGuid();
	ForceNetUpdate();
}

void ATBGameState::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (auto It = PropPeakHeights.CreateIterator(); It; ++It)
	{
		UPrimitiveComponent* Part = It.Key().Get();
		if (!Part) It.RemoveCurrent();
		else if (Part->IsAnyRigidBodyAwake())
			It.Value() = FMath::Max(It.Value(), Part->GetCenterOfMass().Z);
	}
	if (PropPeakHeights.IsEmpty()) SetActorTickEnabled(false);
}

void ATBGameState::OnPropHit(UPrimitiveComponent* Part, AActor* Other, UPrimitiveComponent* OtherPart,
                             FVector Impulse, const FHitResult& Hit)
{
	// Only a surface supporting this prop ends the fall. Brushing a wall preserves its apex.
	if (Hit.ImpactNormal.Z < 0.45) return;
	double* Peak = PropPeakHeights.Find(Part);
	if (!Peak) return;
	const double Height = Part->GetCenterOfMass().Z;
	const double Fall = *Peak - Height;
	*Peak = Height;
	if (const auto Sound = UTBAudioEvents::PropDropSound(Fall, UTBAudioEvents::IsGlassProp(Cast<UStaticMeshComponent>(Part))))
		UTBAudioEvents::Emit(this, *Sound, nullptr, Hit.ImpactPoint);
}

void ATBGameState::BeginPlay()
{
	Super::BeginPlay();
	ReadResultMarks();
	for (ULevel* Level : GetWorld()->GetLevels()) ConfigureStageActors(Level, GetWorld());
	FWorldDelegates::LevelAddedToWorld.AddUObject(this, &ATBGameState::ConfigureStageActors);
}

void ATBGameState::EndPlay(const EEndPlayReason::Type EndReason)
{
	FWorldDelegates::LevelAddedToWorld.RemoveAll(this);
	Super::EndPlay(EndReason);
}

void ATBGameState::ConfigureStageActors(ULevel* Level, UWorld* World)
{
	if (!Level || World != GetWorld()) return;
	if (World->GetNetMode() != NM_DedicatedServer) ATBRoomLighting::ApplyStageLightRanges(*Level);
	const auto PropSelection = TBPushableProps::SelectionForLevel(*Level);
	for (AActor* Actor : Level->Actors)
	{
		auto* Prop = Cast<AStaticMeshActor>(Actor);
		if (!Prop) continue;
		const bool bInitialized = TBPushableProps::TryEnable(*Prop, PropSelection);
		auto* Part = Prop->GetStaticMeshComponent();
		if (!Part || !Part->ComponentHasTag(TEXT("TBPushable"))) continue;
		// World geometry still supports the prop. A character cannot use it as a moving floor.
		if (!bInitialized) TBPushableProps::ConfigureCharacterCollision(*Part);
		if (HasAuthority() && Part->IsSimulatingPhysics() && !PropPeakHeights.Contains(Part))
		{
			Prop->SetReplicates(true);
			Prop->SetReplicateMovement(true);
			PropPeakHeights.Add(Part, Part->GetCenterOfMass().Z);
			Part->SetNotifyRigidBodyCollision(true);
			Part->OnComponentHit.AddUniqueDynamic(this, &ATBGameState::OnPropHit);
			SetActorTickEnabled(true);
		}
		// Collision filters and hit notifications above can recreate/wake the body.
		// Apply sleep after all setup. A received awake snapshot must keep its queued
		// physics target; a received sleeping snapshot stays asleep even if filters woke it.
		const auto& RepMovement = Prop->GetReplicatedMovement();
		const bool bReceivedSnapshot = GetNetMode() == NM_Client && RepMovement.bRepPhysics;
		if (bInitialized && (bReceivedSnapshot ? RepMovement.bSimulatedPhysicSleep :
			(Part->GetPhysicsLinearVelocity().IsNearlyZero() && Part->GetPhysicsAngularVelocityInRadians().IsNearlyZero())))
			Part->PutRigidBodyToSleep();
	}
}

void ATBGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ATBGameState, Settings);
	DOREPLIFETIME(ATBGameState, HostCandidates);
	DOREPLIFETIME(ATBGameState, MigrationTicket);
	DOREPLIFETIME(ATBGameState, StageName);
	DOREPLIFETIME(ATBGameState, SelectedStage);
	DOREPLIFETIME(ATBGameState, bTravelPending);
	DOREPLIFETIME(ATBGameState, PlayerLimit);
	DOREPLIFETIME(ATBGameState, Phase);
	DOREPLIFETIME(ATBGameState, Winner);
	DOREPLIFETIME(ATBGameState, Reason);
	DOREPLIFETIME(ATBGameState, EndTime);
	DOREPLIFETIME(ATBGameState, LobbyReturnError);
	DOREPLIFETIME(ATBGameState, Collected);
	DOREPLIFETIME(ATBGameState, bEscapePhase);
	DOREPLIFETIME(ATBGameState, Ignition);
	DOREPLIFETIME(ATBGameState, bVehicleEscapeResult);
	DOREPLIFETIME(ATBGameState, EscapedPlayers);
	DOREPLIFETIME(ATBGameState, ResultStyle);
	DOREPLIFETIME(ATBGameState, ResultStartTime);
	DOREPLIFETIME(ATBGameState, ResultShot);
	DOREPLIFETIME(ATBGameState, ResultGarden);
	DOREPLIFETIME(ATBGameState, BoxedCount);
	DOREPLIFETIME(ATBGameState, Box);
	DOREPLIFETIME(ATBGameState, HidePreparation);
}

float ATBGameState::HideProgress() const
{
	const double Duration = HidePreparation.EndsAt - HidePreparation.StartsAt;
	return HidePreparation.bValid && Duration > 0
	    ? FMath::Clamp((GetServerWorldTimeSeconds() - HidePreparation.StartsAt) / Duration, 0.0, 1.0) : 0.f;
}

bool ATBGameState::EscapedInVehicle(const APlayerState* Player) const
{
	return Player && EscapedPlayers.Contains(Player);
}

bool ATBGameState::DidPlayerWin(const ATBPlayerState* Player) const
{
	return Phase == ETBPhase::Results && Player &&
	    ((Player->Team == ETBTeam::Human && Winner == ETBWinner::Humans) ||
	     (Player->Team == ETBTeam::Toy && Winner == ETBWinner::Toys &&
	      (!bVehicleEscapeResult || EscapedInVehicle(Player))));
}

double ATBGameState::ResultElapsed() const
{
	return Phase == ETBPhase::Results ? FMath::Max(0.0, GetServerWorldTimeSeconds() - ResultStartTime) : 0.0;
}

float ATBGameState::BookSeconds()
{
	return TB::PresentationData().BookTiming.Duration();
}

bool ATBGameState::IsResultRevealed() const
{
	if (ResultStyle == ETBResultStyle::MomArrival) return Phase == ETBPhase::Results && ResultElapsed() >= TB::MomShot::FreeTimeStart;
	if (ResultStyle == ETBResultStyle::TidyRoom) return Phase == ETBPhase::Results && ResultElapsed() >= TidyRoomSeconds;
	if (ResultStyle == ETBResultStyle::PictureBook) return Phase == ETBPhase::Results && ResultElapsed() >= BookSeconds();
	return Phase == ETBPhase::Results &&
	    (ResultStyle == ETBResultStyle::None || ResultElapsed() >= (ResultStyle == ETBResultStyle::GardenDrive ?
	        ATBGardenDrive::FreeTime : TB::PresentationData().Result.CoverSeconds));
}

bool ATBGameState::IsPreparing() const
{
	return Phase == ETBPhase::Playing && (!HidePreparation.bValid || HidePreparation.bHiding);
}

float ATBGameState::HideRemaining() const
{
	return IsPreparing() && HidePreparation.bValid
	    ? FMath::Max(0., HidePreparation.EndsAt - GetServerWorldTimeSeconds()) : 0.f;
}

void ATBGameState::OnRep_TravelPending()
{
	// The destination stage also replicates pending while waiting for the players to arrive.
	if (bTravelPending && (TBLobbySettings::IsLobby(GetWorld()) || Phase == ETBPhase::Results || Phase == ETBPhase::Aborted))
		UTBLoadingScreenSubsystem::BeginReplicatedDeparture(GetWorld());
}

void ATBGameState::OnRep_Ignition()
{
	IgnitionReceivedAt = Ignition.StartsAt >= 0 ? GetWorld()->GetTimeSeconds() : -1.;
}

double ATBGameState::IgnitionElapsed() const
{
	// A smoothed server clock may still be behind the reliable evidence that ignition started.
	const double SinceReceipt = IgnitionReceivedAt >= 0 ? GetWorld()->GetTimeSeconds() - IgnitionReceivedAt : 0.;
	return FMath::Clamp(FMath::Max(GetServerWorldTimeSeconds() - Ignition.StartsAt, SinceReceipt), 0., FTBEscapeIgnition::Duration);
}

float ATBGameState::Remaining() const
{
	if (IsPreparing()) return Settings.Duration;
	const double Now = IsIgniting() ? Ignition.StartsAt : GetServerWorldTimeSeconds();
	return Phase == ETBPhase::Playing ? FMath::Max(0., EndTime - Now) : 0.f;
}
