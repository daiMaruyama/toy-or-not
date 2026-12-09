// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Character/TBToyCharacter.h"
#include "Components/StaticMeshComponent.h"
#include "Core/TBController.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "Tests/TBTestMatch.h"
#include "Tests/AutomationCommon.h"
#include "UnrealClient.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHandsCameraTest, "ToonStory.Character.FirstPersonHands",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTBHandsCameraTest::RunTest(const FString&)
{
	UWorld* World = AutomationCommon::GetAnyGameWorld();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	auto* Toy = PC ? PC->GetPawn<ATBToyCharacter>() : nullptr;
	auto* Info = Toy ? Toy->TBPS() : nullptr;
	auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	auto* Mode = World ? World->GetAuthGameMode() : nullptr;
	if (!Info || !State || !Mode || World->GetNetMode() != NM_Standalone)
	{
		AddError(TEXT("Start a standalone game on Arena with its local player."));
		return false;
	}

	const int32 Teddy = Toy->ToyCatalogue.IndexOfByPredicate([](const TSubclassOf<AActor>& Look)
	{
		return Look && Look->GetName() == TEXT("BP_TeddyBear_Realistic_C");
	});
	auto* Kid = LoadClass<AActor>(nullptr, TEXT("/Game/MetaHumans/Kid04/Wardrobe/FloralDress/BP_Kid04_MotionFloralDress.BP_Kid04_MotionFloralDress_C"));
	if (!TestTrue(TEXT("Both prototype appearances are available"), Teddy != INDEX_NONE && Kid)) return false;

	const ETBTeam OldTeam = Info->Team;
	const ETBToyState OldState = Info->ToyState;
	const auto OldLook = Info->HumanAppearance;
	const int32 OldToy = Toy->SelectedToyIndex;
	const bool OldTick = Mode->IsActorTickEnabled();
	const auto OldView = TWeakObjectPtr<AActor>(PC->GetViewTarget());
	const uint32 OldRound = State->HidePreparation.Round;
	TSharedPtr<TBTest::FPlayingScope> Playing = MakeShared<TBTest::FPlayingScope>(*State, State->GetServerWorldTimeSeconds() + 120);
	State->HidePreparation.Round = OldRound + 1;
	Mode->SetActorTickEnabled(false);
	PC->SetViewTarget(Toy);
	Info->ToyState = ETBToyState::Free;
	Info->Team = ETBTeam::Human;
	PC->ClientPreparationRole(State->HidePreparation.Round, Info->Team);
	Info->HumanAppearance = Kid;
	Toy->ApplyState();

	const bool Capture = FParse::Param(FCommandLine::Get(), TEXT("CaptureFirstPersonHands"));
	auto Check = [this, Toy, PC, Capture](const TCHAR* Mesh, const TCHAR* Filename)
	{
		FMinimalViewInfo View;
		Toy->CalcCamera(0.f, View);
		auto* Component = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonHands"));
		if (!TestNotNull(TEXT("Local view creates its mesh"), Component)) return;
		TestTrue(TEXT("Mesh matches the player's appearance"), Component->GetStaticMesh() && Component->GetStaticMesh()->GetName() == Mesh);
		TestTrue(TEXT("Visible only to owner"), Component->bOnlyOwnerSee);
		TestTrue(TEXT("Camera uses first-person rendering"), View.bUseFirstPersonParameters);
		TestTrue(TEXT("Player sees the pawn after the round entrance"), PC->GetViewTarget() == Toy && !PC->ShouldHidePreparationView());
		TestTrue(TEXT("Capture and collision excluded"), Component->bHiddenInSceneCapture && Component->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
		if (Capture) FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("HandsReview") / Filename), false, false);
	};
	auto AwaitHands = [Toy, Check](const TCHAR* Name, const TCHAR* Filename)
	{
		return [Toy, Check, Name, Filename, Start = -1.]() mutable
		{
			const double Now = FPlatformTime::Seconds();
			if (Start < 0.) Start = Now;
			const auto* Hands = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonHands"));
			const bool Ready = Hands && Hands->GetStaticMesh() && Hands->GetStaticMesh()->GetName() == Name;
			if (!Ready && Now - Start < 10.) return false;
			Check(Name, Filename);
			return true;
		};
	};
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(Capture ? 2.f : .05f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(AwaitHands(TEXT("SM_Kid04Hands"), TEXT("Human.png"))));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(Capture ? 1.f : .05f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([Info, Toy, Teddy, PC, State]
	{
		Info->Team = ETBTeam::Toy;
		PC->ClientPreparationRole(State->HidePreparation.Round, Info->Team);
		Toy->SelectedToyIndex = Teddy;
		Toy->ApplyState();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(Capture ? 2.f : .05f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(AwaitHands(TEXT("SM_TeddyPaws"), TEXT("Toy.png"))));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(Capture ? 1.f : .05f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this, RestDeadline = -1.]() mutable
	{
		auto* Left = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonHands"));
		auto* Right = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonRightHand"));
		const bool bResting = Toy->GetVelocity().IsNearlyZero() && Left && Right && !Left->IsVisible() && !Right->IsVisible();
		// Switching from a human capsule to a toy can leave the pawn briefly airborne.
		if (RestDeadline < 0.) RestDeadline = FPlatformTime::Seconds() + 5.;
		if (!bResting && FPlatformTime::Seconds() < RestDeadline) return false;
		TestTrue(TEXT("Both paws withdraw at rest"), bResting);
		Toy->RequestInteract();
		return true;
	}));
	ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.18f));
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([=, this]() mutable
	{
		auto* Right = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonRightHand"));
		TestTrue(TEXT("Interact brings the reaching paw into view"), Right && Right->IsVisible());
		Toy->ReleaseInteract();
		Info->ToyState = ETBToyState::Boxed;
		FMinimalViewInfo View;
		Toy->CalcCamera(0.f, View);
		auto* Hands = FindObject<UStaticMeshComponent>(Toy, TEXT("FirstPersonHands"));
		TestTrue(TEXT("Boxed toy hides the previous first-person mesh"), Hands && !Hands->IsVisible());
		Info->Team = OldTeam;
		Info->ToyState = OldState;
		Info->HumanAppearance = OldLook;
		Toy->SelectedToyIndex = OldToy;
		Playing.Reset();
		PC->ClientPreparationRole(OldRound, OldTeam);
		Toy->ApplyState();
		if (OldView.IsValid()) PC->SetViewTarget(OldView.Get());
		Mode->SetActorTickEnabled(OldTick);
		return true;
	}));
	return true;
}
#endif
