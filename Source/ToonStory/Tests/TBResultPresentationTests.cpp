// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/TBTestMatch.h"
#include "Audio/TBAudioSubsystem.h"
#include "Audio/TBAudioSettings.h"
#include "Character/TBCharacter.h"
#include "Character/TBToyCharacter.h"
#include "Character/TBToyPresentation.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBPlayerState.h"
#include "Data/TBPresentationData.h"
#include "Data/TBCinematicShots.h"
#include "GamePlay/Items/TBEscapeExit.h"
#include "GamePlay/Items/TBGardenDrive.h"
#include "GamePlay/Items/TBEscapeVehicle.h"
#include "GamePlay/TBBoxLid.h"
#include "GamePlay/TBRoomLighting.h"
#include "GamePlay/TBPickup.h"
#include "GamePlay/TBDummyToy.h"
#include "Components/CapsuleComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "ActiveSound.h"
#include "AudioDevice.h"
#include "AudioThread.h"
#include "Sound/SoundBase.h"
#include "Components/BoxComponent.h"
#include "Components/ChildActorComponent.h"
#include "Engine/TriggerBox.h"
#include "Components/StaticMeshComponent.h"
#if WITH_EDITOR
#include "Rendering/SkeletalMeshRenderData.h"
#include "Components/PoseableMeshComponent.h"
#endif
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Light.h"
#include "Engine/LevelStreaming.h"
#include "Engine/LevelStreamingDynamic.h"
#include "Components/SceneComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "UI/TBHUD.h"
#include "GamePlay/TBBookCamera.h"
#include "GamePlay/TBEntranceCamera.h"
#include "GamePlay/TBHumanEntrance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "UI/TBGameViewportClient.h"
#include "Misc/Crc.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/ScopeExit.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"

// 決着まで全室を消灯し、同じフレーム内で部屋の状態と実際の照明を確認する。
static void CheckLightsAtVictory(FAutomationTestBase& Test, UWorld* World, TFunctionRef<void()> Finish)
{
	TArray<ATBRoomLighting*> Rooms;
	for (TActorIterator<ATBRoomLighting> Room(World); Room; ++Room)
	{
		Room->SetLightsOn(false);
		Rooms.Add(*Room);
	}
	Finish();
	int32 Fixtures = 0;
	for (const ATBRoomLighting* Room : Rooms)
	{
		Test.TestTrue(*Room->GetName(), Room->bLightsOn);
		for (const ALight* Light : Room->Lights)
			if (IsValid(Light))
			{
				++Fixtures;
				Test.TestTrue(*Light->GetName(), Light->GetLightComponent()->IsVisible());
			}
	}
	Test.AddInfo(FString::Printf(TEXT("Victory lighting: %d rooms, %d fixtures"), Rooms.Num(), Fixtures));
	const int32 Stage = TBLobbySettings::StageIndex(World);
	if (Stage == TBLobbySettings::DemoStageId || Stage == TBLobbySettings::HouseStageId)
		Test.TestTrue(TEXT("The authored switchable rooms were exercised"), Rooms.Num() > 1 && Fixtures >= Rooms.Num());
}

// 画面を持たない実行では、同じカメラの視錐台を使う。
static bool IsInsideShot(APlayerController& Viewer, const FVector& Subject)
{
	int32 Width, Height;
	Viewer.GetViewportSize(Width, Height);
	if (Width > 0 && Height > 0)
	{
		FVector2D Pixel;
		if (Viewer.ProjectWorldLocationToScreen(Subject, Pixel))
			return Pixel.X > 0 && Pixel.X < Width && Pixel.Y > 0 && Pixel.Y < Height;
	}
	const auto* Camera = Cast<ACameraActor>(Viewer.GetViewTarget());
	if (!Camera) return false;
	const auto* Lens = Camera->GetCameraComponent();
	const FVector Local = Lens->GetComponentTransform().InverseTransformPosition(Subject);
	const double HalfWidth = Local.X * FMath::Tan(FMath::DegreesToRadians(.5 * Lens->FieldOfView));
	return Local.X > 0 && FMath::Abs(Local.Y) < HalfWidth && FMath::Abs(Local.Z) < HalfWidth / Lens->AspectRatio;
}

// 録画を明示した単独実行だけキャプチャを登録する。
static bool RecordStageReel(UWorld* World, float Seconds)
{
	FString Directory;
	if (!FParse::Value(FCommandLine::Get(), TEXT("StageReel="), Directory)) return false;
	const double Start = World->GetTimeSeconds();
	int32 FPS = 12;
	FParse::Value(FCommandLine::Get(), TEXT("StageReelFPS="), FPS);
	FPS = FMath::Clamp(FPS, 1, 60);
	const auto Handle = MakeShared<FDelegateHandle>();
	*Handle = FWorldDelegates::OnWorldPostActorTick.AddLambda(
	    [Source = TWeakObjectPtr<UWorld>(World), Start, Seconds, Directory, Handle, FPS, LastFrame = -1](UWorld* Ticking, ELevelTick, float) mutable
	    {
		    if (Source.IsValid() && Ticking != Source.Get()) return;
		    const double Elapsed = Ticking->GetTimeSeconds() - Start;
		    if (!Source.IsValid() || Elapsed >= Seconds)
		    {
			    FWorldDelegates::OnWorldPostActorTick.Remove(*Handle);
			    return;
		    }
		    const int32 Frame = FMath::FloorToInt(Elapsed * FPS);
		    if (LastFrame == Frame) return;
		    LastFrame = Frame;
		    FScreenshotRequest::RequestScreenshot(Directory / FString::Printf(TEXT("frame-%04d.png"), Frame), true, false);
	    });
	return true;
}

static bool RecordResultReel(ATBGameState* State)
{
	return RecordStageReel(State->GetWorld(), State->EndTime - State->GetServerWorldTimeSeconds());
}

static void WaitForRecordedResult(FAutomationTestBase& Test, ATBGameState* State)
{
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([&Test, Source = TWeakObjectPtr<ATBGameState>(State)]()
	{
		if (Source.IsValid() && Source->IsLobbyReturnStopped())
		{
			Test.AddError(FString::Printf(TEXT("Result recording stopped while returning to lobby: %s"), *Source->LobbyReturnError));
			return true;
		}
		return !Source.IsValid() || Source->Phase != ETBPhase::Results || Source->bTravelPending;
	}));
}

// 決着から自由時間まで、演出の選択と勝者・観戦者の操作権を確認する。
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
		Mode->Results.Clear(Mode->GetWorld());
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
	const FTransform ExpectedIndoorResultShot = Exit->ResultCamera->GetComponentTransform();
	Mode->Finish(ETBWinner::Toys, TEXT("test"));
	TestEqual(TEXT("Car style"), State->ResultStyle, ETBResultStyle::GardenDrive);
	TestTrue(TEXT("Result time grows by the presentation"),
	         FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, double(ATBGardenDrive::FreeTime + 10.f), .01));
	TestTrue(TEXT("Still in the car before the cover"), Toy->EscapeVehicle == Vehicle);
	TestFalse(TEXT("Result screen waits for the cover"), State->IsResultRevealed());

	if (!TestNotNull(TEXT("Garden set"), State->ResultGarden.Get())) return false;
	auto* Garden = State->ResultGarden.Get();
	FTransform IndoorResultShot = ExpectedIndoorResultShot;
	IndoorResultShot.SetScale3D(FVector::OneVector);
	TestTrue(TEXT("The server keeps the indoor escape view as the replicated fallback"),
		State->ResultShot.Equals(IndoorResultShot) && !State->ResultShot.Equals(Garden->CameraPose(ATBGardenDrive::FreeTime)));
	const auto Start = Garden->RoadPose(0.f);
	const auto Park = Garden->RoadPose(ATBGardenDrive::ParkTime);
	const float MidDrive = FMath::Lerp(ATBGardenDrive::GateCoverSeconds, ATBGardenDrive::ParkTime, .5f);
	TestTrue(TEXT("The first result frame puts the car on the sidewalk"), FVector::Dist2D(Vehicle->GetActorLocation(), Start.GetLocation()) < 1.);
	TestTrue(TEXT("The drive opens in motion"), FVector::Dist2D(Start.GetLocation(), Garden->RoadPose(.1f).GetLocation()) > 5.);
	TestTrue(TEXT("Road bends through the garden"), !Start.GetRotation().Equals(Park.GetRotation(), .01));
	World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::GateCoverSeconds * .5f;
	PC->UpdateResultView();
	const FVector IndoorEye = PC->GetViewTarget()->GetActorLocation();
	TestTrue(TEXT("The indoor framing holds while the gate darkens"), PC->ResultView.IsFading() &&
	    FVector::Dist(IndoorEye, Garden->CameraPose(0.f).GetLocation()) > 1000.);
	State->ResultGarden = nullptr;
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - MidDrive;
	PC->UpdateResultView();
	TestTrue(TEXT("Missing garden stream keeps the covered view indoors"),
	    PC->GetViewTarget()->GetActorLocation().Equals(IndoorEye) && PC->ResultView.IsFading());
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::ParkTime;
	PC->UpdateResultView();
	TestTrue(TEXT("Missing garden stream keeps the parked view indoors"),
	    PC->GetViewTarget()->GetActorTransform().Equals(IndoorResultShot) && !PC->IsResultShown());
	State->ResultGarden = Garden;
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 2.;
	PC->UpdateResultView();
	const auto* Shot = Cast<ACameraActor>(PC->GetViewTarget());
	TestTrue(TEXT("Garden camera follows the road"), Shot && Garden->IsStageVisible() && Shot->GetActorLocation().Equals(Garden->CameraPose(2.).GetLocation(), 1.));
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::ParkTime;
	Mode->Results.PlaceWinners(Mode->GetWorld());
	Mode->Results.DismountGardenPassengers(Mode->GetWorld());
	TestNull(TEXT("Escaped toy leaves the car"), Toy->EscapeVehicle.Get());
	TestTrue(TEXT("The hop starts at the car before crossing to the sidewalk"), FVector::Dist2D(Toy->GetActorLocation(), Park.GetLocation()) < 12.);
	TestTrue(TEXT("The hop carries the toy toward their landing mark"),
	    FVector::DotProduct(Toy->GetCharacterMovement()->PendingLaunchVelocity.GetSafeNormal2D(),
	        (Garden->GuestSpot(0).GetLocation() - Toy->GetActorLocation()).GetSafeNormal2D()) > .95);
	TestFalse(TEXT("Escaped toy is visible"), Toy->IsHidden());
	TestTrue(TEXT("Car is empty"), Vehicle->Passengers.IsEmpty());
	TestTrue(TEXT("Car stops at the sidewalk dismount mark"), FVector::Dist2D(Vehicle->GetActorLocation(), Park.GetLocation()) < 1.f);
	TestTrue(TEXT("Movement waits until the landing shot is finished"), Toy->IsMovementLocked());
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::FreeTime;
	TestTrue(TEXT("Result screen after the cover"), State->IsResultRevealed());
	PC->UpdateResultView();
	TestTrue(TEXT("Celebration retains the camera actor while the pawn is possessed"), PC->GetViewTarget() == Shot && PC->GetPawn() == Toy);
	TestTrue(TEXT("Framing stays fixed throughout free time"),
	    Garden->CameraPose(ATBGardenDrive::FreeTime).Equals(Garden->CameraPose(ATBGardenDrive::FreeTime + 8.f)));
	TestTrue(TEXT("Escaped toy celebrates"), Toy->IsCelebrating() && !Toy->IsMovementLocked());
	// 端末のレベルと、複製された庭の参照はそれぞれ独立に遅れることがある。
	const auto* Stream = FindFProperty<FObjectPropertyBase>(Garden->GetClass(), TEXT("Stage"));
	if (!TestNotNull(TEXT("Garden stream exists"), Stream)) return false;
	auto* SavedStream = Stream->GetObjectPropertyValue_InContainer(Garden);
	auto* LoadingStream = NewObject<ULevelStreamingDynamic>(World);
	Stream->SetObjectPropertyValue_InContainer(Garden, LoadingStream);
	PC->EndResultPresentation();
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - MidDrive;
	PC->UpdateResultView();
	TestTrue(TEXT("Pending scenery keeps the last view covered during the drive"), PC->ResultView.IsFading() &&
	    !PC->GetViewTarget()->GetActorTransform().Equals(IndoorResultShot));
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGardenDrive::FreeTime;
	PC->UpdateResultView();
	TestTrue(TEXT("Pending scenery times out at the indoor exit"), PC->GetViewTarget()->GetActorTransform().Equals(IndoorResultShot));
	Stream->SetObjectPropertyValue_InContainer(Garden, SavedStream);
	PC->UpdateResultView();
	TestTrue(TEXT("Scenery arriving during free time switches to the winners without a restart"),
	    PC->GetViewTarget()->GetActorTransform().Equals(Garden->CameraPose(ATBGardenDrive::FreeTime)));

	Stream->SetObjectPropertyValue_InContainer(Garden, nullptr);
	PC->EndResultPresentation();
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - MidDrive;
	PC->UpdateResultView();
	TestTrue(TEXT("A failed stream immediately reveals the indoor exit during the drive"),
	    PC->GetViewTarget()->GetActorTransform().Equals(IndoorResultShot));
	Stream->SetObjectPropertyValue_InContainer(Garden, SavedStream);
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

	// 決着だけが先に届き、舞台のレプリケーションが遅れている端末を再現する。
	Playing.Hold(World->GetTimeSeconds() + 600);
	PC->UpdateResultView();
	State->Phase = ETBPhase::Results;
	State->ResultStyle = ETBResultStyle::MomArrival;
	auto* Manager = PC->PlayerCameraManager.Get();
	if (!TestNotNull(TEXT("Camera manager"), Manager)) return false;
	for (double Delay : {.6, 2.2, 3.26})
	{
		State->ResultStartTime = State->GetServerWorldTimeSeconds() - Delay;
		PC->UpdateResultView();
		TestTrue(TEXT("Missing stage stays black"), Manager->bEnableFading && Manager->FadeAmount == 1.f);
		TestFalse(TEXT("No results over a missing stage"), PC->IsResultShown());
	}
	Playing.Hold(World->GetTimeSeconds() + 600);
	PC->UpdateResultView();
	TestFalse(TEXT("Leaving results clears the pending fade"), !!Manager->bEnableFading);

	// 箱にいたおもちゃも舞台に並び、子どものアップが終わってから勝者の入力を受け付ける。
	Info->ToyState = ETBToyState::Boxed;
	Mode->Finish(ETBWinner::Toys, TEXT("test"), false, ETBResultStyle::MomArrival);
	TestTrue(TEXT("Toy lineup is ready before the camera cut"), Mode->Results.IsPlaced());
	TestEqual(TEXT("Starts closed"), TB::MomShot::DoorAngle(0.f), 0.f);
	TestTrue(TEXT("Door bursts open"), TB::MomShot::DoorAngle(1.f) > 90.f);
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 1.87;
	PC->UpdateResultView();
	auto* Entry = Cast<ACameraActor>(PC->GetViewTarget());
	if (!TestNotNull(TEXT("Entry camera"), Entry)) return false;
	const FVector Entrance = Entry->GetActorLocation();
	const auto* Lens = Entry->GetCameraComponent();
	TestEqual(TEXT("Mother stays in color"), Lens->PostProcessBlendWeight, 0.f);
	TestFalse(TEXT("Ready entry clears the fade"), !!Manager->bEnableFading);
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 1.88;
	PC->UpdateResultView();
	TestTrue(TEXT("Cut to child, not a camera pan"), FVector::Dist(Entrance, Entry->GetActorLocation()) > 300.);
	TestTrue(TEXT("Only the reaction camera uses monochrome"), Lens->PostProcessBlendWeight == 1.f &&
	    Lens->PostProcessSettings.bOverride_ColorSaturation && Lens->PostProcessSettings.ColorSaturation.W == 0.);
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 3.24;
	PC->UpdateResultView();
	TestTrue(TEXT("Camera holds on the surprised child"), Cast<ACameraActor>(PC->GetViewTarget()) && !PC->IsResultShown());
	TestTrue(TEXT("Cannot emote during entry"), !Toy->IsCelebrating() && !Toy->TryEmote(ETBEmoteKind::Wave));
	TestTrue(TEXT("Boxed toy joins the group"), FVector::Dist(Toy->GetActorLocation(), State->ResultShot.GetLocation()) < 300.);
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - 3.26;
	const FVector StageSpot = Toy->GetActorLocation();
	Toy->SetActorLocation(OldTransform.GetLocation());
	PC->UpdateResultView();
	TestTrue(TEXT("Wait for the winner to reach the stage"), Manager->bEnableFading && Manager->FadeAmount == 1.f && !PC->IsResultShown());
	Toy->SetActorLocation(StageSpot);
	PC->UpdateResultView();
	TestFalse(TEXT("Winner arrival clears the fade"), !!Manager->bEnableFading);
	TestTrue(TEXT("Boxed winner sees own toy after the reaction"), Toy->IsCelebrating() && PC->GetViewTarget() == Toy && PC->IsResultShown());
	Info->Team = ETBTeam::Human;
	TestTrue(TEXT("Children can only spectate"), PC->IsSpectatingResults() && !Toy->TryEmote(ETBEmoteKind::Wave));
	Info->Team = ETBTeam::Toy;
	Info->ToyState = ETBToyState::Free;

	// 人間の勝ちは、箱の部屋のふたがあればふた、無ければ直接リザルトへ。
	Playing.Hold(World->GetTimeSeconds() + 600);
	Mode->Finish(ETBWinner::Humans, TEXT("test"));
	FTransform LidShot;
	const auto* Lid = ATBBoxLid::Find(World);
	const bool bLid = Lid && Lid->ResultShot(LidShot);
	AddInfo(FString::Printf(TEXT("Box lid in this map: %d"), bLid));
	TestEqual(TEXT("Human win uses the lid when the box room exists"), State->ResultStyle, bLid ? ETBResultStyle::Lid : ETBResultStyle::None);

	// エディタで演出を延ばしたら、自由時間の開始・終了も同じだけ後ろへずれる。
	auto& Timing = const_cast<UTBPresentationData&>(TB::PresentationData()).BookTiming;
	TGuardValue<float> LongerPull(Timing.PullSeconds, Timing.PullSeconds + .5f);
	Playing.Hold(State->GetServerWorldTimeSeconds() - 1.);
	Mode->CheckWin();
	TestEqual(TEXT("Expired clock chooses the book"), State->ResultStyle, ETBResultStyle::PictureBook);
	TestEqual(TEXT("The humans win at zero"), State->Winner, ETBWinner::Humans);
	TestTrue(TEXT("The ten-second celebration starts when the book camera settles"),
	         FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, ATBGameState::BookSeconds() + 10., .01));
	PC->UpdateResultView();
	TestFalse(TEXT("No result banner over the book"), PC->IsResultShown());
	TestTrue(TEXT("Toy is held for the last page"), Toy->IsMovementLocked());
	State->ResultStartTime = State->GetServerWorldTimeSeconds() - ATBGameState::BookSeconds();
	PC->UpdateResultView();
	TestTrue(TEXT("Losing toy watches the human winners"), PC->IsResultShown() && PC->IsSpectatingResults() && Toy->IsMovementLocked() && !Toy->TryEmote(ETBEmoteKind::Wave));
	Info->Team = ETBTeam::Human;
	TestTrue(TEXT("Human also gets free time"), !Toy->IsMovementLocked() && !PC->IsSpectatingResults());

	// ロビーに戻ると演出は残らない。
	Mode->Results.Clear(Mode->GetWorld());
	TestEqual(TEXT("Cleared style"), State->ResultStyle, ETBResultStyle::None);
	auto* Walk = UGameplayStatics::GetStreamingLevel(World, TEXT("TB_GardenExit_Instance"));
	if (!TestNotNull(TEXT("Walk prepared for this round"), Walk)) return false;
	Mode->ResetStageInteractions();
	TestTrue(TEXT("Lobby reset releases the walk"), !IsValid(Mode->Results.GetGarden()) && Walk->GetIsRequestingUnloadAndRemoval());
	Mode->Results.PrepareGarden(Mode->GetWorld(), Exit);
	TestTrue(TEXT("A rematch can reclaim a walk still unloading"), IsValid(Mode->Results.GetGarden()) &&
	    Mode->Results.GetGarden()->HasStage() && !Walk->GetIsRequestingUnloadAndRemoval());
	Mode->ResetStageInteractions();
	return true;
}
// 生成したローカルプレイヤーだけを片付ける。準備失敗や途中終了でも元の画面分割に戻す。
struct FReviewPlayers
{
	explicit FReviewPlayers(UGameViewportClient& InViewport)
	    : Viewport(&InViewport), Instance(InViewport.GetWorld()->GetGameInstance()),
	      Layout(InViewport.SplitscreenInfo), bDisabled(InViewport.IsSplitscreenForceDisabled()) {}

	ATBController* Add()
	{
		FString Error;
		ULocalPlayer* Local = Instance->CreateLocalPlayer(INDEX_NONE, Error, true);
		if (!Local) return nullptr;
		Created.Add(Local);
		return Cast<ATBController>(Local->PlayerController);
	}

	~FReviewPlayers() { Restore(); }
	void Restore()
	{
		if (Instance.IsValid())
			for (const auto& Local : Created)
				if (Local.IsValid() && Instance->GetLocalPlayers().Contains(Local.Get()))
				{
					if (auto* Controller = Local->PlayerController.Get())
						UGameplayStatics::RemovePlayer(Controller, true);
					else
						Instance->RemoveLocalPlayer(Local.Get());
				}
		Created.Reset();
		if (Viewport.IsValid())
		{
			Viewport->SplitscreenInfo = Layout;
			Viewport->SetForceDisableSplitscreen(bDisabled);
			Viewport->LayoutPlayers();
			Viewport.Reset();
		}
	}
	TWeakObjectPtr<UGameViewportClient> Viewport;
	TWeakObjectPtr<UGameInstance> Instance;
	TArray<FSplitscreenData> Layout;
	TArray<TWeakObjectPtr<ULocalPlayer>> Created;
	bool bDisabled;
};

// 描画確認を兼ねるため、試合を終了してよい単独起動でのみ実行する。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBMomStageReview, "ToonStory.Review.MomStage",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBMomStageReview::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("MomStageReview"))) return true;
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone || !World->GetGameViewport()) return false;
	auto* State = World->GetGameState<ATBGameState>();
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	auto* Witness = Cast<ATBController>(World->GetFirstPlayerController());
	auto Players = MakeShared<FReviewPlayers>(*World->GetGameViewport());
	auto* Friend = Players->Add();
	auto* Human = Players->Add();
	if (!Witness || !Friend || !Human || !Mode || !State) return false;
	World->GetGameViewport()->SetForceDisableSplitscreen(true);
	TBTest::BeginPlaying(*State);
	State->EndTime = State->GetServerWorldTimeSeconds() + 600.;
	++State->HidePreparation.Round;
	for (auto* PC : {Witness, Friend, Human})
	{
		auto* Body = PC->GetPawn<ATBCharacter>();
		if (!Body || !Body->TBPS()) return false;
		auto* Info = Body->TBPS();
		Info->Team = PC == Human ? ETBTeam::Human : ETBTeam::Toy;
		Info->ToyState = PC == Witness ? ETBToyState::Boxed : ETBToyState::Free;
		if (PC != Human)
		{
			auto* Model = Cast<ATBToyCharacter>(Body);
			if (!Model) return false;
			Model->SelectedToyIndex = Model->ToyCatalogue.IndexOfByPredicate([PC, Witness](TSubclassOf<AActor> Class)
			{
				return Class && Class->GetName().Contains(PC == Witness ? TEXT("Teddy") : TEXT("Duck"));
			});
			if (!TestTrue(TEXT("Review model available"), Model->SelectedToyIndex != INDEX_NONE)) return false;
			Model->RefreshToyPresentation();
		}
		Body->ApplyState();
		PC->ClientPreparationRole(State->HidePreparation.Round, Info->Team);
	}
	const double Ready = World->GetTimeSeconds() + 1.;
	const bool Record = FParse::Param(FCommandLine::Get(), TEXT("MomReel"));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=]()
	{
		if (World->GetTimeSeconds() < Ready) return false;
		if (UTBLoadingScreenSubsystem::IsCovering(World->GetGameInstance()) && World->GetTimeSeconds() < Ready + 30.) return false;
		Mode->Finish(ETBWinner::Toys, TEXT("test"), false, ETBResultStyle::MomArrival);
		if (Record) RecordResultReel(State);
		return true;
	}));
	auto Beat = MakeShared<int32>(0);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		const double Time = State->ResultElapsed();
		const double At[] = {.60, 1.42, 2.22, 2.98, 3.56, 4.45, 6.2, 9.2, 11.7};
		if (State->Phase != ETBPhase::Results) { AddError(TEXT("Unexpected end of scene")); return true; }
		if (*Beat >= UE_ARRAY_COUNT(At))
		{
			if (Record && Time < TB::MomShot::FreeTimeStart + 9.96) return false;
			Players->Restore();
			return true;
		}
		if (Time < At[*Beat]) return false;
		auto* Toy = Witness->GetPawn<ATBToyCharacter>();
		if (*Beat == 1 || *Beat == 2 || *Beat == 3)
			TestTrue(TEXT("Entry blocks input"), !Toy->TryEmote(ETBEmoteKind::Wave) && !Witness->IsResultShown());
		if (*Beat == 4)
		{
			TestTrue(TEXT("Boxed toy can wave"), Toy->TryEmote(ETBEmoteKind::Wave));
			TestTrue(TEXT("Free toy can dance"), Friend->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Dance));
			TestTrue(TEXT("Human watches both winners"), Human->IsSpectatingResults() && Human->ResultViewCandidates().Num() == 2 &&
			    !Human->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Wave));
			TestTrue(TEXT("Original toy size"), Toy->ToyVisual->GetRelativeScale3D().Equals(FVector(TBToyPresentation::SizeScale)));
		}
		if (*Beat >= 6)
		{
			const ETBEmoteKind More[] = {ETBEmoteKind::Cheer, ETBEmoteKind::Surprise, ETBEmoteKind::Dance};
			TestTrue(TEXT("Winners can change emotes"), Toy->TryEmote(More[*Beat - 6]));
			TestTrue(TEXT("Second winner can change emotes"), Friend->GetPawn<ATBCharacter>()->TryEmote(More[(*Beat - 5) % 3]));
		}
		if (!Record) FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / FString::Printf(TEXT("MomReview/shot-%d.png"), *Beat), true, false);
		++*Beat;
		return false;
	}));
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
	const auto* Room = TB::BookShot::FindRoom(World);
	if (!TestNotNull(TEXT("The playable stage has a table and a celebration floor"), Room)) return false;
	auto* GameViewport = CastChecked<UTBGameViewportClient>(World->GetGameViewport());
	const bool Split = FParse::Param(FCommandLine::Get(), TEXT("PictureBookSplit"));
	TSharedPtr<FReviewPlayers> Players;
	if (Split) Players = MakeShared<FReviewPlayers>(*GameViewport);
	auto* Other = Players ? Players->Add() : nullptr;
	if (Split && (!Other || !Other->GetPawn<ATBCharacter>() || !Other->GetPawn<ATBCharacter>()->TBPS())) return false;
	const bool HideHUD = FParse::Param(FCommandLine::Get(), TEXT("PictureBookHideHUD")) && !GameViewport->IsUIHidden();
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
		if (auto* Hud = Cast<ATBHUD>(PC->GetHUD()))
		{
			Hud->NotifyHitBoxClick(TEXT("OpenOptions"));
			TestTrue(TEXT("Options are open when the clock runs out"), Hud->IsChatBlocked());
		}
		if (HideHUD) GameViewport->ToggleUI();
		State->EndTime = World->GetTimeSeconds() - 1.;
		CheckLightsAtVictory(*this, World, [Mode] { Mode->CheckWin(); });
		TestEqual(TEXT("Clock ends this round"), State->ResultStyle, ETBResultStyle::PictureBook);
		if (FParse::Param(FCommandLine::Get(), TEXT("PictureBookLate")))
			State->ResultStartTime -= .5; // 通常のフラッシュ時刻を過ぎて決着を受け取る端末を再現する。
		RecordResultReel(State);
		if (Other)
		{
			const bool FailThisRound = FParse::Param(FCommandLine::Get(), TEXT("PictureBookFallback"));
			// 同じ決着の撮影失敗は再試行せず、次の決着では再び撮影する。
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
			for (auto* Viewer : {PC, Other})
			{
				const auto* Book = Cast<ATBHUD>(Viewer->GetHUD())->BookCamera.Get();
				TestTrue(TEXT("Each split view looks through its own book camera"), Viewer->GetViewTarget() == Book);
				for (const auto* Part : TInlineComponentArray<UStaticMeshComponent*>(Book))
					if (Part->GetStaticMesh() && Part->IsVisible())
						TestTrue(FString::Printf(TEXT("Book mesh %s is private to that view"), *Part->GetName()), Part->bOnlyOwnerSee);
			}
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
			TestTrue(TEXT("Photographs are at most 2560 pixels wide"), First->BookPicture->GetSurfaceWidth() <= 2560 &&
			    Second->BookPicture->GetSurfaceWidth() <= 2560);
			const auto PhotoHash = [](UTexture* Photo)
			{
				auto* Target = Cast<UTextureRenderTarget2D>(Photo);
				TArray<FColor> Pixels;
				if (!Target || !Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels) || Pixels.IsEmpty()) return uint32(0);
				return FCrc::MemCrc32(Pixels.GetData(), Pixels.Num() * sizeof(FColor));
			};
			const uint32 FirstHash = PhotoHash(First->BookPicture), SecondHash = PhotoHash(Second->BookPicture);
			TestTrue(TEXT("Both photographs contain GPU pixels"), FirstHash != 0 && SecondHash != 0);
			TestNotEqual(TEXT("Opposing cameras print different pixels in the same match"), FirstHash, SecondHash);
			TestTrue(TEXT("Printing one player's photo cannot update the other book"), First->BookCamera->PrintedPage() != Second->BookCamera->PrintedPage());
			return true;
		}));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (State->ResultElapsed() < 1.f) return false;
		const auto* Hud = Cast<ATBHUD>(PC->GetHUD());
		TestTrue(TEXT("The book closes Options before the result sign"), Hud && !Hud->IsChatBlocked());
		const auto* Shutter = GetDefault<UTBAudioSettings>()->Sounds.Find(ETBSoundEvent::BookShutter);
		TestTrue(TEXT("A catalogued shutter sound is assigned and the local shutter has fired"),
			Shutter && !Shutter->Sound.IsNull() && Hud && Hud->BookShutterAt >= 0.f);
		if (FParse::Param(FCommandLine::Get(), TEXT("PictureBookLate")))
			TestTrue(TEXT("Late notification starts the shutter locally before the page turns"), Hud && Hud->BookShutterAt >= .5f);
		return true;
	}));
	const auto PreviousEye = MakeShared<TOptional<FVector>>();
	const float PullStart = TB::PresentationData().BookTiming.PullStart();
	const float PullSeconds = TB::PresentationData().BookTiming.PullSeconds;
	for (const auto& Mark : {TPair<float, FString>(1.25f, TEXT("spread")), {PullStart, TEXT("cover")},
	     {PullStart + PullSeconds * .25f, TEXT("pull-quarter")}, {PullStart + PullSeconds * .5f, TEXT("pull-half")},
	     {PullStart + PullSeconds * .75f, TEXT("pull-wide")}, {ATBGameState::BookSeconds() + .25f, TEXT("free")}})
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			if (State->ResultElapsed() < Mark.Key) return false;
			if (Mark.Value == TEXT("cover"))
			{
				const auto* Book = Cast<ATBBookCamera>(PC->GetViewTarget());
				TestTrue(TEXT("Book stands on the stage tabletop"), Book && Book->GetActorLocation().Equals(Room->Tabletop, .2));
				FHitResult Top;
				TestTrue(TEXT("Existing furniture supports the book"), World->LineTraceSingleByChannel(Top,
				    Room->Tabletop + FVector::UpVector * 4., Room->Tabletop - FVector::UpVector * 5., ECC_Visibility,
				    FCollisionQueryParams(SCENE_QUERY_STAT(BookTable), true, Book)) && Top.ImpactNormal.Z > .85f);
			}
			if (Mark.Key >= PullStart)
			{
				const auto* Hud = Cast<ATBHUD>(PC->GetHUD());
				const FVector Eye = PC->PlayerCameraManager->GetCameraLocation();
				TestTrue(TEXT("The same book camera carries the viewer into free time"),
				    Hud && Hud->BookCamera.IsValid() && PC->GetViewTarget() == Hud->BookCamera.Get());
				if (PreviousEye->IsSet())
				{
					const FVector From = PreviousEye->GetValue();
					TestTrue(TEXT("Each sampled frame pulls farther from the book"),
					    FVector::Dist(Eye, Room->Tabletop) > FVector::Dist(From, Room->Tabletop) + 1.);
					FHitResult Hit;
					if (World->SweepSingleByObjectType(Hit, From, Eye, FQuat::Identity,
					    FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(4.f),
					    FCollisionQueryParams(SCENE_QUERY_STAT(BookDolly), true, PC->GetViewTarget())))
						AddError(FString::Printf(TEXT("Book camera crosses %s during %s"), *GetNameSafe(Hit.GetActor()), *Mark.Value));
				}
				*PreviousEye = Eye;
				TestEqual(TEXT("The wide shot settles only at the end of the dolly"),
				    Eye.Equals(Room->FreeView().GetLocation(), 1.), Mark.Key >= ATBGameState::BookSeconds());
			}
			FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("PictureBook") / (Mark.Value + TEXT(".png")), true, false);
			return true;
		}));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		if (State->ResultElapsed() < ATBGameState::BookSeconds() + 1.f) return false;
		TestTrue(TEXT("The winner is possessed and visible beside the table"), PC->GetPawn() == Pawn &&
		    Cast<ATBBookCamera>(PC->GetViewTarget()) && IsInsideShot(*PC, Pawn->GetActorLocation()) &&
		    FVector::Dist2D(Pawn->GetActorLocation(), Room->Floor) < 55.);
		if (Other)
			TestTrue(TEXT("The losing toy watches the same framing and cannot emote"),
			    Other->PlayerCameraManager->GetCameraLocation().Equals(Room->FreeView().GetLocation(), 1.) &&
			    !Other->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Wave));
		const float Pitch = PC->PlayerCameraManager->GetCameraRotation().GetNormalized().Pitch;
		TestTrue(TEXT("Emotes are viewed from a shallow downward angle"), Pitch < -10.f && Pitch > -30.f);
		TestTrue(TEXT("The winner faces the audience for their first emote"),
		    FVector::DotProduct(Pawn->GetActorForwardVector(), (Room->FreeView().GetLocation() - Pawn->GetActorLocation()).GetSafeNormal2D()) > .75);
		TestTrue(TEXT("The winner can wave after the book closes"), Pawn->TryEmote(ETBEmoteKind::Wave));
		return true;
	}));
	const auto WalkStart = MakeShared<TOptional<FVector>>();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (State->ResultElapsed() < ATBGameState::BookSeconds() + 2.4f) return false;
		if (State->ResultElapsed() < ATBGameState::BookSeconds() + 2.85f)
		{
			if (!WalkStart->IsSet()) *WalkStart = Pawn->GetActorLocation();
			Pawn->Right(1.f);
			return false;
		}
		TestTrue(TEXT("The human can move while the camera remains fixed"), WalkStart->IsSet() &&
		    FVector::DotProduct(Pawn->GetActorLocation() - WalkStart->GetValue(), Room->FreeView().GetUnitAxis(EAxis::Y)) > 8. &&
		    PC->PlayerCameraManager->GetCameraLocation().Equals(Room->FreeView().GetLocation(), 1.) &&
		    PC->PlayerCameraManager->GetCameraRotation().Equals(Room->FreeView().Rotator(), .1f));
		return true;
	}));
	FString StageReelDirectory;
	if (FParse::Value(FCommandLine::Get(), TEXT("StageReel="), StageReelDirectory))
	{
		WaitForRecordedResult(*this, State);
	}
	if (Other)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Source = TWeakObjectPtr<ATBGameState>(State), Players]()
		{
			if (Source.IsValid() && !Source->bTravelPending && !Source->IsLobbyReturnStopped() &&
			    Source->Phase == ETBPhase::Results && Source->ResultElapsed() < ATBGameState::BookSeconds() + 9.9f) return false;
			Players->Restore();
			return true;
		}));
	}
	if (HideHUD)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([GameViewport]()
		{
			if (GameViewport->IsUIHidden()) GameViewport->ToggleUI();
			return true;
		}));
	}
	return true;
}
static bool CheckFrontWalkFraming(FAutomationTestBase& Test, const ATBGardenDrive& Garden)
{
	const auto* Stream = UGameplayStatics::GetStreamingLevel(&Garden, TEXT("TB_GardenExit_Instance"));
	const ULevel* Level = Stream ? Stream->GetLoadedLevel() : nullptr;
	if (!Test.TestNotNull(TEXT("Front walk scenery is loaded"), Level)) return false;
	int32 Boundaries = 0;
	TInlineComponentArray<UBoxComponent*> Walls(&Garden);
	for (const AActor* Actor : Level->Actors)
		if (const auto* Mark = Cast<ATriggerBox>(Actor); Mark && Mark->ActorHasTag(TEXT("TB.Garden.Boundary")))
			for (const auto* Wall : Walls)
				if (Mark->ActorHasTag(Wall->GetFName()))
				{
					const auto* Shape = CastChecked<UBoxComponent>(Mark->GetCollisionComponent());
					Test.TestTrue(TEXT("Walk boundary follows its authored box"), Wall->GetComponentTransform().Equals(Shape->GetComponentTransform(), .1) &&
					    Wall->GetUnscaledBoxExtent().Equals(Shape->GetUnscaledBoxExtent(), .1));
					++Boundaries;
				}
	Test.TestEqual(TEXT("All nine boundary boxes are authored on the walk"), Boundaries, 9);
	TArray<FBox> Backdrop;
	TArray<FBox> Fences;
	for (const AActor* Actor : Level->Actors)
	{
		if (!IsValid(Actor) || Actor->IsHidden()) continue;
		TInlineComponentArray<UStaticMeshComponent*> Parts(Actor);
		for (const auto* Part : Parts)
		{
			const UStaticMesh* Mesh = Part->GetStaticMesh();
			if (!Part->IsVisible() || !Mesh) continue;
			const FString Name = Mesh->GetName();
			const bool bFence = Name.StartsWith(TEXT("SM_OutsideFence")) || Name.StartsWith(TEXT("SM_Stairs_Railing"));
			if (!bFence && !Name.StartsWith(TEXT("SM_Sidewalk")) && !Name.StartsWith(TEXT("SM_Road")) &&
			    !Name.StartsWith(TEXT("SM_Hedge")) && !Name.StartsWith(TEXT("SM_Base")) &&
			    !Name.StartsWith(TEXT("SM_Terrace")) && !Name.StartsWith(TEXT("SM_Wall")) &&
			    !Name.StartsWith(TEXT("SM_DriveWay")) && Name != TEXT("SM_House_16")) continue;
			// 玄関・階段・石畳はメッシュ内に配置されたインスタンスを使う。
			const FBox Box = Part->CalcBounds(Part->GetComponentTransform().GetRelativeTransform(Garden.GetActorTransform())).GetBox();
			Backdrop.Add(Box);
			if (bFence) Fences.Add(Box);
		}
	}
	// 歩道の床面より高いものも含め、実際に読み込んだ背景の表面を調べる。
	for (int32 Frame = 0; Frame <= FMath::CeilToInt(ATBGardenDrive::FreeTime * 24.f); ++Frame)
	{
		const float Seconds = Frame / 24.f;
		const FTransform Camera = Garden.CameraPose(Seconds).GetRelativeTransform(Garden.GetActorTransform());
		const double HalfWidth = FMath::Tan(FMath::DegreesToRadians(.5 * Garden.CameraFieldOfView(Seconds)));
		const FVector Eye = Camera.GetLocation();
		bool bFenceInShot = false;
		for (const double Up : {-1., 0., .75, 1.})
			for (int32 Column = -8; Column <= 8; ++Column)
			{
				const FVector Ray = Camera.TransformVectorNoScale(FVector(1., Column * HalfWidth / 8., Up * HalfWidth * 9. / 16.));
				const FVector End = Eye + Ray * 3500.;
				auto CrossesRay = [&](const FBox& Box) { return FMath::LineBoxIntersection(Box, Eye, End, End - Eye); };
				if (!Backdrop.ContainsByPredicate(CrossesRay))
				{
					Test.AddError(FString::Printf(TEXT("Missing sidewalk scenery at frame %d, column %d, row %.2f (eye %s, direction %s, %d mesh bounds)"),
					    Frame, Column, Up, *Eye.ToString(), *Ray.ToString(), Backdrop.Num()));
					return false;
				}
				bFenceInShot |= Up > 0. && Fences.ContainsByPredicate(CrossesRay);
			}
		if (!bFenceInShot) { Test.AddError(FString::Printf(TEXT("Fence outside the shot at frame %d"), Frame)); return false; }
	}
	return true;
}

static bool CaptureSidewalkDrive(FAutomationTestBase& Test, UWorld* World, ATBGameState* State,
	APlayerController* PC, ATBCharacter* Toy, ATBEscapeVehicle* Car, ATBEscapeExit* Gate)
{
	Toy->TBPS()->Team = ETBTeam::Toy;
	Toy->TBPS()->ToyState = ETBToyState::Free;
	Toy->ApplyState();
	if (auto* Model = Cast<ATBToyCharacter>(Toy))
	{
		Model->SelectedToyIndex = Model->ToyCatalogue.IndexOfByPredicate([](TSubclassOf<AActor> Class)
		{
			return TBToyPresentation::SupportsEmoteClass(Class.Get());
		});
		if (!Test.TestTrue(TEXT("Review uses a toy that can emote"), Model->SelectedToyIndex != INDEX_NONE)) return false;
		Model->RefreshToyPresentation();
	}
	if (!Test.TestTrue(TEXT("Driver boards"), Car->Board(Toy))) return false;
	// 車輪の高さから進入し、実際の乗車状態で出口を通る。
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
	// 住宅の小扉は車より先に持ち上がる。
	CheckLightsAtVictory(Test, World, [State, Gate]
	{
		for (int32 Frame = 0; Frame < 60 && State->Phase == ETBPhase::Playing; ++Frame) Gate->Tick(1.f / 60.f);
	});
	if (!Test.TestEqual(TEXT("The authored gate starts the garden drive"), State->ResultStyle, ETBResultStyle::GardenDrive)) return false;
	const auto* Garden = State->ResultGarden.Get();
	if (!Garden || !Test.TestTrue(TEXT("The sidewalk is visible before the first shot"), Garden->IsStageVisible())) return false;
	Test.TestTrue(TEXT("The car starts outside with the rider aboard"), Toy->EscapeVehicle == Car &&
	         FVector::Dist2D(Car->GetActorLocation(), Garden->RoadPose(0.f).GetLocation()) < 1.);
	const FTransform Start = Garden->RoadPose(0.f);
	const FVector TravelDirection = (Garden->RoadPose(ATBGardenDrive::ParkTime).GetLocation() - Start.GetLocation()).GetSafeNormal();
	Test.TestTrue(TEXT("The car drives forward away from the porch and to the right across the fence shot"),
	    FVector::DotProduct(TravelDirection, Garden->GetActorForwardVector()) < -.98 &&
	    FVector::DotProduct(TravelDirection, Start.GetUnitAxis(EAxis::X)) > .98 &&
	    FVector::DotProduct(TravelDirection, Garden->CameraPose(0.f).GetUnitAxis(EAxis::Y)) > .4);
	CheckFrontWalkFraming(Test, *Garden);
	const double Started = World->GetTimeSeconds();
	const bool Recording = RecordResultReel(State);
	const float CapsuleRadius = Toy->GetCapsuleComponent()->GetScaledCapsuleRadius();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, &Test]()
	{
		if (World->GetTimeSeconds() < Started + 2.2) return false;
		Test.TestTrue(TEXT("Passenger stays with the car during the outdoor shot"), Toy->EscapeVehicle == Car);
		if (const auto* Rider = Cast<ATBToyCharacter>(Toy))
			Test.TestTrue(TEXT("The toy model begins its exit at zero visual scale"), Rider->ToyVisual->GetRelativeScale3D().IsNearlyZero());
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/road.png"), false, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, &Test]()
	{
		if (World->GetTimeSeconds() < Started + 3.9) return false;
		const UStaticMesh* Model = Car->Mesh->GetStaticMesh();
		Test.TestTrue(TEXT("Visible outdoor car length is 27.5 cm"), Model && FMath::IsNearlyEqual(
		    (Model->GetBoundingBox().GetSize() * Car->Mesh->GetComponentScale().GetAbs()).GetMax(), 27.5, .01));
		Test.TestNull(TEXT("Passenger steps out on screen"), Toy->EscapeVehicle.Get());
		const FVector Local = State->ResultGarden->GetActorTransform().InverseTransformPosition(Toy->GetActorLocation());
		Test.TestTrue(FString::Printf(TEXT("Rider lands next to the parked car (%s, velocity %s, scale %s)"),
		    *Local.ToString(), *Toy->GetVelocity().ToString(), *Toy->GetActorScale3D().ToString()),
		    FVector::Dist2D(Toy->GetActorLocation(), Car->GetActorLocation()) < 115. && FMath::Abs(Local.Z) < 100.);
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir() / TEXT("GardenDrive/landing.png"), false, false);
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, &Test]()
	{
		if (World->GetTimeSeconds() < Started + 5.8) return false;
		Test.TestTrue(TEXT("Player regains their pawn and movement"), PC->GetPawn() == Toy && Cast<ACameraActor>(PC->GetViewTarget()) && !Toy->IsMovementLocked());
		Test.TestTrue(TEXT("Dedicated garden level is visible"), State->ResultGarden && State->ResultGarden->IsStageVisible());
		const FVector FeetInGarden = State->ResultGarden->GetActorTransform().InverseTransformPosition(Toy->GetActorLocation()) -
		    FVector::UpVector * Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		Test.TestTrue(FString::Printf(TEXT("Dismounted toy stands on the visible sidewalk (%s)"), *FeetInGarden.ToString()),
		    FMath::Abs(FeetInGarden.Z) < 8. && Toy->GetCharacterMovement()->IsMovingOnGround());
		Test.TestTrue(TEXT("Dismounted toy settles near the first guest spot"),
		    FVector::Dist2D(Toy->GetActorLocation(), State->ResultGarden->GuestSpot(0).GetLocation()) < 25.f);
		if (const auto* Rider = Cast<ATBToyCharacter>(Toy))
			Test.TestTrue(TEXT("Landing restores the playable visual scale"), Rider->ToyVisual->GetRelativeScale3D().Equals(FVector(TBToyPresentation::SizeScale)));
		Test.TestEqual(TEXT("Dismount preserves the collision radius"), Toy->GetCapsuleComponent()->GetScaledCapsuleRadius(), CapsuleRadius);
		Test.TestTrue(TEXT("Dismounted toy is inside the fixed camera frame"), IsInsideShot(*PC, Toy->GetActorLocation()));
		Test.TestTrue(TEXT("Driver can start a wave during the ten-second window"), Toy->TryEmote(ETBEmoteKind::Wave));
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
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, &Test]()
	{
		if (World->GetTimeSeconds() < Started + 8.5)
		{
			// 固定カメラの範囲内で車の前を横切る。
			if (FVector::Dist2D(*Stand, Toy->GetActorLocation()) < 24.f)
				Toy->AddMovementInput(-PC->GetViewTarget()->GetActorRightVector(), .5f);
			return false;
		}
		Test.TestTrue(TEXT("The dismounted toy walks across the deck"), FVector::Dist2D(*Stand, Toy->GetActorLocation()) > 10.f);
		Test.TestTrue(TEXT("Walking does not move the camera"), Fixed->Equals(PC->GetViewTarget()->GetActorTransform(), .01f));
		return true;
	}));
	if (Recording)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, &Test]()
		{
			if (World->GetTimeSeconds() < Started + 12.) return false;
			const FVector Side = PC->GetViewTarget()->GetActorRightVector() * Toy->GetCapsuleComponent()->GetScaledCapsuleRadius();
			Test.TestTrue(TEXT("Walking leaves the whole toy in the celebration frame"),
				IsInsideShot(*PC, Toy->GetActorLocation() - Side) && IsInsideShot(*PC, Toy->GetActorLocation() + Side));
			Toy->TryEmote(ETBEmoteKind::Cheer);
			return true;
		}));
		WaitForRecordedResult(Test, State);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGardenStageTest, "ToonStory.GardenDrive.OnStage",
	EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGardenStageTest::RunTest(const FString&)
{
	// 配置済みの車と出口を使い、試合終了後は通常どおりロビーへ戻る。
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
	// 実際の対戦と同じく、門に着く前の点火中に歩道を読み込む。
	auto* Mode = World->GetAuthGameMode<ATBGameMode>();
	if (!Mode || !TestTrue(TEXT("Ignition preloads the front walk"), Mode->StartEscapePhase())) return false;
	const double Deadline = World->GetTimeSeconds() + FTBEscapeIgnition::Duration + 2.;
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
	{
		if (State->bEscapePhase)
		{
			CaptureSidewalkDrive(*this, World, State, PC, Toy, Car, Gate);
			return true;
		}
		if (World->GetTimeSeconds() < Deadline) return false;
		AddError(TEXT("Ignition did not finish before the sidewalk drive"));
		return true;
	}));
	return true;
}
static void CheckDoorImpactTransition(FAutomationTestBase& Test, ATBEntranceCamera& Shot)
{
	FVector Eye = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	float FOV = 0.f;
	const float End = TB::EntranceShot::PeekEnd;
	Test.TestFalse(TEXT("Joining after the door shuts skips the impact"), Shot.Pose(End, Eye, Look, FOV));
	Test.TestFalse(TEXT("An open door is silent"), Shot.Pose(End * .5f, Eye, Look, FOV));
	Test.TestTrue(TEXT("Crossing the impact between frames still signals it"), Shot.Pose(End, Eye, Look, FOV));
	Test.TestFalse(TEXT("A closed door does not signal another impact"), Shot.Pose(End, Eye, Look, FOV));
}

// 演出を隠し得る、当たり判定のない装飾も含めて実際のステージ目線で調べる。
static void CheckDemoDuckPath(FAutomationTestBase& Test, UWorld* World)
{
	const auto* Entrance = ATBHumanEntrance::Find(World);
	if (!Test.TestNotNull(TEXT("Demo entrance"), Entrance)) return;
	auto* Shot = World->SpawnActor<ATBEntranceCamera>();
	if (!Test.TestNotNull(TEXT("Duck path review camera"), Shot)) return;
	ON_SCOPE_EXIT { Shot->Destroy(); };
	Shot->Stage(*Entrance);
	const auto* Duck = Shot->FindComponentByClass<USkeletalMeshComponent>();
	const auto* Leaf = Cast<UStaticMeshComponent>(Shot->GetDefaultSubobjectByName(TEXT("MovingDoor")));
	if (!Duck || !Leaf) { Test.AddError(TEXT("Missing duck or door mesh")); return; }
	CheckDoorImpactTransition(Test, *Shot);
	TArray<const UStaticMeshComponent*> Solids;
	TSet<FPrimitiveComponentId> Hidden;
	Shot->HideOriginalDoor(Hidden);
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		const auto* Part = It->GetStaticMeshComponent();
		const FBox Box = Part->Bounds.GetBox();
		if (Part->IsVisible() && !Hidden.Contains(Part->GetPrimitiveSceneId()) &&
		    Box.ComputeSquaredDistanceToPoint(Entrance->GetActorLocation()) < FMath::Square(350.) &&
		    Box.Max.Z > Entrance->GetActorLocation().Z + 3.) Solids.Add(Part);
	}
	for (int32 Frame = 0; Frame <= 240; ++Frame)
	{
		FVector Eye = FVector::ZeroVector;
		FRotator View = FRotator::ZeroRotator;
		float FOV = 0.f;
		Shot->Pose(Frame / 60.f, Eye, View, FOV);
		const FBox Body = Duck->Bounds.GetBox();
		if (Body.Intersect(Leaf->Bounds.GetBox()))
		{
			Test.AddError(FString::Printf(TEXT("Duck %s intersects the swinging door %s at frame %d (entrance %s, camera %s)"),
			    *Body.ToString(), *Leaf->Bounds.GetBox().ToString(), Frame, *Entrance->GetActorLocation().ToString(), *Eye.ToString()));
			return;
		}
		bool Obscured = false;
		for (const auto* Part : Solids)
		{
			const FBox Box = Part->Bounds.GetBox();
			if (Body.Intersect(Box))
			{
				Test.AddError(FString::Printf(TEXT("Duck intersects %s at frame %d"), *Part->GetOwner()->GetName(), Frame));
				return;
			}
			Obscured |= FMath::LineBoxIntersection(Box, Eye, Body.GetCenter(), Body.GetCenter() - Eye);
		}
		if (Frame == 72 || Frame == 188)
		{
			for (int32 Corner = 0; Corner < 8; ++Corner)
			{
				const FVector Point(Corner & 1 ? Body.Max.X : Body.Min.X, Corner & 2 ? Body.Max.Y : Body.Min.Y,
				    Corner & 4 ? Body.Max.Z : Body.Min.Z);
				const bool BehindWall = Solids.ContainsByPredicate([&](const UStaticMeshComponent* Part) {
					return FMath::LineBoxIntersection(Part->Bounds.GetBox(), Eye, Point, Point - Eye);
				});
				if (!BehindWall) { Test.AddError(FString::Printf(TEXT("Duck silhouette exposed at rest, frame %d"), Frame)); return; }
			}
		}
		if (Frame == 132) Test.TestFalse(TEXT("Duck emerges clear of the jamb"), Obscured);
	}
}

#if WITH_EDITOR
// ボーンの原点ではなく、ぬいぐるみの左右の肩の内側の頂点を追う。
static void CheckBearShoulders(FAutomationTestBase& Test, ATBEntranceCamera& Shot, UPoseableMeshComponent& Bear)
{
	const auto* Data = Bear.GetSkinnedAsset()->GetResourceForRendering();
	auto* Weights = Bear.GetSkinWeightBuffer(0);
	if (!Data || Data->LODRenderData.IsEmpty() || !Weights) { Test.AddError(TEXT("Missing skinned bear shoulders")); return; }
	const auto& LOD = Data->LODRenderData[0];
	const auto& Positions = LOD.StaticVertexBuffers.PositionVertexBuffer;
	const FVector3f SeamTips[] = {FVector3f(.075f, .533f, 6.350f), FVector3f(.075f, -.422f, 6.350f)};
	TArray<int32> Vertices;
	for (const FVector3f& Tip : SeamTips)
	{
		for (uint32 V = 0; V < Positions.GetNumVertices(); ++V)
		{
			if (!Positions.VertexPosition(V).Equals(Tip, .01f)) continue;
			Vertices.Add(V);
			break;
		}
	}
	if (!Test.TestEqual(TEXT("Found both shoulder seams on the reference mesh"), Vertices.Num(), 2)) return;
	double MaxDrift = 0.;
	for (int32 Frame = 0; Frame < 240; ++Frame)
	{
		FVector Eye = FVector::ZeroVector;
		FRotator Look = FRotator::ZeroRotator;
		float FOV;
		Shot.Pose(Frame / 60.f, Eye, Look, FOV);
		Bear.RefreshBoneTransforms();
		TArray<FMatrix44f> Bones;
		Bear.GetCurrentRefToLocalMatrices(Bones, 0);
		for (const int32 V : Vertices)
		{
			const auto Posed = USkinnedMeshComponent::GetSkinnedVertexPosition(&Bear, V, LOD, *Weights, Bones);
			MaxDrift = FMath::Max(MaxDrift, (FVector(Posed - Positions.VertexPosition(V)) * Bear.GetComponentScale()).Size());
		}
	}
	Test.AddInfo(FString::Printf(TEXT("Shoulder seam drift over 240 poses: %.3f cm"), MaxDrift));
	Test.TestTrue(TEXT("Both sewn shoulders stay at their initial places on the torso"), MaxDrift < .05);
}

// ポーズを適用したメッシュを使い、頭のソケットだけでは分からない耳とふたの干渉も調べる。
static void CheckEntranceClearance(FAutomationTestBase& Test, ATBEntranceCamera& Shot, ATBHumanEntrance& Entrance,
	UPoseableMeshComponent& Bear, UStaticMeshComponent& Leaf)
{
	const auto* MeshData = Bear.GetSkinnedAsset()->GetResourceForRendering();
	if (!MeshData || MeshData->LODRenderData.IsEmpty()) { Test.AddError(TEXT("Missing bear render mesh")); return; }
	const auto& LOD = MeshData->LODRenderData[0];
	auto* Weights = Bear.GetSkinWeightBuffer(0);
	if (!Weights || !LOD.GetNumVertices()) { Test.AddError(TEXT("Missing bear vertices or skin weights")); return; }
	const FBox Door = Leaf.GetStaticMesh()->GetBoundingBox();
	const double GroundReference = Door.TransformBy(Leaf.GetComponentTransform()).Min.Z;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PeekFloor), true, &Entrance);
	for (TActorIterator<ATBCharacter> It(Shot.GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
	TMap<FIntPoint,double> Floor;
	double WorstDoor = 0., WorstFloor = 0., GripGap = 0., FootGap = 0.;
	int32 DoorFrame = 0, FloorFrame = 0;
	for (int32 Frame = 0; Frame < 240; ++Frame)
	{
		FVector Eye = FVector::ZeroVector;
		FRotator Look = FRotator::ZeroRotator;
		float FOV;
		Shot.Pose(Frame / 60.f, Eye, Look, FOV);
		if (!Bear.IsVisible()) continue;
		Bear.RefreshBoneTransforms();
		TArray<FMatrix44f> Bones;
		TArray<FVector3f> Vertices;
		Bear.GetCurrentRefToLocalMatrices(Bones, 0);
		USkinnedMeshComponent::ComputeSkinnedPositions(&Bear, Vertices, Bones, LOD, *Weights);
		FBox Envelope(ForceInit);
		double GapSquared = DBL_MAX;
		double Lowest = DBL_MAX;
		for (const FVector3f& Vertex : Vertices)
		{
			const FVector P = Bear.GetComponentTransform().TransformPosition(FVector(Vertex));
			const FVector Local = Leaf.GetComponentTransform().InverseTransformPosition(P);
			if (Frame >= 150 && Frame <= 168) GapSquared = FMath::Min(GapSquared, Door.ComputeSquaredDistanceToPoint(Local));
			Envelope += Local;
			if (P.Z > GroundReference + 15.) continue;
			const FIntPoint Cell(FMath::RoundToInt(P.X), FMath::RoundToInt(P.Y));
			if (!Floor.Contains(Cell))
			{
				FHitResult Hit;
				const FVector Top(Cell.X, Cell.Y, GroundReference + 18.);
				Floor.Add(Cell, Shot.GetWorld()->LineTraceSingleByChannel(Hit, Top, Top - FVector(0,0,120), ECC_Visibility, Query)
					? Hit.ImpactPoint.Z : -DBL_MAX);
			}
			const double Below = Floor[Cell] - P.Z;
			Lowest = FMath::Min(Lowest, -Below);
			if (Below > WorstFloor) { WorstFloor = Below; FloorFrame = Frame; }
		}
		// 投影した区間の重なりから、頂点の間をまたぐ三角形の貫通も調べる。
		const double Overlap = FMath::Min((Door.Max - Envelope.Min).GetMin(), (Envelope.Max - Door.Min).GetMin());
		if (Overlap > WorstDoor) { WorstDoor = Overlap; DoorFrame = Frame; }
		FootGap = FMath::Max(FootGap, Lowest);
		if (Frame >= 150 && Frame <= 168) GripGap = FMath::Max(GripGap, FMath::Sqrt(GapSquared));
	}
	Test.AddInfo(FString::Printf(TEXT("240 sampled poses: door depth %.2f cm, floor depth %.2f cm, grip gap %.2f cm, sole gap %.2f cm"), WorstDoor, WorstFloor, GripGap, FootGap));
	Test.TestTrue(TEXT("At least one sole stays close to its supporting surface"), FootGap < 2.5);
	Test.TestTrue(TEXT("Bear reaches the closing edge"), GripGap < 2.5);
	Test.TestTrue(FString::Printf(TEXT("Door clears the bear mesh (depth %.2f cm at frame %d/60)"), WorstDoor, DoorFrame), WorstDoor < UE_KINDA_SMALL_NUMBER);
	Test.TestTrue(FString::Printf(TEXT("Floor clears the bear mesh (depth %.2f cm at frame %d/60)"), WorstFloor, FloorFrame), WorstFloor < UE_KINDA_SMALL_NUMBER);
}
#endif

static void CheckBearClosesDoor(FAutomationTestBase& Test, UWorld* World)
{
	auto* Entrance = ATBHumanEntrance::Find(World);
	if (!Test.TestNotNull(TEXT("House entrance"), Entrance)) return;
	auto* Shot = World->SpawnActor<ATBEntranceCamera>();
	if (!Test.TestNotNull(TEXT("Bear shot"), Shot)) return;
	ON_SCOPE_EXIT { Shot->Destroy(); };
	Shot->Stage(*Entrance);
	auto* Bear = Shot->FindComponentByClass<USkinnedMeshComponent>();
	auto* Leaf = Cast<UStaticMeshComponent>(Shot->GetDefaultSubobjectByName(TEXT("MovingDoor")));
	if (!Bear || !Leaf || Bear->GetBoneIndex(TEXT("arm_L")) == INDEX_NONE) { Test.AddError(TEXT("Missing bear arm or house door")); return; }
	CheckDoorImpactTransition(Test, *Shot);
	FVector Eye = FVector::ZeroVector;
	FRotator Look = FRotator::ZeroRotator;
	float FOV = 0.f;
	Shot->Pose(0.f, Eye, Look, FOV);
	const FQuat ClosedRotation = Leaf->GetComponentQuat();
	const FBox Bounds = Leaf->GetStaticMesh()->GetBoundingBox();
	double PreviousAngle = 180.;
	double OpenAngle = 0., LoadedAngle = 0.;
	for (float Time : {2.48f, 2.75f, 3.02f, 3.2f})
	{
		Shot->Pose(Time, Eye, Look, FOV);
		// 屋根裏のふたを含め、各戸板の蝶番と反対側の縁で測る。
		const double FreeY = Bounds.GetCenter().Y > 0. ? Bounds.Max.Y : Bounds.Min.Y;
		const auto EdgeDistance = [&](FName Bone)
		{
			const FVector Arm = Leaf->GetComponentTransform().InverseTransformPosition(Bear->GetSocketLocation(Bone));
			return Entrance->StairwellExtent.IsNearlyZero()
			    ? FVector2D(Arm.X - Bounds.GetCenter().X, Arm.Y - FreeY).Size()
			    : FVector2D(Arm.Y - Bounds.Min.Y, Arm.Z - Bounds.Min.Z).Size();
		};
		if (Time <= 3.02f || !TBLobbySettings::IsResidentialStage(TBLobbySettings::StageIndex(World)))
			Test.TestTrue(TEXT("A paw stays within reach of the moving edge"), FMath::Min(EdgeDistance(TEXT("arm_L")), EdgeDistance(TEXT("arm_R"))) < 14.);
		if (Time == 2.48f && TBLobbySettings::IsResidentialStage(TBLobbySettings::StageIndex(World)))
		{
			FCollisionQueryParams Query(SCENE_QUERY_STAT(BearPeekSightline), true, Entrance);
			for (TActorIterator<ATBCharacter> It(World); It; ++It) Query.AddIgnoredActor(*It);
			FHitResult Blocker;
			if (World->LineTraceSingleByChannel(Blocker, Eye, Bear->GetSocketLocation(TEXT("head")), ECC_Visibility, Query))
				Test.AddError(FString::Printf(TEXT("Peek obscured by %s"), *GetNameSafe(Blocker.GetActor())));
		}
		const double Angle = FMath::RadiansToDegrees(ClosedRotation.AngularDistance(Leaf->GetComponentQuat()));
		if (Time == 2.48f) OpenAngle = Angle;
		if (Time == 3.2f) LoadedAngle = Angle;
		Test.TestTrue(TEXT("Door swings toward its frame during the push"), Angle < PreviousAngle);
		PreviousAngle = Angle;
	}
	Test.TestTrue(TEXT("Bear takes the weight before the fast shove"), LoadedAngle > .75 * OpenAngle);
	Shot->Pose(3.56f, Eye, Look, FOV);
	const double BeforeImpact = FMath::RadiansToDegrees(ClosedRotation.AngularDistance(Leaf->GetComponentQuat()));
	Test.TestTrue(TEXT("Door accelerates into the frame"), BeforeImpact > .18 * OpenAngle && BeforeImpact < .45 * OpenAngle);
	Shot->Pose(3.68f, Eye, Look, FOV);
	Test.TestTrue(TEXT("House door shuts completely"), Leaf->GetComponentQuat().Equals(ClosedRotation, .001));
#if WITH_EDITOR
	CheckBearShoulders(Test, *Shot, *CastChecked<UPoseableMeshComponent>(Bear));
	if (TBLobbySettings::IsResidentialStage(TBLobbySettings::StageIndex(World)))
		CheckEntranceClearance(Test, *Shot, *Entrance, *CastChecked<UPoseableMeshComponent>(Bear), *Leaf);
#endif
}
static int32 CountDoorSounds(UWorld& World, const USoundBase& Sound)
{
	const FAudioDeviceHandle Device = World.GetAudioDevice();
	if (!Device) return INDEX_NONE;
	int32 Count = 0;
	FAudioThread::RunCommandOnAudioThread([&]
	{
		for (const FActiveSound* Active : Device->GetActiveSounds())
			if (Active->GetSound() == &Sound) ++Count;
	});
	FAudioCommandFence Fence;
	Fence.BeginFence();
	Fence.Wait();
	return Count;
}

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
	auto* Viewport = World->GetGameViewport();
	if (!First || !Mode || !State || !Viewport) return false;
	auto Players = MakeShared<FReviewPlayers>(*Viewport);
	auto* Second = Players->Add();
	auto* Toy = Players->Add();
	if (!Second || !Toy) return false;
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
	Mode->StartRound(First, .6f);
	if (!TestTrue(FString(TEXT("A normal authored entrance starts: ")) + State->Reason, State->IsPreparing())) return false;
	const auto At = State->HidePreparation.StartsAt;
	if (TBLobbySettings::StageIndex(World) == TBLobbySettings::DemoStageId) CheckDemoDuckPath(*this, World);
	else CheckBearClosesDoor(*this, World);
	const bool Recording = RecordStageReel(World, 12.3f);
	if (Recording) Viewport->SetForceDisableSplitscreen(true);
	UE_LOG(LogTemp, Display, TEXT("FrontDoorReview begins"));
	if (FParse::Param(FCommandLine::Get(), TEXT("PeekAudioReview")))
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
		{
			if (!First->IsShowingEntranceApproach() || !Second->IsShowingEntranceApproach())
			{
				if (State->IsPreparing()) return false;
				AddError(TEXT("Both humans must reach the entrance before preparation ends"));
				return true;
			}
			const auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(World->GetGameInstance());
			const bool Audible = !Audio || Audio->GetCategoryVolume(ETBAudioCategory::Effects) > 0.f;
			const auto* Clip = GetDefault<UTBAudioSettings>()->Sounds.Find(ETBSoundEvent::EntrancePeek);
			const auto* Sound = Clip ? Clip->Sound.LoadSynchronous() : nullptr;
			if (!TestNotNull(TEXT("Entrance foley exists"), Sound)) return true;
			if (State->GetServerWorldTimeSeconds() < At)
			{
				TestEqual(TEXT("The entrance remains silent before preparation starts"), CountDoorSounds(*World, *Sound), 0);
				return false;
			}
			if (State->GetServerWorldTimeSeconds() < At + .15) return false;
			TestEqual(TEXT("Two local humans hear one entrance foley"), CountDoorSounds(*World, *Sound), Audible ? 1 : 0);
			return true;
		}));
	}
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
	{
		if (State->GetServerWorldTimeSeconds() < At + 2.f) return false;
		TestTrue(TEXT("Humans share the approach"), First->IsShowingEntranceApproach() && Second->IsShowingEntranceApproach());
		TestFalse(TEXT("Toy never uses the human entrance shot"), Toy->IsShowingEntranceApproach());
		for (auto* Human : {First, Second})
		{
			TSet<FPrimitiveComponentId> Hidden;
			Human->BuildHiddenComponentList(Human->GetViewTarget()->GetActorLocation(), Hidden);
			for (const auto* Other : {First, Second})
				TestTrue(TEXT("Both humans stay hidden in each entrance view"),
				    Hidden.Contains(Other->GetPawn<ATBCharacter>()->GetCapsuleComponent()->GetPrimitiveSceneId()));
			auto* Shot = Cast<ATBEntranceCamera>(Human->GetViewTarget());
			const auto* FeaturedToy = Shot ? Shot->FindComponentByClass<USkinnedMeshComponent>() : nullptr;
			TestTrue(TEXT("A view-private live toy performs at each human door"), FeaturedToy && FeaturedToy->GetSkinnedAsset() && FeaturedToy->bOnlyOwnerSee);
			if (FeaturedToy && TBLobbySettings::StageIndex(World) == TBLobbySettings::DemoStageId)
			{
				const auto* Fill = Shot->FindComponentByClass<UPointLightComponent>();
				const auto* Leaf = Cast<UStaticMeshComponent>(Shot->GetDefaultSubobjectByName(TEXT("MovingDoor")));
				const auto* Pawn = Toy->GetPawn<ATBToyCharacter>();
				const auto* Duck = Pawn ? Pawn->ToyCatalogue.FindByPredicate([](const TSubclassOf<AActor>& Class)
				{
					return Class && Class->GetName() == TEXT("BP_Duck_Realistic_C");
				}) : nullptr;
				const auto* Model = Duck ? AActor::GetActorClassDefaultComponent<USkeletalMeshComponent>(*Duck) : nullptr;
				TestTrue(TEXT("Peek uses the playable duck mesh, materials and size"), Model && Model->GetSkeletalMeshAsset() &&
				    FeaturedToy->GetSkinnedAsset() == Model->GetSkeletalMeshAsset() &&
				    FeaturedToy->GetMaterials() == Model->GetMaterials() &&
				    FeaturedToy->GetComponentScale().Equals(Model->GetRelativeScale3D() * TBToyPresentation::SizeScale));
				TestTrue(TEXT("Demo peek uses room lighting only"), !Fill || !Fill->IsVisible());
				TestTrue(TEXT("Peeking toy clears the open door"), FeaturedToy->IsVisible() && Leaf &&
				    !FeaturedToy->Bounds.GetBox().Intersect(Leaf->Bounds.GetBox()));
			}
		}
		TestTrue(TEXT("Toy keeps its own camera"), Toy->GetViewTarget() == Toy->GetPawn());
		TestTrue(TEXT("Same pose for both humans at the peek"), First->GetViewTarget()->GetActorTransform().Equals(Second->GetViewTarget()->GetActorTransform(),.1));
		FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("GardenDrive/peek-shared.png"),false,false);
		return true;
	}));
	if (TBLobbySettings::StageIndex(World) == TBLobbySettings::DemoStageId)
	{
		ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=,this]()
		{
			if (State->GetServerWorldTimeSeconds() < At + 3.15f) return false;
			const auto* Shot = Cast<ATBEntranceCamera>(First->GetViewTarget());
			const auto* FeaturedToy = Shot ? Shot->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
			TestTrue(TEXT("Jamb occlusion uses a live mesh until the door shuts"), FeaturedToy && FeaturedToy->IsVisible());
			return true;
		}));
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("PeekAudioReview")))
	{
		const auto* Clip = GetDefault<UTBAudioSettings>()->Sounds.Find(ETBSoundEvent::EntranceDoor);
		const auto* Sound = Clip ? Clip->Sound.LoadSynchronous() : nullptr;
		if (!TestNotNull(TEXT("The entrance door impact is available"), Sound)) return false;
		const auto* Entrance = ATBHumanEntrance::Find(World);
		if (!TestNotNull(TEXT("The stage has a door"), Entrance)) return false;
		const FQuat Closed = (Entrance->ClosedDoorTransform * Entrance->GetActorTransform()).GetRotation();
		const auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(World->GetGameInstance());
		if (!TestNotNull(TEXT("The local sound mix is available"), Audio)) return false;
		const float Volume = Audio->GetCategoryVolume(ETBAudioCategory::Effects);
		AddInfo(FString::Printf(TEXT("Door effect volume: %.3f"), Volume));
		for (const bool bAfterImpact : {false, true})
		{
			ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]()
			{
				auto* Shot = Cast<ATBEntranceCamera>(First->GetViewTarget());
				const auto* Leaf = Shot ? Cast<UStaticMeshComponent>(Shot->GetDefaultSubobjectByName(TEXT("MovingDoor"))) : nullptr;
				if (!TestNotNull(TEXT("The human sees the moving door"), Leaf)) return true;
				const double Angle = FMath::RadiansToDegrees(Closed.AngularDistance(Leaf->GetComponentQuat()));
				const bool bClosed = Angle < .001;
				if ((bAfterImpact ? !bClosed : Angle > 12.) && State->IsPreparing()) return false;
				TestEqual(TEXT("Impact coincides with the leaf reaching the frame"), bClosed, bAfterImpact);
				TestEqual(TEXT("Door impact voices on the shared output"), CountDoorSounds(*World, *Sound),
				    bAfterImpact && Volume > 0.f ? 1 : 0);
				TestTrue(TEXT("The impact belongs to the humans' entrance shot"),
				    First->IsShowingEntranceApproach() && Second->IsShowingEntranceApproach() && !Toy->IsShowingEntranceApproach());
				return true;
			}));
		}
	}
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
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Players]() { Players->Restore(); return true; }));
	return true;
}

// 観戦者1人と別々に操作する人間2人で、全員収納の勝利を確認する。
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
	auto* Viewport = World->GetGameViewport();
	if (!Witness || !State || !Viewport) return false;
	auto Players = MakeShared<FReviewPlayers>(*Viewport);
	auto* Left = Players->Add();
	auto* Right = Players->Add();
	if (!Left || !Right) return false;
	Viewport->SetForceDisableSplitscreen(true);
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
	CheckLightsAtVictory(*this, World, [Mode] { Mode->CheckWin(); });
	if (!TestEqual(TEXT("Last toy selects the tidy room"), State->ResultStyle, ETBResultStyle::TidyRoom)) return false;
	TestTrue(TEXT("Eight second pan and ten seconds of play"), FMath::IsNearlyEqual(State->EndTime - State->ResultStartTime, 18., .01));
	TestTrue(TEXT("Humans wait for the pan"), Left->GetPawn<ATBCharacter>()->IsMovementLocked());
	const auto Parked = MakeShared<FTransform>();
	const auto CheckedAudio = MakeShared<bool>(false);
	const auto LastPackedCount = MakeShared<int32>(INDEX_NONE);
	const double Start = World->GetTimeSeconds();
	auto Beats = MakeShared<int32>(0);
	const bool Recording = RecordResultReel(State);
	const FVector LeftStart = Left->GetPawn()->GetActorLocation();
	const FVector RightStart = Right->GetPawn()->GetActorLocation();
	const bool DemoRoom = TBLobbySettings::StageIndex(World) == TBLobbySettings::DemoStageId;
	const int32 StageId = TBLobbySettings::StageIndex(World);
	const bool TowardRug = StageId == TBLobbySettings::MapleHouseStageId || StageId == TBLobbySettings::MapleAtticStageId;
	const FVector LeftMark = State->ResultShot.TransformPosition(TowardRug ? FVector(-103, 70, 0) : DemoRoom ? FVector(-125, -73, 0) : FVector(-152, -108, 0));
	const FVector RightMark = State->ResultShot.TransformPosition(TowardRug ? FVector(102, 85, 0) : DemoRoom ? FVector(99, 84, 0) : FVector(88, -117, 0));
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
		const auto& Props = State->TidyProps();
		int32 PackedCount = 0;
		while (PackedCount < Props.Num() && State->ResultElapsed() >= TB::TidyShot::PropTime(PackedCount)) ++PackedCount;
		if (*LastPackedCount != PackedCount || (T >= 11.35 && *Beats == 1))
		{
			TSet<FPrimitiveComponentId> Hidden;
			Witness->BuildHiddenComponentList(Witness->GetViewTarget()->GetActorLocation(), Hidden);
			TestEqual(TEXT("Three authored props take part in the pan"), Props.Num(), 3);
			for (int32 I = 0; I < Props.Num(); ++I)
				if (const auto* Prop = Props[I].Get(); TestNotNull(TEXT("Authored tidy prop"), Prop))
					TestEqual(TEXT("Prop disappears on its own beat"), Hidden.Contains(Prop->GetStaticMeshComponent()->GetPrimitiveSceneId()), I < PackedCount);
			*LastPackedCount = PackedCount;
		}
		if (T>1. && *Beats==0){ FScreenshotRequest::RequestScreenshot(FPaths::ProjectSavedDir()/TEXT("GardenDrive/tidy-room.png"),false,false);++*Beats; }
		// 検証専用の2つの経路を、実際の移動と当たり判定を使って歩かせる。
		auto WalkTo = [](ATBController* PC, const FVector& Target)
		{
			auto* Human = PC->GetPawn<ATBCharacter>();
			const FVector Offset = Target - Human->GetActorLocation();
			if (Human->IsMovementLocked() || Offset.SizeSquared2D() < FMath::Square(10.f)) return;
			const FVector Direction = Offset.GetSafeNormal2D();
			PC->SetControlRotation(Direction.Rotation());
			Human->AddMovementInput(Direction, .42f);
		};
		if (T >= 8.05 && T < 10.9) WalkTo(Left, LeftMark);
		if (T >= 8.55 && T < 11.25) WalkTo(Right, RightMark);
		if (T >= 11.35 && *Beats == 1)
		{
			TestTrue(TEXT("First human walks away from the rug"), FVector::Dist2D(LeftStart, Left->GetPawn()->GetActorLocation()) > 65.);
			TestTrue(TEXT("Second human chooses a different spot"), FVector::Dist2D(RightStart, Right->GetPawn()->GetActorLocation()) > 65.);
			for (auto* PC : {Left, Right})
				PC->SetControlRotation((Eye - PC->GetPawn()->GetActorLocation()).GetSafeNormal2D().Rotation());
			TestTrue(TEXT("Both players share the parked camera"), Parked->Equals(Left->GetViewTarget()->GetActorTransform(), .01) &&
			    Parked->Equals(Right->GetViewTarget()->GetActorTransform(), .01));
			for (auto* PC : {Left, Right})
			{
				const FVector Subject = PC->GetPawn()->GetActorLocation();
				TestTrue(TEXT("Moving winner stays inside the spectator's frame"), IsInsideShot(*Witness, Subject));
				FCollisionQueryParams Query(SCENE_QUERY_STAT(TidyWinnerVisible), false, PC->GetPawn());
				for (auto* Player : {Witness, Left, Right}) Query.AddIgnoredActor(Player->GetPawn());
				FHitResult Blocker;
				if (World->LineTraceSingleByChannel(Blocker, Eye, Subject, ECC_Visibility, Query))
					AddError(FString::Printf(TEXT("Winner at %s hidden by %s from %s"), *Subject.ToString(), *GetNameSafe(Blocker.GetActor()), *Eye.ToString()));
			}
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
		if (T >= 13.55 && T < 15.7) WalkTo(Left, State->ResultShot.TransformPosition(FVector(-51, -62, 0)));
		if (T >= 14.05 && T < 16.15) WalkTo(Right, State->ResultShot.TransformPosition(FVector(32, -13, 0)));
		if (T >= 16.2 && *Beats == 3)
		{
			for (auto* PC : {Left, Right})
				PC->SetControlRotation((Eye - PC->GetPawn()->GetActorLocation()).GetSafeNormal2D().Rotation());
			Left->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Dance);
			Right->GetPawn<ATBCharacter>()->TryEmote(ETBEmoteKind::Wave);
			++*Beats;
		}
		return T > 17.85;
	}));
	if (Recording) WaitForRecordedResult(*this, State);
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Players]() { Players->Restore(); return true; }));
	return true;
}


#endif
