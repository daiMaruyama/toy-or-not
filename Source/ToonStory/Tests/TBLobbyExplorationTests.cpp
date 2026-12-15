// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Character/TBCharacter.h"
#include "Character/TBToyPresentation.h"
#include "Core/TBController.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "UI/TBHUD.h"
#include "UI/TBGuideRow.h"
#include "Input/TBKeyLabels.h"
#include "Input/TBInputSettings.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Misc/ScopeExit.h"
#include "Framework/Application/SlateApplication.h"
#include "Tests/AutomationCommon.h"

struct FTBGamepadEmoteCheck
{
	static void Run(FAutomationTestBase& Test, ATBHUD& HUD, ATBCharacter& Pawn)
	{
		const float Hold = GetDefault<UTBInputSettings>()->EmoteHoldSeconds;
		auto Frame = [&](float Seconds, float Y, bool Released)
		{
			FTBGuideView View;
			View.bHidden = true;
			View.Emotes = {{TEXT(""), TEXT("手ふり"), false, false, TB::Keys::EmoteWave},
			               {TEXT(""), TEXT("よろこび"), false, false, TB::Keys::EmoteCheer}};
			HUD.GamepadEmotes.Update(Pawn, View.Emotes, Seconds, Y, Released);
			HUD.ShowEmoteHints(View);
			return View;
		};
		Frame(Hold * .5f, 0, false);
		Frame(0, 0, true);
		Test.TestFalse(TEXT("短押しで候補を開かない"), HUD.IsChoosingEmote());
		FTBEmoteSample Sample;
		Test.TestFalse(TEXT("短押しで再生しない"), Pawn.GetEmoteSample(Sample));
		Frame(Hold, 0, false);
		Test.TestTrue(TEXT("戻るでエモートを取り消す"), HUD.HandleGamepadShortcut(EKeys::Gamepad_FaceButton_Right));
		Frame(Hold, -1, false);
		Test.TestFalse(TEXT("押したままでは再度開かない"), HUD.IsChoosingEmote());
		Frame(0, 0, true);
		Test.TestFalse(TEXT("取り消した候補を再生しない"), Pawn.GetEmoteSample(Sample));
		Test.TestFalse(TEXT("長押しで折り畳んだガイドにも候補を出す"), Frame(Hold, 0, false).bHidden);
		Test.TestTrue(TEXT("先頭の候補を選択"), HUD.GamepadEmotes.Selection() == 0);
		Frame(Hold, -1, false);
		Frame(Hold, -1, false);
		Test.TestTrue(TEXT("スティックを倒したままでも1候補だけ進む"), HUD.GamepadEmotes.Selection() == 1);
		Frame(0, 0, true);
		Test.TestTrue(TEXT("離したときに選んだエモートが始まる"), Pawn.GetEmoteSample(Sample) && Sample.Kind == ETBEmoteKind::Cheer);
		Test.TestFalse(TEXT("再生後に候補を閉じる"), HUD.IsChoosingEmote());
		Frame(Hold, 0, false);
		HUD.HandleGamepadShortcut(EKeys::Gamepad_FaceButton_Top);
		Frame(0, 0, true);
		Test.TestTrue(TEXT("隠しダンスが通常候補で上書きされない"), Pawn.GetEmoteSample(Sample) && Sample.Kind == ETBEmoteKind::WildDance);
	}
};

// 描画中の HUD まで実際に入力を流す。テスト用に長押し時間や候補を上書きしない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBPadHoldTest, "ToonStory.Lobby.GamepadHold",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBPadHoldTest::RunTest(const FString&)
{
	if (!FApp::CanEverRender()) { AddInfo(TEXT("候補の描画確認には描画ありの TB_Lobby を使う")); return true; }
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	if (!PC || !PC->GetHUD<ATBHUD>() || !FSlateApplication::IsInitialized()) return false;
	const bool bPad = TB::UsingGamepad();
	const FKeyEvent Hold(EKeys::Gamepad_DPad_Up, FModifierKeysState(), 0, false, 0, 0);
	auto& Slate = FSlateApplication::Get();
	Slate.SetAllUserFocusToGameViewport();
	Slate.ProcessKeyDownEvent(Hold);
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(GetDefault<UTBInputSettings>()->EmoteHoldSeconds + .3f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, Hold, bPad, Weak = TWeakObjectPtr<ATBHUD>(PC->GetHUD<ATBHUD>())]
	{
		auto& App = FSlateApplication::Get();
		TestTrue(TEXT("十字キー上の長押しで候補が開く"), Weak.IsValid() && Weak->IsChoosingEmote());
		const FKeyEvent Back(EKeys::Gamepad_FaceButton_Right, FModifierKeysState(), 0, false, 0, 0);
		App.ProcessKeyDownEvent(Back);
		App.ProcessKeyUpEvent(Back);
		TestTrue(TEXT("戻るで長押し中の候補が閉じる"), Weak.IsValid() && !Weak->IsChoosingEmote());
		App.ProcessKeyUpEvent(Hold);
		TB::NoteInputDevice(bPad, INPUTDEVICEID_NONE);
		return true;
	}));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBLobbyExplorationTest, "ToonStory.Lobby.Exploration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBLobbyExplorationTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game && Context.World() && Context.World()->GetNetMode() == NM_Standalone) World = Context.World();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	auto* Pawn = PC ? PC->GetPawn<ATBCharacter>() : nullptr;
	auto* Info = PC ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
	auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	auto* HUD = PC ? Cast<ATBHUD>(PC->GetHUD()) : nullptr;
	if (!Pawn || !Info || !State || !HUD || !PC->HasAuthority()) return false;
	const auto OldPhase = State->Phase; const auto OldTeam = Info->Team;
	const auto OldPreparation = State->HidePreparation; const auto OldEnd = State->EndTime;
	const bool OldPending = State->bTravelPending;
	const FTransform OldTransform = Pawn->GetActorTransform();
	const bool OldSettings = HUD->IsLobbySettingsOpen();
	auto* Floor = World->SpawnActor<AActor>();
	auto* Surface = NewObject<UBoxComponent>(Floor);
	Floor->SetRootComponent(Surface); Surface->SetBoxExtent(FVector(500, 500, 10));
	Surface->SetCollisionProfileName(TEXT("BlockAll")); Surface->RegisterComponent();
	Floor->SetActorLocation(FVector(16000, 0, 1900));
	ON_SCOPE_EXIT
	{
		PC->CloseChat(); State->Phase = ETBPhase::Results; Pawn->Tick(0);
		State->Phase = OldPhase; State->HidePreparation = OldPreparation; State->EndTime = OldEnd;
		State->bTravelPending = OldPending; Info->Team = OldTeam;
		HUD->NotifyHitBoxClick(OldSettings ? TEXT("OpenSettings") : TEXT("CloseSettings"));
		Pawn->SetActorTransform(OldTransform); Pawn->ApplyState(); PC->PlayerTick(0); Floor->Destroy();
	};
	State->Phase = ETBPhase::Lobby; State->HidePreparation = FTBHidePreparation(); State->EndTime = 0;
	State->bTravelPending = false; Info->Team = ETBTeam::None; Pawn->ApplyState();
	Pawn->SetActorLocation(FVector(16000, 0, 1910 + Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15));
	auto* Movement = Pawn->GetCharacterMovement(); Movement->SetMovementMode(MOVE_Walking);
	HUD->NotifyHitBoxClick(TEXT("CloseSettings")); PC->PlayerTick(0);
	TestFalse(TEXT("Host can move in lobby without a panel"), PC->IsMoveInputIgnored());
	TestFalse(TEXT("Host can look in lobby without a panel"), PC->IsLookInputIgnored());
	TestTrue(TEXT("Visible lobby actions accept pointer clicks while the host can move"),
	    PC->bShowMouseCursor && PC->bEnableClickEvents);
	AActor* LobbyCamera = PC->GetViewTarget();
	TestTrue(TEXT("Lobby exploration uses the fixed camera"), LobbyCamera && LobbyCamera->ActorHasTag(TEXT("TBLobbyCamera")));
	const FVector Before = Pawn->GetActorLocation();
	Pawn->AddMovementInput(FVector::ForwardVector, 1);
	Movement->TickComponent(.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Lobby movement changes the host position"), Pawn->GetActorLocation().X > Before.X + 1);
	Movement->StopMovementImmediately(); Movement->SetMovementMode(MOVE_Walking);
	TestTrue(TEXT("Unassigned lobby character supports emotes"), Pawn->CanRequestEmote());
	FTBGamepadEmoteCheck::Run(*this, *HUD, *Pawn);
	TestTrue(TEXT("Lobby emote starts with no match countdown"), Pawn->RequestEmote(ETBEmoteKind::Wave));
	FTBEmoteSample Sample;
	TestTrue(TEXT("Lobby emote produces a presentation sample"), Pawn->GetEmoteSample(Sample));
	Pawn->Emote.StartsAt -= .5; Pawn->Emote.EndsAt -= .5;
	FTBEmotePose Pose;
	TBToyPresentation::BuildEmotePose(Pawn->GetMesh(), Pawn, Pose);
	TestFalse(TEXT("Unassigned lobby model has visible emote bone offsets"), Pose.Bones.IsEmpty());
	State->Phase = ETBPhase::Playing;
	PC->PlayerTick(0);
	TestFalse(TEXT("Entering play releases the lobby pointer"), PC->bShowMouseCursor || PC->bEnableClickEvents);
	TestFalse(TEXT("Lobby snapshot cannot replay after match start"), Pawn->GetEmoteSample(Sample));
	State->Phase = ETBPhase::Lobby;
	State->bTravelPending = true; Pawn->ApplyState(); PC->PlayerTick(0);
	TestTrue(TEXT("Pending travel blocks movement"), PC->IsMoveInputIgnored());
	TestFalse(TEXT("Pending travel invalidates lobby emote"), Pawn->GetEmoteSample(Sample));
	Pawn->Tick(0); State->bTravelPending = false; Pawn->ApplyState(); PC->PlayerTick(0);
	PC->ToggleLeaveMenu(); PC->PlayerTick(0);
	TestTrue(TEXT("Escape opens lobby settings"), HUD->IsLobbySettingsOpen());
	TestTrue(TEXT("Settings blocks movement and look"), PC->IsMoveInputIgnored() && PC->IsLookInputIgnored());
	PC->ToggleLeaveMenu(); PC->PlayerTick(0);
	TestFalse(TEXT("Closing settings releases input lock"), PC->IsMoveInputIgnored() || PC->IsLookInputIgnored());
	PC->OpenChat(); PC->PlayerTick(0);
	TestTrue(TEXT("Chat opens and blocks movement"), PC->IsChatOpen() && PC->IsMoveInputIgnored());
	TestTrue(TEXT("Chat keeps the lobby camera"), PC->GetViewTarget() == LobbyCamera);
	PC->CloseChat(); PC->PlayerTick(0);
	TestFalse(TEXT("Closing chat releases input lock"), PC->IsMoveInputIgnored() || PC->IsLookInputIgnored());
	return true;
}
#endif
