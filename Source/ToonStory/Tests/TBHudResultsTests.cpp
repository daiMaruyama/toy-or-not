// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Core/TBController.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "UI/TBHUD.h"
#include "UI/TBHudResults.h"
#include "UI/TBUIText.h"

namespace
{
	// 結果画面（WBP）の出し分け。看板の色は 3 通りの見た目から選ぶだけ。エラーのときは、高い看板と再試行ボタン（ホストで止まったとき）。
	class FHudResultsCheck : public IAutomationLatentCommand
	{
	public:
		explicit FHudResultsCheck(FAutomationTestBase* InTest) : Test(InTest) {}

		virtual bool Update() override
		{
			UWorld* World = nullptr;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::Game && Context.World()) World = Context.World();
			}
			auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
			auto* HUD = PC ? Cast<ATBHUD>(PC->GetHUD()) : nullptr;
			auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
			auto* Player = PC ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
			if (!HUD || !State || !Player)
			{
				if (!bStarted) return false;
				Test->AddError(TEXT("The HUD, state or player was lost"));
				return true;
			}
			if (!bStarted)
			{
				// ロビーに入って、読み込みの画面が終わるのを待つ。
				if (UTBLoadingScreenSubsystem::IsCovering(World->GetGameInstance()) || State->Phase != ETBPhase::Lobby) return false;
				bStarted = true;
				OldTeam = Player->Team;
			}
			// 残り秒数を、毎フレーム同じにする（ceil(99.5) = 100）。止まったエラーは EndTime = 0。
			if (bResults) State->EndTime = bStopped ? 0.0 : State->GetServerWorldTimeSeconds() + 99.5;
			if (++Frames < 10) return false;
			Frames = 0;
			TArray<UUserWidget*> Found;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Found, UTBHudResults::StaticClass(), true);
			auto* Widget = Found.IsEmpty() ? nullptr : Cast<UTBHudResults>(Found[0]);
			auto Shown = [&](const TCHAR* Name)
			{
				const UWidget* Part = Widget ? Widget->WidgetTree->FindWidget(Name) : nullptr;
				return Part && Part->IsVisible();
			};
			auto Text = [&](const TCHAR* Name)
			{
				const auto* Part = Widget ? Cast<UTextBlock>(Widget->WidgetTree->FindWidget(Name)) : nullptr;
				return Part ? Part->GetText().ToString() : FString();
			};
			auto Looks = [&](bool bTeal, bool bGold, bool bPaper, bool bTall, const TCHAR* Case)
			{
				Test->TestEqual(*FString::Printf(TEXT("%s: teal sign"), Case), Shown(TEXT("LookTeal")), bTeal);
				Test->TestEqual(*FString::Printf(TEXT("%s: gold sign"), Case), Shown(TEXT("LookGold")), bGold);
				Test->TestEqual(*FString::Printf(TEXT("%s: paper sign"), Case), Shown(TEXT("LookPaper")), bPaper);
				Test->TestEqual(*FString::Printf(TEXT("%s: tall sign"), Case), Shown(TEXT("LookTall")), bTall);
			};
			auto Setup = [&](ETBWinner Winner, ETBTeam Team)
			{
				bResults = true;
				bStopped = false;
				State->Phase = ETBPhase::Results;
				State->Winner = Winner;
				State->ResultStyle = ETBResultStyle::None;
				State->ResultStartTime = State->GetServerWorldTimeSeconds() - 30;
				State->LobbyReturnError.Empty();
				State->bTravelPending = false;
				State->bVehicleEscapeResult = false;
				Player->Team = Team;
			};
			switch (Step)
			{
			case 0:
				Setup(ETBWinner::Humans, ETBTeam::Human);
				break;
			case 1:
				if (!Test->TestNotNull(TEXT("Results widget"), Widget)) return Finish(State, Player);
				Test->TestTrue(TEXT("Humans: the results are shown"), Widget->IsVisible());
				Looks(true, false, false, false, TEXT("Humans win"));
				Test->TestTrue(TEXT("Humans: crown"), Shown(TEXT("Crown")));
				Test->TestEqual(TEXT("Humans: title"), Text(TEXT("TitleText")), TBText::String(TEXT("Canvas.HumansWin")));
				Test->TestEqual(TEXT("Humans: countdown text"), Text(TEXT("StatusText")),
				    FString::Format(TBText::Literal(TEXT("Canvas.LobbySeconds")), {100}));
				Test->TestTrue(TEXT("Humans: no retry button"), !Shown(TEXT("RetryButton")));
				Setup(ETBWinner::Toys, ETBTeam::Toy);
				break;
			case 2:
				Looks(false, true, false, false, TEXT("Toys win"));
				Test->TestEqual(TEXT("Toys: title"), Text(TEXT("TitleText")), TBText::String(TEXT("Canvas.ToysWin")));
				Setup(ETBWinner::Humans, ETBTeam::Human);
				State->Phase = ETBPhase::Aborted;
				break;
			case 3:
				Looks(false, false, true, false, TEXT("Aborted"));
				Test->TestTrue(TEXT("Aborted: no crown"), !Shown(TEXT("Crown")));
				Test->TestEqual(TEXT("Aborted: title"), Text(TEXT("TitleText")), TBText::String(TEXT("Canvas.GameOver")));
				Setup(ETBWinner::Humans, ETBTeam::Human);
				State->LobbyReturnError = TEXT("Could not return to the lobby.");
				break;
			case 4:
				// エラーで再試行を待っている間は、高い看板と、待ちの文。ボタンは出ない。
				Looks(false, false, false, true, TEXT("Error retrying"));
				Test->TestTrue(TEXT("Error: no crown"), !Shown(TEXT("Crown")));
				Test->TestTrue(TEXT("Error: error text"), Shown(TEXT("ErrorText")) && !Text(TEXT("ErrorText")).IsEmpty());
				Test->TestTrue(TEXT("Error retrying: waiting text"), Shown(TEXT("ErrorStatusText")) && !Text(TEXT("ErrorStatusText")).IsEmpty());
				Test->TestTrue(TEXT("Error retrying: no retry button"), !Shown(TEXT("RetryButton")));
				Test->TestTrue(TEXT("Error: the plain status is hidden"), !Shown(TEXT("StatusText")));
				bStopped = true;
				break;
			case 5:
				// 止まったら、ホストには再試行ボタン（待ちの文は出ない）。
				Looks(false, false, false, true, TEXT("Error stopped"));
				Test->TestTrue(TEXT("Error stopped: retry button"), Shown(TEXT("RetryButton")));
				Test->TestTrue(TEXT("Error stopped: no waiting text"), !Shown(TEXT("ErrorStatusText")));
				Setup(ETBWinner::Humans, ETBTeam::Human);
				State->Phase = ETBPhase::Lobby;
				bResults = false;
				break;
			case 6:
				Test->TestTrue(TEXT("Back in the lobby the results are hidden"), !Widget || !Widget->IsVisible());
				return Finish(State, Player);
			}
			++Step;
			return false;
		}

	private:
		bool Finish(ATBGameState* State, ATBPlayerState* Player)
		{
			if (State)
			{
				State->Phase = ETBPhase::Lobby;
				State->Winner = ETBWinner::None;
				State->LobbyReturnError.Empty();
				State->bTravelPending = false;
				State->EndTime = 0;
			}
			if (Player) Player->Team = OldTeam;
			return true;
		}

		FAutomationTestBase* Test;
		ETBTeam OldTeam = ETBTeam::None;
		bool bStarted = false;
		bool bResults = false;
		bool bStopped = false;
		int32 Frames = 0;
		int32 Step = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHudResultsTest, "ToonStory.UI.HudResults",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBHudResultsTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FHudResultsCheck(this));
	return true;
}
#endif
