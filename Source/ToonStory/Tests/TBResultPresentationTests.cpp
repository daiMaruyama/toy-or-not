#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/TBTestMatch.h"
#include "Character/TBCharacter.h"
#include "Character/TBToyCharacter.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Data/TBPresentationData.h"
#include "GamePlay/Items/TBEscapeExit.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/TBBoxLid.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/ScopeExit.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"

// 決着からリザルトの画面まで。車で脱出したら車の演出と並べ直し、人間の勝ちはふた。演出がないときは直接リザルトへ。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBResultPresentationTest, "ToonStory.Results.Presentation",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBResultPresentationTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* State = World->GetGameState<ATBGameState>();
	auto* PC = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Toy = PC ? PC->GetPawn<ATBCharacter>() : nullptr;
	if (!TestNotNull(TEXT("Mode"), Mode) || !TestNotNull(TEXT("State"), State) || !TestNotNull(TEXT("Toy"), Toy) || !Toy->TBPS())
		return false;
	TBTest::FPlayingScope Playing(*State, World->GetTimeSeconds() + 600);
	auto* Info = Toy->TBPS();
	const auto OldTeam = Info->Team;
	const auto OldToyState = Info->ToyState;
	const auto OldTransform = Toy->GetActorTransform();
	const auto OldPhase = ETBPhase::Lobby;
	const auto OldWinner = State->Winner;
	const auto OldReason = State->Reason;
	const auto& Feel = TB::PresentationData().Result;
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Exit = World->SpawnActor<ATBEscapeExit>(FVector(0, 0, 30000), FRotator::ZeroRotator, Spawn);
	auto* Vehicle = World->SpawnActor<ATBEscapeVehicle>(FVector(0, 0, 29920), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Exit"), Exit) || !TestNotNull(TEXT("Vehicle"), Vehicle)) return false;
	ON_SCOPE_EXIT
	{
		Vehicle->ResetRound();
		Vehicle->Destroy();
		Exit->Destroy();
		Mode->ClearResultPresentation();
		State->bEscapePhase = false;
		State->bVehicleEscapeResult = false;
		State->EscapedPlayers.Reset();
		State->Winner = OldWinner;
		State->Reason = OldReason;
		State->Phase = OldPhase;
		PC->UpdateResultView();
		PC->SetViewTarget(Toy);
		Info->Team = OldTeam;
		Info->ToyState = OldToyState;
		Toy->ApplyState();
		Toy->SetActorTransform(OldTransform);
	};
	// 保存済みの門と同じ縮小を行い、外観だけでなく演出の高さも底面へ揃うことを確認する。
	Exit->ExitArea->SetBoxExtent(FVector(20, 60, 75));
	Exit->OnConstruction(Exit->GetActorTransform());
	const double GateFloor = Exit->GetActorLocation().Z - 75.;
	TestTrue(TEXT("Resized gate lineup stands on its floor"),
	         FMath::IsNearlyEqual(Exit->LineupSpot(0, 1).GetLocation().Z, GateFloor, .01));
	TestTrue(TEXT("Resized gate parking stays on its floor"),
	         FMath::IsNearlyEqual(Exit->ParkSpot().GetLocation().Z, GateFloor, .01));
	TestTrue(TEXT("Resized gate camera keeps its height above the floor"),
	         FMath::IsNearlyEqual(Exit->ResultCamera->GetComponentLocation().Z, GateFloor + 35., .01));
	const FTransform DefaultCamera = Exit->ResultCamera->GetRelativeTransform();
	const FTransform DefaultLineup = Exit->Lineup->GetRelativeTransform();
	Exit->ResultCamera->AddLocalOffset(FVector(10, -20, 12));
	Exit->ResultCamera->AddLocalRotation(FRotator(5, 10, 0));
	Exit->Lineup->AddLocalOffset(FVector(15, 25, 7));
	Exit->Lineup->AddLocalRotation(FRotator(0, 20, 0));
	const FTransform CustomCamera = Exit->ResultCamera->GetRelativeTransform();
	const FTransform CustomLineup = Exit->Lineup->GetRelativeTransform();
	const FVector CameraBeforeResize = Exit->ResultCamera->GetComponentLocation();
	const FVector LineupBeforeResize = Exit->LineupSpot(0, 1).GetLocation();
	Exit->ExitArea->SetBoxExtent(FVector(20, 60, 60));
	Exit->OnConstruction(Exit->GetActorTransform());
	Exit->OnConstruction(Exit->GetActorTransform());
	TestTrue(TEXT("Repeated construction preserves customized camera and lineup transforms"),
	         Exit->ResultCamera->GetRelativeTransform().Equals(CustomCamera) && Exit->Lineup->GetRelativeTransform().Equals(CustomLineup));
	TestTrue(TEXT("Changing gate height moves the customized camera and lineup with its floor"),
	         Exit->ResultCamera->GetComponentLocation().Equals(CameraBeforeResize + FVector(0, 0, 15), .01) &&
	         Exit->LineupSpot(0, 1).GetLocation().Equals(LineupBeforeResize + FVector(0, 0, 15), .01));
	Exit->ResultCamera->SetRelativeTransform(DefaultCamera);
	Exit->Lineup->SetRelativeTransform(DefaultLineup);
	Exit->ExitArea->SetBoxExtent(FVector(20, 60, 75));
	Exit->OnConstruction(Exit->GetActorTransform());
	Info->Team = ETBTeam::Toy;
	Info->ToyState = ETBToyState::Free;
	Toy->ApplyState();
	Toy->SetActorLocation(FVector(300, 0, 30000));

	// 車で脱出：車が横切るカメラを送り、覆いきるまで乗ったまま。
	State->bEscapePhase = true;
	if (!TestTrue(TEXT("Toy boards"), Vehicle->Board(Toy))) return false;
	State->EscapedPlayers.Add(Info);
	State->bVehicleEscapeResult = true;
	Mode->Finish(ETBWinner::Toys, TEXT("test"));
	TestEqual(TEXT("Car style"), State->ResultStyle, ETBResultStyle::GardenDrive);
	TestTrue(TEXT("Shot is the exit camera"), State->ResultShot.GetLocation().Equals(Exit->ResultCamera->GetComponentLocation(), 1.f));
	TestTrue(TEXT("Result time grows by the presentation"),
	         FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, double(ATBGardenDrive::FreeTime + 10.f), .01));
	TestTrue(TEXT("Still in the car before the cover"), Toy->EscapeVehicle == Vehicle);
	TestFalse(TEXT("Result screen waits for the cover"), State->IsResultRevealed());

	if (!TestNotNull(TEXT("Garden set"), State->ResultGarden.Get())) return false;
	auto* Garden = State->ResultGarden.Get();
	const auto Start = Garden->RoadPose(ATBGardenDrive::GateCut);
	const auto Park = Garden->RoadPose(ATBGardenDrive::ParkTime);
	TestTrue(TEXT("Road bends through the garden"), !Start.GetRotation().Equals(Park.GetRotation(), .01));
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 2.;
	PC->UpdateResultView();
	const auto* Shot = Cast<ACameraActor>(PC->GetViewTarget());
	TestTrue(TEXT("Garden camera follows the road"), Shot && Shot->GetActorLocation().Equals(Garden->CameraPose(2.).GetLocation(), 1.));
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::ParkTime;
	Mode->PlaceResults();
	Mode->DismountGardenPassengers();
	TestNull(TEXT("Escaped toy leaves the car"), Toy->EscapeVehicle.Get());
	TestFalse(TEXT("Escaped toy is visible"), Toy->IsHidden());
	TestTrue(TEXT("Car is empty"), Vehicle->Passengers.IsEmpty());
	TestTrue(TEXT("Toy lands beside the parked vehicle"), FVector::Dist2D(Toy->GetActorLocation(), Park.GetLocation()) < 280.f);
	TestTrue(TEXT("Car stops at the road end"), FVector::Dist2D(Vehicle->GetActorLocation(), Park.GetLocation()) < 1.f);
	TestTrue(TEXT("Movement waits until the landing shot is finished"), Toy->IsMovementLocked());
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::FreeTime;
	TestTrue(TEXT("Result screen after the cover"), State->IsResultRevealed());
	PC->UpdateResultView();
	TestTrue(TEXT("Winner sees their own toy"), PC->GetViewTarget() == Toy);
	TestTrue(TEXT("Escaped toy celebrates"), Toy->IsCelebrating() && !Toy->IsMovementLocked());
	Info->Team = ETBTeam::Human;
	TestTrue(TEXT("Human can move and sees their own pawn during free time"), !Toy->IsMovementLocked() && !PC->IsSpectatingResults());
	Info->Team = ETBTeam::Toy;
	State->EscapedPlayers.Reset();
	TestTrue(TEXT("A toy that missed the car can celebrate without gaining an escape"), Toy->IsCelebrating() && !State->EscapedInVehicle(Info));


	// 車を使わずに勝ったら勝者をすぐ表示する。
	Playing.Hold(World->GetTimeSeconds() + 600);
	State->bVehicleEscapeResult = false;
	State->EscapedPlayers.Reset();
	Mode->Finish(ETBWinner::Toys, TEXT("test"));
	TestEqual(TEXT("Toy win without the car goes straight to results"), State->ResultStyle, ETBResultStyle::None);
	TestEqual(TEXT("Toy winner is retained"), State->Winner, ETBWinner::Toys);
	TestTrue(TEXT("Direct results show immediately"), State->IsResultRevealed());
	TestTrue(TEXT("Direct results have no unused transition time"), FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, 10., .01));
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - (Feel.DecisiveSeconds + .1f);
	PC->UpdateResultView();
	TestNull(TEXT("No shot camera for direct results"), Cast<ACameraActor>(PC->GetViewTarget()));

	// 人間の勝ちは、箱の部屋のふたがあればふた、無ければ直接リザルトへ。
	Playing.Hold(World->GetTimeSeconds() + 600);
	Mode->Finish(ETBWinner::Humans, TEXT("test"));
	FTransform LidShot;
	const auto* Lid = ATBBoxLid::Find(World);
	const bool bLid = Lid && Lid->ResultShot(LidShot);
	AddInfo(FString::Printf(TEXT("Box lid in this map: %d"), bLid));
	TestEqual(TEXT("Human win uses the lid when the box room exists"), State->ResultStyle, bLid ? ETBResultStyle::Lid : ETBResultStyle::None);

	Playing.Hold(State->GetServerWorldTimeSeconds() - 1.);
	Mode->CheckWin();
	TestEqual(TEXT("Expired clock chooses the book"), State->ResultStyle, ETBResultStyle::PictureBook);
	TestEqual(TEXT("The humans win at zero"), State->Winner, ETBWinner::Humans);
	TestTrue(TEXT("Closing the book adds five seconds before the ten-second celebration"),
	         FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, 15., .01));
	PC->UpdateResultView();
	TestFalse(TEXT("No result banner over the book"), PC->IsResultShown());
	TestTrue(TEXT("Toy is held for the last page"), Toy->IsMovementLocked());
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGameState::BookSeconds;
	PC->UpdateResultView();
	TestTrue(TEXT("Toy gets its own free time"), PC->IsResultShown() && !PC->IsSpectatingResults() && !Toy->IsMovementLocked());
	Info->Team = ETBTeam::Human;
	TestTrue(TEXT("Human also gets free time"), !Toy->IsMovementLocked() && !PC->IsSpectatingResults());

	// ロビーに戻ると演出は残らない。
	Mode->ClearResultPresentation();
	TestEqual(TEXT("Cleared style"), State->ResultStyle, ETBResultStyle::None);
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBPictureBookReview, "ToonStory.PictureBook.OnStage",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBPictureBookReview::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("PictureBookReview"))) return true;
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* State = World->GetGameState<ATBGameState>();
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* PC = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Pawn = PC ? PC->GetPawn<ATBCharacter>() : nullptr;
	if (!State || !Mode || !Pawn || !Pawn->TBPS()) return false;
	TBTest::BeginPlaying(*State);
	Pawn->TBPS()->Team = ETBTeam::Human;
	++State->HidePreparation.Round;
	PC->ClientPreparationRole(State->HidePreparation.Round, ETBTeam::Human);
	Pawn->ApplyState();
	PC->SetViewTarget(Pawn);
	State->EndTime = World->GetTimeSeconds() + 600.;
	const double Warmup = World->GetTimeSeconds() + 1.;
	const double ReadyDeadline = Warmup + 30.;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Warmup) return false;
		if (UTBLoadingScreenSubsystem::IsCovering(World->GetGameInstance()) && World->GetTimeSeconds() < ReadyDeadline) return false;
		TestFalse(TEXT("The stage is visible before the clock expires"), UTBLoadingScreenSubsystem::IsCovering(World->GetGameInstance()));
		State->EndTime = World->GetTimeSeconds() - 1.;
		Mode->CheckWin();
		TestEqual(TEXT("Clock ends this round"), State->ResultStyle, ETBResultStyle::PictureBook);
		return true;
	}));
	for (const auto& Mark : {TPair<float, FString>(1.25f, TEXT("spread")), {3.75f, TEXT("cover")}, {5.65f, TEXT("free")}})
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State, Mark]()
		{
			if (State->ResultElapsed() < Mark.Key) return false;
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("PictureBook") / (Mark.Value + TEXT(".png")), true, false);
			return true;
		}));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State]() { return State->ResultElapsed() >= 6.f; }));
	return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGardenStageTest, "ToonStory.GardenDrive.OnStage",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGardenStageTest::RunTest(const FString&)
{
	// Uses the placed car and gate, then lets this standalone match return to the lobby normally.
	if (!FParse::Param(FCommandLine::Get(), TEXT("GardenDriveReview")))
	{
		AddInfo(TEXT("Run with -GardenDriveReview in a fresh standalone stage to capture the drive and landing."));
		return true;
	}
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* State = World->GetGameState<ATBGameState>();
	auto* PC = World->GetFirstPlayerController();
	auto* Toy = PC ? PC->GetPawn<ATBCharacter>() : nullptr;
	TActorIterator<ATBEscapeVehicle> Cars(World);
	TActorIterator<ATBEscapeExit> Gates(World);
	if (!State || !Toy || !Toy->TBPS() || !Cars || !Gates) return false;
	auto* Car = *Cars;
	auto* Gate = *Gates;
	TBTest::BeginPlaying(*State);
	State->EndTime = World->GetTimeSeconds() + 600.;
	State->bEscapePhase = true;
	Toy->TBPS()->Team = ETBTeam::Toy;
	Toy->TBPS()->ToyState = ETBToyState::Free;
	Toy->ApplyState();
	if (auto* Model = Cast<ATBToyCharacter>(Toy))
	{
		Model->SelectedToyIndex = Model->ToyCatalogue.IndexOfByPredicate([](TSubclassOf<AActor> Class)
		{
			return TBToyPresentation::SupportsEmoteClass(Class.Get());
		});
		if (!TestTrue(TEXT("Review uses a toy that can emote"), Model->SelectedToyIndex != INDEX_NONE)) return false;
		Model->RefreshToyPresentation();
	}
	if (!TestTrue(TEXT("Driver boards"), Car->Board(Toy))) return false;
	Car->SetActorLocation(Gate->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
	Gate->ExitArea->UpdateOverlaps();
	Gate->Tick(.016f);
	if (!TestEqual(TEXT("The authored gate starts the garden drive"), State->ResultStyle, ETBResultStyle::GardenDrive)) return false;
	const double Started = World->GetTimeSeconds();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Started + 2.2) return false;
		TestTrue(TEXT("Passenger stays with the car during the outdoor shot"), Toy->EscapeVehicle == Car);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/road.png"), false, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Started + 3.9) return false;
		TestNull(TEXT("Passenger steps out on screen"), Toy->EscapeVehicle.Get());
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/landing.png"), false, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Started + 5.8) return false;
		TestTrue(TEXT("Player regains their pawn and movement"), PC->GetViewTarget() == Toy && !Toy->IsMovementLocked());
		TestTrue(TEXT("Garden has walkable ground"), Toy->GetCharacterMovement()->IsMovingOnGround());
		TestTrue(TEXT("Driver can start a wave during the ten-second window"), Toy->TryEmote(ETBEmoteKind::Wave));
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		if (World->GetTimeSeconds() < Started + 6.4) return false;
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/freetime.png"), true, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		return World->GetTimeSeconds() >= Started + 7.;
	}));
	return true;
}
#endif
