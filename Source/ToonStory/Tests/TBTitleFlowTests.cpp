// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Core/TBTitleGameMode.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBSession.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Core/TBController.h"
#include "UI/TBTitleMenu.h"
#include "UI/TBPaperButtonWidget.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBPaperStyle.h"
#include "UI/TBHUD.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"
#include "UI/Loading/TBLoadingScreenSettings.h"
#include "Data/TBRuleData.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Kismet/GameplayStatics.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Interfaces/OnlineSessionInterface.h"

namespace
{
	bool HasSession(UWorld* World)
	{
		const auto* Online = Online::GetSubsystem(World);
		const auto Sessions = Online ? Online->GetSessionInterface() : nullptr;
		return Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession) != nullptr;
	}

	// Exercises UI event bindings and a real timed match. Two local players do not
	// substitute for the separate-process/PIE network acceptance test.
	class FTitleFlow : public IAutomationLatentCommand
	{
	public:
		explicit FTitleFlow(FAutomationTestBase* InTest, UGameInstance* Instance)
		    : Test(InTest), GI(Instance), Deadline(FPlatformTime::Seconds() + 180)
		{
		}

		bool Update() override
		{
			if (!GI.IsValid())
			{
				Test->AddError(TEXT("Game instance lost during travel"));
				return true;
			}
			if (FPlatformTime::Seconds() > Deadline)
			{
				Test->AddError(FString::Printf(TEXT("Title flow timed out at step %d"), Step));
				return true;
			}
			UWorld* World = GI->GetWorld();
			if (!World || !World->HasBegunPlay())
			{
				return false;
			}
			auto* Session = GI->GetSubsystem<UTBSession>();
			auto* State = World->GetGameState<ATBGameState>();
			auto* Host = Cast<ATBController>(World->GetFirstPlayerController());
			auto* HUD = Host ? Cast<ATBHUD>(Host->GetHUD()) : nullptr;
			const bool bCovered = UTBLoadingScreenSubsystem::IsCovering(GI.Get());

			switch (Step)
			{
				case 0:
					if (!CheckTitle(World) || !ClickTitle(TEXT("FindButton")))
					{
						return true;
					}
					++Step;
					break;
				case 1:
					if (Session->IsBusy())
					{
						return false;
					}
					if (!CheckTitle(World))
					{
						return true;
					}
					{
						auto* Menu = GetTitle();
						auto* Rooms = Cast<UScrollBox>(Menu->WidgetTree->FindWidget(TEXT("RoomList")));
						auto* JoinPart = Cast<UTBPaperButton>(Menu->WidgetTree->FindWidget(TEXT("FinderJoin")));
							auto* Join = JoinPart ? JoinPart->GetButton() : nullptr;
						if (!Rooms || !Join)
						{
							Test->AddError(TEXT("Room selection UI missing"));
							return true;
						}
						Test->TestEqual(TEXT("Room list reflects session results"), Rooms->GetChildrenCount(),
						                Session->Rooms.Num());
						Test->TestEqual(TEXT("Join requires a selected result"), Join->GetIsEnabled(),
						                !Session->Rooms.IsEmpty());
					}
					// 部屋の有無で配置を出し分けるので、見えている方のもどるを押して、一覧が閉じたのを確かめてから部屋を作る。
					if (!ClickTitle(VisibleFinderBack()) ||
					    !Test->TestFalse(TEXT("The visible finder Back closes the room list"), GetTitle()->AreRoomCardsShown()) ||
					    !ClickTitle(TEXT("HostButton")))
					{
						return true;
					}
					++Step;
					break;
				case 2:
					// Hosting can pass through a transition world that already has a game mode.
					// Wait for the destination before creating participants or clicking Ready/Start.
					if (World->IsInSeamlessTravel() || !World->GetAuthGameMode<ATBGameMode>() ||
					    !State || State->bTravelPending || Session->IsBusy())
					{
						return false;
					}
					if (!Host || !HUD)
					{
						Test->AddError(TEXT("Stage controller/HUD missing"));
						return true;
					}
					if (!Host->CanUseLobbyShortcuts()) return false;
					Test->TestNull(TEXT("Title UI removed on entering the stage"), GetTitle());
					Test->TestTrue(TEXT("Hosted session survives Title -> stage"), HasSession(World));
					Second = Cast<ATBController>(UGameplayStatics::CreatePlayer(World, -1, true));
					if (!Second.IsValid())
					{
						Test->AddError(TEXT("Second local controller missing"));
						return true;
					}
					Host->TBRules(1, 1, 10.f, 5);
					HUD->NotifyHitBoxClick(TEXT("Ready"));
					Second->TBReady();
					Step = 23;
					break;
				case 23:
					if (!Host || !HUD || !Host->CanUseLobbyShortcuts()) return false;
					StageRequestedAt = FPlatformTime::Seconds();
					HUD->NotifyHitBoxClick(TEXT("Start"));
					Step = 20;
					break;
				case 20:
					// Start in the lobby travels to the selected stage before starting the match.
					if (bCovered && TBLobbySettings::StageIndex(World) != INDEX_NONE && State && State->bTravelPending)
						bSawFilmOnArrivingStage = true;
					if (bCovered || World->IsInSeamlessTravel() || !State || State->bTravelPending || !Host || !HUD)
						return false;
					if (!Test->TestEqual(TEXT("Start action begins match"), State->Phase, ETBPhase::Playing))
					{
						return true;
					}
					Test->TestTrue(TEXT("The stage film remains over the loaded map while participants prepare"), bSawFilmOnArrivingStage);
					Test->TestTrue(TEXT("Beginning play preserves the minimum stage film duration"),
					    FPlatformTime::Seconds() - StageRequestedAt >= GetDefault<UTBLoadingScreenSettings>()->MinimumTravelSeconds);
					Test->TestTrue(TEXT("The toys retain their hiding time when the stage curtain opens"),
					    State->IsPreparing() && State->HideRemaining() >= TB::Rules().Match.HidePreparationSeconds - 1.);
					// Seamless travel may replace controllers; retain the participant, not the old controller.
					if (auto* Player = GI->GetLocalPlayerByIndex(1))
						Second = Cast<ATBController>(Player->GetPlayerController(World));
					if (!Test->TestTrue(TEXT("Second participant arrives at the stage"), Second.IsValid())) return true;
					Host->ToggleLeaveMenu();
					Step = 3;
					break;
				case 3:
					if (!Host || !HUD)
					{
						Test->AddError(TEXT("Host lost during match"));
						return true;
					}
					Test->TestTrue(TEXT("Leave menu opens during play"), Host->IsLeaveMenuOpen());
					Test->TestTrue(TEXT("Menu blocks movement and look"),
					               Host->IsMoveInputIgnored() && Host->IsLookInputIgnored());
					Test->TestFalse(TEXT("Menu does not pause the match"), UGameplayStatics::IsGamePaused(World));
					HUD->NotifyHitBoxClick(TEXT("Resume"));
					++Step;
					break;
				case 4:
					if (!Host)
					{
						Test->AddError(TEXT("Host lost after resume"));
						return true;
					}
					Test->TestFalse(TEXT("Resume closes menu"), Host->IsLeaveMenuOpen());
					Test->TestFalse(TEXT("Resume restores movement and look"),
					                Host->IsMoveInputIgnored() || Host->IsLookInputIgnored());
					++Step;
					break;
				case 5:
					if (!State || State->Phase != ETBPhase::Results)
					{
						return false;
					}
					if (!HUD || !Second.IsValid())
					{
						Test->AddError(TEXT("Players/HUD lost at results"));
						return true;
					}
					Test->TestEqual(TEXT("Match ends through the game timer"), State->Reason,
					                FString(TEXT("Time expired")));
					Step = 21;
					break;
				case 21:
					if (World->IsInSeamlessTravel() || !State || State->bTravelPending ||
					    !TBLobbySettings::IsLobby(World) || !Host || !HUD) return false;
					if (bCovered)
					{
						if (!bCheckedCoveredLobby && Host->GetPlayerState<ATBPlayerState>())
						{
							Host->TBReady();
							Host->TBStart();
							HUD->NotifyHitBoxClick(TEXT("OpenSettings"));
							Host->ToggleLeaveMenu();
							Test->TestFalse(TEXT("Covered lobby settings ignore mouse and menu shortcuts"), HUD->IsLobbySettingsOpen());
							Test->TestFalse(TEXT("Ready shortcut stays inactive while loading covers the lobby"), Host->GetPlayerState<ATBPlayerState>()->bReady);
							Test->TestFalse(TEXT("Start shortcut stays inactive while loading covers the lobby"), State->bTravelPending);
							bCheckedCoveredLobby = true;
						}
						return false;
					}
					if (!Host->CanUseLobbyShortcuts()) return false;
					if (auto* Player = GI->GetLocalPlayerByIndex(1))
						Second = Cast<ATBController>(Player->GetPlayerController(World));
					if (!Test->TestTrue(TEXT("Second participant returns to the lobby"), Second.IsValid())) return true;
					Test->TestEqual(TEXT("Results automatically return to lobby"), State->Phase, ETBPhase::Lobby);
					Test->TestTrue(TEXT("Rematch retains players and session across lobby travel"),
					               State->PlayerArray.Num() == 2 && HasSession(World));
					Test->TestFalse(TEXT("Host ready reset"), Host->GetPlayerState<ATBPlayerState>()->bReady);
					Test->TestFalse(TEXT("Second ready reset"), Second->GetPlayerState<ATBPlayerState>()->bReady);
					HUD->NotifyHitBoxClick(TEXT("Ready"));
					Second->TBReady();
					Step = 24;
					break;
				case 24:
					if (!Host || !HUD || !Host->CanUseLobbyShortcuts()) return false;
					HUD->NotifyHitBoxClick(TEXT("Start"));
					Step = 22;
					break;
				case 22:
					if (bCovered || World->IsInSeamlessTravel() || !State || State->bTravelPending || !Host || !HUD)
						return false;
					if (!Test->TestEqual(TEXT("Can start the rematch"), State->Phase, ETBPhase::Playing))
					{
						return true;
					}
					Host->ToggleLeaveMenu();
					Step = 6;
					break;
				case 6:
					if (!Host || !HUD)
					{
						Test->AddError(TEXT("Host lost before leaving"));
						return true;
					}
					Test->TestTrue(TEXT("In-match leave menu open"), Host->IsLeaveMenuOpen());
					HUD->NotifyHitBoxClick(TEXT("Leave"));
					Test->TestTrue(TEXT("Leave confirmation blocks underlying controls"), HUD->IsChatBlocked());
					HUD->NotifyHitBoxClick(TEXT("CancelLeave"));
					Test->TestTrue(TEXT("Cancel keeps the session"), HasSession(World));
					HUD->NotifyHitBoxClick(TEXT("Leave"));
					HUD->NotifyHitBoxClick(TEXT("ConfirmLeave"));
					++Step;
					break;
				case 7:
					if (bCovered || !World->GetAuthGameMode<ATBTitleGameMode>() || Session->IsBusy())
					{
						return false;
					}
					// Remove the synthetic split-screen participant after travel, so the
					// tested Leave action still originates in Playing, not in Results.
					if (auto* Player = GI->GetLocalPlayerByIndex(1))
					{
						UGameplayStatics::RemovePlayer(Player->GetPlayerController(World), true);
					}
					if (!CheckTitle(World))
					{
						return true;
					}
					Test->TestFalse(TEXT("In-match leave destroys session"), HasSession(World));
					if (!ClickTitle(TEXT("HostButton")))
					{
						return true;
					}
					++Step;
					break;
				case 8:
					if (bCovered || !World->GetAuthGameMode<ATBGameMode>() || Session->IsBusy())
					{
						return false;
					}
					if (!HUD)
					{
						Test->AddError(TEXT("Lobby HUD missing on rehost"));
						return true;
					}
					Test->TestTrue(TEXT("Can host again"), HasSession(World));
					Test->TestEqual(TEXT("Rehost begins in lobby"), State->Phase, ETBPhase::Lobby);
					HUD->NotifyHitBoxClick(TEXT("Leave"));
					Test->TestTrue(TEXT("Leave confirmation blocks underlying controls"), HUD->IsChatBlocked());
					HUD->NotifyHitBoxClick(TEXT("CancelLeave"));
					Test->TestTrue(TEXT("Cancel keeps the session"), HasSession(World));
					HUD->NotifyHitBoxClick(TEXT("Leave"));
					HUD->NotifyHitBoxClick(TEXT("ConfirmLeave"));
					++Step;
					break;
				case 9:
					if (bCovered || !World->GetAuthGameMode<ATBTitleGameMode>() || Session->IsBusy())
					{
						return false;
					}
					CheckTitle(World);
					Test->TestFalse(TEXT("Lobby leave destroys session"), HasSession(World));
					Test->TestTrue(TEXT("Returning normally leaves the title notice empty"), TBPaper::Status(Session->Status).IsEmpty());
					return true;
			}
			return false;
		}

	private:
		UTBTitleMenu* GetTitle()
		{
			TArray<UUserWidget*> Widgets;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(GI->GetWorld(), Widgets, UTBTitleMenu::StaticClass(), true);
			for (auto* Widget : Widgets)
			{
				if (Widget->GetOwningPlayer() == GI->GetWorld()->GetFirstPlayerController())
				{
					return Cast<UTBTitleMenu>(Widget);
				}
			}
			return nullptr;
		}
		// 部屋の一覧と「部屋がない」のうち、見えている配置のもどる。
		FName VisibleFinderBack()
		{
			auto* Menu = GetTitle();
			const UWidget* Empty = Menu ? Menu->WidgetTree->FindWidget(TEXT("FinderEmptyLayout")) : nullptr;
			return Empty && Empty->IsVisible() ? FName(TEXT("FinderBackEmpty")) : FName(TEXT("FinderBack"));
		}

		bool ClickTitle(FName Name)
		{
			auto* Menu = GetTitle();
			UWidget* Found = Menu ? Menu->WidgetTree->FindWidget(Name) : nullptr;
			auto* Button = Cast<UButton>(Found);
			if (auto* Part = Cast<UTBPaperButton>(Found)) Button = Part->GetButton();
			if (auto* Choice = Cast<UTBTitleChoice>(Found)) Button = Choice->GetButton();
			if (!Button || !Button->GetIsEnabled())
			{
				Test->AddError(FString::Printf(TEXT("Title button missing/disabled: %s"), *Name.ToString()));
				return false;
			}
			Button->OnClicked.Broadcast();
			return true;
		}
		bool CheckTitle(UWorld* World)
		{
			auto* PC = World->GetFirstPlayerController();
			bool Valid = Test->TestNotNull(TEXT("Title game mode"), World->GetAuthGameMode<ATBTitleGameMode>());
			Valid &= Test->TestTrue(TEXT("Title controller has no pawn"),
			                        PC && PC->IsA<ATBTitleController>() && !PC->GetPawn());
			TArray<UUserWidget*> Widgets;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, UTBTitleMenu::StaticClass(), true);
			Valid &= Test->TestEqual(TEXT("Exactly one title menu"), Widgets.Num(), 1);
			return Valid;
		}
		FAutomationTestBase* Test;
		TWeakObjectPtr<UGameInstance> GI;
		TWeakObjectPtr<ATBController> Second;
		double Deadline;
		double StageRequestedAt = 0.;
		bool bSawFilmOnArrivingStage = false;
		int32 Step = 0;
		bool bCheckedCoveredLobby = false;
	};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBTitleFlowTest, "ToonStory.Title.RoundTrip",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBTitleFlowTest::RunTest(const FString& Parameters)
{
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		UWorld* World = Context.World();
		if (Context.WorldType != EWorldType::Game || !World || !World->GetAuthGameMode<ATBTitleGameMode>())
		{
			continue;
		}
		auto* Online = Online::GetSubsystem(World);
		if (!Online || Online->GetSubsystemName() != FName(TEXT("NULL")))
		{
			AddError(TEXT("Run Title.RoundTrip with the Null online subsystem, never a public Steam session."));
			return false;
		}
		ADD_LATENT_AUTOMATION_COMMAND(FTitleFlow(this, World->GetGameInstance()));
		return true;
	}
	AddError(TEXT("Run with /Game/Maps/Title -game and LAN/Null settings."));
	return false;
}
#endif
