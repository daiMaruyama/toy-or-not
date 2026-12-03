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
#include "GamePlay/TBPickup.h"
#include "GamePlay/TBDummyToy.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundBase.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UI/TBHUD.h"
#include "GamePlay/TBBookCamera.h"
#include "GamePlay/TBEntranceCamera.h"
#include "Engine/Texture2D.h"
#include "Misc/Crc.h"
#include "Materials/MaterialInstanceDynamic.h"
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
	const FVector PlacedScale = Vehicle->GetActorScale3D();
	ON_SCOPE_EXIT
	{
		Vehicle->ResetRound();
		TestTrue(TEXT("Rematch restores the placed car scale"), Vehicle->GetActorScale3D().Equals(PlacedScale));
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
	TestTrue(TEXT("Garden camera follows the road when streamed"), Shot && Shot->GetActorLocation().Equals(Garden->IsStageVisible() ? Garden->CameraPose(2.).GetLocation() : State->ResultShot.GetLocation(), 1.));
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
	TestTrue(TEXT("Celebration retains the camera actor while the pawn is possessed"), PC->GetViewTarget() == Shot && PC->GetPawn() == Toy);
	TestTrue(TEXT("Framing stays fixed throughout free time"),
	    Garden->CameraPose(ATBGardenDrive::FreeTime).Equals(Garden->CameraPose(ATBGardenDrive::FreeTime + 8.f)));
	TestTrue(TEXT("Escaped toy celebrates"), Toy->IsCelebrating() && !Toy->IsMovementLocked());
	Info->Team = ETBTeam::Human;
	TestTrue(TEXT("Losing human can only watch the toys"), Toy->IsMovementLocked() && PC->IsSpectatingResults() && !Toy->TryEmote(ETBEmoteKind::Wave));
	Info->Team = ETBTeam::Toy;
	State->EscapedPlayers.Reset();
	TestTrue(TEXT("A toy with a missed-ride result also watches"), !Toy->IsCelebrating() && !State->EscapedInVehicle(Info));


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
	TestTrue(TEXT("Losing toy watches the human winners"), PC->IsResultShown() && PC->IsSpectatingResults() && Toy->IsMovementLocked() && !Toy->TryEmote(ETBEmoteKind::Wave));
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
	auto* Other = FParse::Param(FCommandLine::Get(), TEXT("PictureBookSplit")) ?
	    Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true)) : nullptr;
	if (FParse::Param(FCommandLine::Get(), TEXT("PictureBookSplit")) &&
	    (!Other || !Other->GetPawn<ATBCharacter>() || !Other->GetPawn<ATBCharacter>()->TBPS())) return false;
	TBTest::BeginPlaying(*State);
	Pawn->TBPS()->Team = ETBTeam::Human;
	++State->HidePreparation.Round;
	PC->ClientPreparationRole(State->HidePreparation.Round, ETBTeam::Human);
	Pawn->ApplyState();
	PC->SetViewTarget(Pawn);
	if (Other)
	{
		auto* Toy = Other->GetPawn<ATBCharacter>();
		Toy->TBPS()->Team = ETBTeam::Toy;
		Toy->TBPS()->ToyState = ETBToyState::Free;
		Other->ClientPreparationRole(State->HidePreparation.Round, ETBTeam::Toy);
		Toy->ApplyState();
		Other->SetViewTarget(Toy);
		Other->SetControlRotation(FRotator(-6.f, PC->GetControlRotation().Yaw + 100.f, 0.f));
	}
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
		if (Other)
		{
			const bool FailThisRound = FParse::Param(FCommandLine::Get(), TEXT("PictureBookFallback"));
			// A missing render target this round must not be retried. A failure from an older round must be.
			for (ATBController* Viewer : {PC, Other})
				if (auto* Hud = Cast<ATBHUD>(Viewer->GetHUD()))
					Hud->SelectBookPhoto(State->ResultStartTime - (FailThisRound ? 0. : 1.), nullptr, FIntRect(0, 0, 0, 0));
		}
		return true;
	}));
	if (Other)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			if (State->ResultElapsed() < .9f) return false;
			auto* First = Cast<ATBHUD>(PC->GetHUD());
			auto* Second = Cast<ATBHUD>(Other->GetHUD());
			if (!TestTrue(TEXT("Each local HUD has a printed page"), First && Second && First->BookPicture && Second->BookPicture && First->BookCamera.IsValid() && Second->BookCamera.IsValid() && First->BookCamera->PrintedPage() && Second->BookCamera->PrintedPage())) return true;
			if (FParse::Param(FCommandLine::Get(), TEXT("PictureBookFallback")))
			{
				TestTrue(TEXT("Both printed pages keep the same default photo after subsequent valid frames"),
				    First->DefaultBookPhoto && First->BookPicture == First->DefaultBookPhoto && Second->BookPicture == First->BookPicture &&
				    First->BookCamera->PrintedPage()->K2_GetTextureParameterValue(TEXT("PlayerView")) == First->DefaultBookPhoto &&
				    Second->BookCamera->PrintedPage()->K2_GetTextureParameterValue(TEXT("PlayerView")) == First->DefaultBookPhoto);
				return true;
			}
			TestTrue(TEXT("Both cameras can capture again in the next result"),
			    First->BookPicture != First->DefaultBookPhoto && Second->BookPicture != Second->DefaultBookPhoto);
			TestTrue(TEXT("Each player owns a different photograph"), First->BookPicture != Second->BookPicture);
			const auto PhotoHash = [](UTexture2D* Photo)
			{
				auto& Data = Photo->GetPlatformData()->Mips[0].BulkData;
				const void* Pixels = Data.LockReadOnly();
				const uint32 Hash = Pixels ? FCrc::MemCrc32(Pixels, Data.GetBulkDataSize()) : 0;
				Data.Unlock();
				return Hash;
			};
			TestNotEqual(TEXT("Opposing cameras print different pixels in the same match"),
			    PhotoHash(First->BookPicture), PhotoHash(Second->BookPicture));
			TestTrue(TEXT("Printing one player's photo cannot update the other book"), First->BookCamera->PrintedPage() != Second->BookCamera->PrintedPage());
			return true;
		}));
	}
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
	if (Other)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([State, Other]()
		{
			if (State->ResultElapsed() < 14.9f && State->Phase == ETBPhase::Results) return false;
			UGameplayStatics::RemovePlayer(Other, true);
			return true;
		}));
	}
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
	// Enter at wheel height, as a normally driven car would, rather than at the trigger's elevated pivot.
	FVector Entry = Gate->ExitArea->GetComponentLocation();
	const double WheelOffset = Car->GetActorLocation().Z - Car->Collision->Bounds.GetBox().Min.Z;
	FHitResult Ground;
	FCollisionQueryParams GroundQuery(SCENE_QUERY_STAT(GardenDriveReviewGround), false, Gate);
	GroundQuery.AddIgnoredActor(Car);
	GroundQuery.AddIgnoredActor(Toy);
	if (World->LineTraceSingleByChannel(Ground, Entry, Entry - FVector(0, 0, 500), ECC_Visibility, GroundQuery))
		Entry.Z = Ground.ImpactPoint.Z + WheelOffset + 1;
	Car->SetActorLocation(Entry, false, nullptr, ETeleportType::TeleportPhysics);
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
		const UStaticMesh* Model = Car->Mesh->GetStaticMesh();
		TestTrue(TEXT("Visible outdoor car length is 27.5 cm"), Model && FMath::IsNearlyEqual(
		    (Model->GetBoundingBox().GetSize() * Car->Mesh->GetComponentScale().GetAbs()).GetMax(), 27.5, .01));
		TestNull(TEXT("Passenger steps out on screen"), Toy->EscapeVehicle.Get());
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/landing.png"), false, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Started + 5.8) return false;
		TestTrue(TEXT("Player regains their pawn and movement"), PC->GetPawn() == Toy && Cast<ACameraActor>(PC->GetViewTarget()) && !Toy->IsMovementLocked());
		TestTrue(TEXT("Dedicated garden level is visible"), State->ResultGarden && State->ResultGarden->IsStageVisible());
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
	const auto Stand = MakeShared<FVector>();
	const auto Fixed = MakeShared<FTransform>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		if (World->GetTimeSeconds() < Started + 7.5) return false;
		*Stand = Toy->GetActorLocation();
		*Fixed = PC->GetViewTarget()->GetActorTransform();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (World->GetTimeSeconds() < Started + 8.5)
		{
			Toy->AddMovementInput(PC->GetViewTarget()->GetActorRightVector(), 1.f);
			return false;
		}
		TestTrue(TEXT("The dismounted toy walks across the deck"), FVector::Dist2D(*Stand, Toy->GetActorLocation()) > 10.f);
		TestTrue(TEXT("Walking does not move the camera"), Fixed->Equals(PC->GetViewTarget()->GetActorTransform(), .01f));
		return true;
	}));
	return true;
}
// Capture real local views at the entrance and exercise the same release as a network match.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBPeekHandoffReview, "ToonStory.Entrance.PeekHandoff",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBPeekHandoffReview::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("PeekReview"))) return true;
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* State = World->GetGameState<ATBGameState>();
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* First = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Second = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
	auto* Toy = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
	if (!First || !Second || !Toy || !Mode || !State) return false;
	auto* Viewport = World->GetGameViewport();
	const auto OldLayout = Viewport->SplitscreenInfo;
	for (auto& Layout : Viewport->SplitscreenInfo)
		if (Layout.PlayerData.Num() == 3)
			for (int32 Slot = 0; Slot < 3; ++Slot)
				Layout.PlayerData[Slot] = FPerPlayerSplitscreenData(1.f, 1.f/3.f, 0.f, Slot/3.f);
	Viewport->LayoutPlayers();
	auto Rules = State->Settings;
	Rules.Humans = 2; Rules.Toys = 1; Rules.NPCHumans = Rules.NPCToys = 0; Rules.RequiredItems = 1;
	Mode->SetRules(First, Rules);
	for (auto* PC : {First, Second, Toy})
	{
		auto* Info = PC->GetPlayerState<ATBPlayerState>(); if (!Info) return false;
		Info->Preference = PC == Toy ? ETBTeam::Toy : ETBTeam::Human; Info->bReady = true;
	}
	Mode->StartRound(First);
	if (!TestTrue(FString(TEXT("A normal authored entrance starts: ")) + State->Reason, State->IsPreparing())) return false;
	const auto At = State->HidePreparation.StartsAt;
	UE_LOG(LogTemp, Display, TEXT("FrontDoorReview begins"));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		if (State->GetServerWorldTimeSeconds() < At + 2.f) return false;
		TestTrue(TEXT("Humans share the approach"), First->IsShowingEntranceApproach() && Second->IsShowingEntranceApproach());
		TestFalse(TEXT("Toy never uses the human entrance shot"), Toy->IsShowingEntranceApproach());
		for (auto* Human : {First, Second})
		{
			const auto* Shot = Cast<ATBEntranceCamera>(Human->GetViewTarget());
			const auto* Bear = Shot ? Shot->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
			TestTrue(TEXT("A view-private live bear performs at each human door"), Bear && Bear->GetSkeletalMeshAsset() && Bear->bOnlyOwnerSee);
		}
		TestTrue(TEXT("Toy keeps its own camera"), Toy->GetViewTarget() == Toy->GetPawn());
		TestTrue(TEXT("Same pose for both humans at the peek"), First->GetViewTarget()->GetActorTransform().Equals(Second->GetViewTarget()->GetActorTransform(),.1));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("GardenDrive/peek-shared.png"),false,false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		const float Progress = State->HideProgress();
		if (Progress < .98f && State->IsPreparing())
		{
			if (Progress > .25f && Progress < .48f)
				Toy->GetPawn()->AddMovementInput(Toy->GetPawn()->GetActorRightVector(), .30f);
			return false;
		}
		for (auto* PC : {First, Second})
		{
			FMinimalViewInfo Own; PC->GetPawn()->CalcCamera(0.f,Own);
			TestTrue(TEXT("Handoff reaches that player's eye position"), FVector::Distance(PC->GetViewTarget()->GetActorLocation(),Own.Location)<8.);
		}
		TestTrue(TEXT("Participants finish in distinct views"), FVector::Dist(First->GetViewTarget()->GetActorLocation(),Second->GetViewTarget()->GetActorLocation())>20.);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		const double Elapsed = State->GetServerWorldTimeSeconds() - At;
		if (Elapsed < 12.4f)
		{
			if (Elapsed > 10.2f && Elapsed < 11.8f && !State->IsPreparing())
				for (auto* PC : {First, Second})
					PC->GetPawn()->AddMovementInput(PC->GetControlRotation().Vector(), .40f);
			return false;
		}
		TestTrue(TEXT("Both human cameras hand over to possessed pawns"), First->GetViewTarget()==First->GetPawn() && Second->GetViewTarget()==Second->GetPawn());
		TestFalse(TEXT("Human enters playable state"), First->GetPawn<ATBCharacter>()->IsMovementLocked());
		Viewport->SplitscreenInfo=OldLayout;Viewport->LayoutPlayers();
		return true;
	}));
	return true;
}

// Exercise the all-boxed win with one spectator and two independently controlled humans.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBTidyRoomReview, "ToonStory.Review.TidyRoom",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBTidyRoomReview::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("TidyRoomReview"))) return true;
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone) return false;
	auto* State = World->GetGameState<ATBGameState>();
	auto* Witness = Cast<ATBController>(World->GetFirstPlayerController());
	auto* Left = Cast<ATBController>(UGameplayStatics::CreatePlayer(World,-1,true));
	auto* Right = Cast<ATBController>(UGameplayStatics::CreatePlayer(World,-1,true));
	if (!Witness || !Left || !Right || !State) return false;
	World->GetGameViewport()->SetForceDisableSplitscreen(true);
	TBTest::BeginPlaying(*State);
	State->EndTime = State->GetServerWorldTimeSeconds()+600.;
	++State->HidePreparation.Round;
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	if (!Mode) return false;
	for (auto* PC : {Witness, Left, Right})
	{
		auto* P=PC->GetPawn<ATBCharacter>(); auto* Info=PC->GetPlayerState<ATBPlayerState>();
		if (!P || !Info) return false;
		Info->Team=PC==Witness?ETBTeam::Toy:ETBTeam::Human;
		Info->ToyState=PC==Witness?ETBToyState::Boxed:ETBToyState::Free;
		if (PC!=Witness)
			Info->HumanAppearance=TSoftClassPtr<AActor>(FSoftObjectPath(PC==Left?
			    TEXT("/Game/MetaHumans/Kid03/BP_Kid03.BP_Kid03_C"):TEXT("/Game/MetaHumans/Kid01/BP_Kid01.BP_Kid01_C")));
		P->ApplyState(); PC->ClientPreparationRole(State->HidePreparation.Round,Info->Team);
	}
	Mode->CheckWin();
	if (!TestEqual(TEXT("Last toy selects the tidy room"), State->ResultStyle, ETBResultStyle::TidyRoom)) return false;
	TestTrue(TEXT("Eight second pan and ten seconds of play"), FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, 18., .01));
	TestTrue(TEXT("Humans wait for the pan"), Left->GetPawn<ATBCharacter>()->IsMovementLocked());
	const auto Parked = MakeShared<FTransform>();
	const auto CheckedAudio = MakeShared<bool>(false);
	const double Start = World->GetTimeSeconds();
	auto Beats = MakeShared<int32>(0);
	const FVector LeftStart = Left->GetPawn()->GetActorLocation();
	const FVector RightStart = Right->GetPawn()->GetActorLocation();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		const double T=World->GetTimeSeconds()-Start;
		if (!Witness->GetViewTarget()) return false;
		if (T >= .5 && !*CheckedAudio && FParse::Param(FCommandLine::Get(), TEXT("TidyAudioReview")))
		{
			int32 Playing = 0;
			for (TObjectIterator<UAudioComponent> Audio; Audio; ++Audio)
				if (Audio->GetWorld() == World && Audio->IsPlaying() && Audio->Sound &&
				    Audio->Sound->GetFName() == TEXT("S_TidyRoom")) ++Playing;
			TestEqual(TEXT("One synchronized audience track for three local players"), Playing, 1);
			*CheckedAudio = true;
		}
		const FVector Eye = Witness->GetViewTarget()->GetActorLocation();
		if (T >= 8.05 && T < 8.5) *Parked = Witness->GetViewTarget()->GetActorTransform();
		if (T>1. && *Beats==0){ FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("GardenDrive/tidy-room.png"),false,false);++*Beats; }
		// Only the review supplies these two independent routes. Use real pawn movement and collision.
		auto WalkTo = [](ATBController* PC, const FVector& Target)
		{
			auto* Human = PC->GetPawn<ATBCharacter>();
			const FVector Offset = Target - Human->GetActorLocation();
			if (Human->IsMovementLocked() || Offset.SizeSquared2D() < FMath::Square(10.f)) return;
			const FVector Direction = Offset.GetSafeNormal2D();
			PC->SetControlRotation(Direction.Rotation());
			Human->AddMovementInput(Direction, .42f);
		};
		if (T >= 8.05 && T < 10.9) WalkTo(Left, FVector(-106, 182, 0));
		if (T >= 8.55 && T < 11.25) WalkTo(Right, FVector(134, 173, 0));
		if (T >= 11.35 && *Beats == 1)
		{
			TestTrue(TEXT("First human walks away from the rug"), FVector::Dist2D(LeftStart, Left->GetPawn()->GetActorLocation()) > 65.);
			TestTrue(TEXT("Second human chooses a different spot"), FVector::Dist2D(RightStart, Right->GetPawn()->GetActorLocation()) > 65.);
			for (auto* PC : {Left, Right})
				PC->SetControlRotation((Eye - PC->GetPawn()->GetActorLocation()).GetSafeNormal2D().Rotation());
			TestTrue(TEXT("Both players share the parked camera"), Parked->Equals(Left->GetViewTarget()->GetActorTransform(), .01) &&
			    Parked->Equals(Right->GetViewTarget()->GetActorTransform(), .01));
			TestTrue(TEXT("Boxed toy remains a spectator"), Witness->GetPawn<ATBCharacter>()->IsMovementLocked());
			TestTrue(TEXT("Wave after walking"), Left->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Wave));
			++*Beats;
		}
		if (T >= 11.95 && *Beats == 2)
		{
			TestTrue(TEXT("Second human cheers"), Right->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Cheer));
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("GardenDrive/tidy-free.png"), false, false);
			++*Beats;
		}
		if (T >= 13.55 && T < 15.7) WalkTo(Left, FVector(-5, 228, 0));
		if (T >= 14.05 && T < 16.15) WalkTo(Right, FVector(78, 277, 0));
		if (T >= 16.2 && *Beats == 3)
		{
			for (auto* PC : {Left, Right})
				PC->SetControlRotation((Eye - PC->GetPawn()->GetActorLocation()).GetSafeNormal2D().Rotation());
			Left->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Dance);
			Right->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Wave);
			++*Beats;
		}
		return T>17.85;
	}));
	return true;
}


#endif
