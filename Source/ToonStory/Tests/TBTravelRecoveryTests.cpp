// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Core/TBLobbySettings.h"
#include "UI/TBUIText.h"
#include "Core/TBSession.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ScopeExit.h"

namespace
{
UWorld* RecoveryWorld()
{
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) return Context.World();
	return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBTravelRecovery, "ToonStory.Review.TravelRecovery",
                                EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBTravelRecovery::RunTest(const FString&)
{
	auto* World = RecoveryWorld();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* State = World->GetGameState<ATBGameState>();
	auto* PC = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Pending = World->GetGameInstance()->GetSubsystem<UTBLobbySettings>();
	auto* Session = World->GetGameInstance()->GetSubsystem<UTBSession>();
	if (!Mode || !State || !PC || !Session) return false;
	const auto Rules = State->Settings;
	const auto Phase = State->Phase;
	const int32 Selection = State->SelectedStage;
	const auto StageName = State->StageName;
	ON_SCOPE_EXIT
	{
		TBLobbySettings::CancelTravel(World);
		Pending->bStageSelected = false;
		Pending->SelectedStage = Selection;
		State->SelectedStage = Selection;
		State->StageName = StageName;
		State->Settings = Rules;
		State->Phase = Phase;
	};
	State->Phase = ETBPhase::Lobby;
	Pending->bStageSelected = false;
	TestFalse(TEXT("Direct arena startup remains available for rule tests"), TBLobbySettings::ShouldTravelToStage(World));
	TBLobbySettings::SelectStage(PC, TBLobbySettings::RandomStageId);
	TestEqual(TEXT("Random remains unresolved while editing the lobby"), Pending->ResolvedStage, INDEX_NONE);
	TestEqual(TEXT("Random uses the smaller collectible limit"), TBLobbySettings::AvailableItems(World), 8);
	TBLobbySettings::ResolveStageForStart(World);
	const int32 DrawnStage = Pending->ResolvedStage;
	TestTrue(TEXT("Random draws only a retained playable stage"),
	    TBLobbySettings::IsPlayableStageId(DrawnStage));
	for (int32 Repeat = 0; Repeat < 32; ++Repeat) TBLobbySettings::ResolveStageForStart(World);
	TestEqual(TEXT("Repeated start resolution cannot redraw this round"), Pending->ResolvedStage, DrawnStage);
	TestEqual(TEXT("Drawing a stage preserves the Random preference"), State->SelectedStage, TBLobbySettings::RandomStageId);
	Pending->PendingMap = TBLobbySettings::StagePath(DrawnStage);
	State->bTravelPending = true;
	TBLobbySettings::SelectStage(PC, TBLobbySettings::DemoStageId);
	TestEqual(TEXT("In-flight selection cannot change the draw"), Pending->ResolvedStage, DrawnStage);
	TestEqual(TEXT("In-flight selection cannot change Random"), State->SelectedStage, TBLobbySettings::RandomStageId);
	TBLobbySettings::CancelTravel(World);
	TestEqual(TEXT("Cancellation releases the random destination"), Pending->ResolvedStage, INDEX_NONE);
	TestEqual(TEXT("Cancellation preserves Random for retry"), State->SelectedStage, TBLobbySettings::RandomStageId);
	TestEqual(TEXT("Cancellation restores the Random label"), State->StageName, TBText::String(TEXT("Stage.Random")));
	State->Phase = ETBPhase::Playing;
	TestFalse(TEXT("An unresolved random destination cannot silently travel to Demo outside the lobby"), TBLobbySettings::TryTravel(Mode, true).IsEmpty());
	TestTrue(TEXT("Refusing unresolved random leaves travel empty"), Pending->PendingMap.IsEmpty());
	State->Phase = ETBPhase::Lobby;
	TBLobbySettings::SelectStage(PC, TBLobbySettings::HouseStageId);
	TestTrue(TEXT("Explicit stage selection from Arena schedules selected stage at start"), TBLobbySettings::ShouldTravelToStage(World));
	TestEqual(TEXT("House item limit is used before travel"), TBLobbySettings::AvailableItems(World), 8);
	Pending->bStartOnArrival = true;
	Pending->PendingMap = TEXT("/Game/Maps/Loading");
	Pending->ArrivalDeadline = 0;
	State->bTravelPending = true;
	TBLobbySettings::TickArrival(Mode);
	TestEqual(TEXT("Loading does not consume arrival timeout"), Pending->ArrivalDeadline, 0.0);
	Pending->PendingMap.Reset();
	Pending->ExpectedPlayers = State->PlayerArray.Num() + 1;
	TBLobbySettings::TickArrival(Mode);
	TestTrue(TEXT("Arrival receives a fresh sixty seconds"), Pending->ArrivalDeadline > FPlatformTime::Seconds() + 59);
	GEngine->BroadcastTravelFailure(World, ETravelFailure::LoadMapFailure, TEXT("Review test missing stage"));
	TestFalse(TEXT("Host failure preserves session instead of closing"), Session->IsBusy());
	TestFalse(TEXT("Host failure unlocks lobby"), State->bTravelPending);
	TestFalse(TEXT("Host failure clears arrival start"), Pending->bStartOnArrival);
	TestTrue(TEXT("Host failure preserves the original reason"), Session->Status.Contains(TEXT("Review test missing stage")));
	const TWeakObjectPtr<UWorld> OriginalWorld(World);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, OriginalWorld]()
	{
		auto* Current = RecoveryWorld();
		TestTrue(TEXT("Host survives the frame after engine travel failure"), OriginalWorld.IsValid() && Current == OriginalWorld.Get());
		if (Current) TestTrue(TEXT("Host failure clears engine scheduled disconnect"),
		                     GEngine->GetWorldContextFromWorldChecked(Current).TravelURL.IsEmpty());
		return true;
	}));
	TestTrue(TEXT("Host remains in same world with its pawn"), World == PC->GetWorld() && PC->GetPawn());
	auto* Other = UGameplayStatics::CreatePlayer(World, -1, true);
	if (!TestNotNull(TEXT("Second player"), Other)) return false;
	Pending->bStartOnArrival = true;
	State->bTravelPending = true;
	UGameplayStatics::RemovePlayer(Other, true);
	TestTrue(TEXT("Disconnect during loading cancels arrival without waiting for timeout"), Pending->bArrivalCancelled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBLobbyReturnRetry, "ToonStory.Review.LobbyReturnRetry",
                                EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBLobbyReturnRetry::RunTest(const FString&)
{
	auto* World = RecoveryWorld();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* State = World->GetGameState<ATBGameState>();
	auto* Host = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Pending = World->GetGameInstance()->GetSubsystem<UTBLobbySettings>();
	if (!Mode || !State || !Host || !Pending || State->Phase != ETBPhase::Lobby) return false;
	TGuardValue<bool> Dedicated(Pending->bDedicatedLobby, true);
	TGuardValue<FString> BlockTravel(Pending->PendingMap, FString(TEXT("/Game/Maps/Loading")));
	State->Phase = ETBPhase::Results;
	for (int32 Attempt = 1; Attempt <= 3; ++Attempt)
	{
		State->EndTime = UE_DOUBLE_SMALL_NUMBER; // Expire the next scheduled attempt.
		Mode->Tick(0);
		TestFalse(TEXT("A refused return supplies a reason"), State->LobbyReturnError.IsEmpty());
		if (Attempt < 3)
		{
			const double Deadline = State->EndTime;
			TestTrue(TEXT("Retry is scheduled five seconds later"),
			    FMath::IsNearlyEqual(Deadline - State->GetServerWorldTimeSeconds(), 5., .01));
			Mode->Tick(0);
			TestEqual(TEXT("Tick before the deadline does not retry"), State->EndTime, Deadline);
		}
	}
	TestTrue(TEXT("Third failure stops automatic retries"), State->IsLobbyReturnStopped());
	Pending->PendingMap.Reset();
	Pending->bDedicatedLobby = false; // Exercise the same-world lobby recovery path.
	Mode->Tick(0);
	TestEqual(TEXT("Clearing the obstacle does not start a fourth attempt"), State->Phase, ETBPhase::Results);
	Mode->ReturnToLobby(nullptr);
	TestTrue(TEXT("Only the host may restart the return"), State->IsLobbyReturnStopped());
	Mode->ReturnToLobby(Host);
	TestEqual(TEXT("Host can recover after the retry limit"), State->Phase, ETBPhase::Lobby);
	TestTrue(TEXT("Successful recovery clears the failure message"), State->LobbyReturnError.IsEmpty());
	return !HasAnyErrors();
}
#endif
