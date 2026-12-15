// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Tests/TBTestMatch.h"
#include "Core/TBController.h"
#include "UI/TBHUD.h"
#include "Core/TBGameState.h"
#include "Input/TBInputSettings.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/PlayerInput.h"
#include "InputAction.h"
#include "InputMappingContext.h"
#include "Tests/AutomationCommon.h"

namespace
{
	constexpr int32 PressReadyFrame = 2;
	constexpr int32 CheckReadyFrame = 6;
	constexpr int32 PressMenuInLobbyFrame = 8;
	constexpr int32 CheckMenuInLobbyFrame = 12;
	constexpr int32 StartPlayingFrame = 14;
	constexpr int32 PressMenuOpenFrame = 16;
	constexpr int32 CheckMenuOpenFrame = 20;
	constexpr int32 PressMenuCloseFrame = 22;
	constexpr int32 CheckMenuCloseFrame = 26;
	// 試合の残り時間。0だとGameModeが時間切れで試合を終わらせてしまう。
	constexpr double LobbyKeepAliveSeconds = 1000.0;

	UWorld* LobbyTestWorld()
	{
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game) return Context.World();
		}
		return nullptr;
	}

	void SendLobbyKey(ATBController* PC, const FKey& Key, EInputEvent Event)
	{
		FInputKeyEventArgs Args(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, Event == IE_Released ? 0.0 : 1.0, 0.016f, 1, 0);
		Args.Event = Event;
		PC->PlayerInput->InputKey(Args);
	}

	// キーボードとパッドで、準備、ステージ設定、試合中のメニュー開閉を同じ順で確認する。
	class FTBLobbyKeysCommand : public IAutomationLatentCommand
	{
	public:
		FTBLobbyKeysCommand(ATBController* InPC, FAutomationTestBase* InTest, bool bPad = false) : PC(InPC), Test(InTest),
		    ReadyKey(bPad ? EKeys::Gamepad_DPad_Right : EKeys::R), MenuKey(bPad ? EKeys::Gamepad_Special_Right : EKeys::Escape)
		{
		}

		virtual bool Update() override
		{
			auto* Info = PC.IsValid() ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
			auto* State = PC.IsValid() ? PC->GetWorld()->GetGameState<ATBGameState>() : nullptr;
			if (!Info || !State)
			{
				Test->AddError(TEXT("Player state or game state is gone"));
				Finish();
				return true;
			}
			if (!bStarted)
			{
				bStarted = true;
				OriginalReady = Info->bReady;
				OriginalPhase = State->Phase;
				OriginalPreparation = State->HidePreparation;
				OriginalEndTime = State->EndTime;
			}
			// 開始の前まではロビー、そのあとは試合中のまま保つ。
			if (Frame < StartPlayingFrame)
			{
				State->Phase = ETBPhase::Lobby;
			}
			else
			{
				const double KeepUntil = State->GetServerWorldTimeSeconds() + LobbyKeepAliveSeconds;
				if (!Playing.IsSet())
				{
					Playing.Emplace(*State, KeepUntil);
					// 試合中の本人は陣営を持つ。無いと、準備の演出が見えない人として幕が覆い、キーが効かない。
					OriginalTeam = Info->Team;
					bTeamChanged = true;
					TBTest::SetViewerTeam(*PC, *State, ETBTeam::Human);
				}
				Playing->Hold(KeepUntil);
			}
			// 幕（ロード画面）が覆っている間は、準備もメニューのキーも受け付けない。開くまで、フレームを進めずに待つ。
			if (TBTest::WaitForCurtain(*PC, CurtainWaitStart)) return false;
			switch (Frame)
			{
			case PressReadyFrame:
				SendLobbyKey(PC.Get(), ReadyKey, IE_Pressed);
				break;
			case CheckReadyFrame:
				Test->TestTrue(TEXT("準備状態が切り替わる"), Info->bReady != OriginalReady);
				SendLobbyKey(PC.Get(), ReadyKey, IE_Released);
				break;
			case PressMenuInLobbyFrame:
				SendLobbyKey(PC.Get(), MenuKey, IE_Pressed);
				break;
			case CheckMenuInLobbyFrame:
				Test->TestTrue(TEXT("ロビーではステージ設定を開く"), PC->GetHUD<ATBHUD>() && PC->GetHUD<ATBHUD>()->IsStagePickerOpen());
				Test->TestFalse(TEXT("ロビーで退出メニューは開かない"), PC->IsLeaveMenuOpen());
				SendLobbyKey(PC.Get(), MenuKey, IE_Released);
				// ロビーの Esc は退出メニューではなく、ステージ設定の画面を開く。開いたままだと、あとのテストで話すキーが効かなくなるので閉じる。
				if (auto* HUD = PC->GetHUD<ATBHUD>(); HUD && HUD->IsLobbySettingsOpen()) PC->ToggleLeaveMenu();
				break;
			case StartPlayingFrame:
				PC->SyncInputContexts();
				break;
			case PressMenuOpenFrame:
				SendLobbyKey(PC.Get(), MenuKey, IE_Pressed);
				break;
			case CheckMenuOpenFrame:
				Test->TestTrue(TEXT("試合中は退出メニューを開く"), PC->IsLeaveMenuOpen());
				SendLobbyKey(PC.Get(), MenuKey, IE_Released);
				break;
			case PressMenuCloseFrame:
				SendLobbyKey(PC.Get(), MenuKey, IE_Pressed);
				break;
			case CheckMenuCloseFrame:
				Test->TestFalse(TEXT("再度押すと退出メニューを閉じる"), PC->IsLeaveMenuOpen());
				Finish();
				return true;
			default:
				break;
			}
			++Frame;
			return false;
		}

	private:
		// 押したキーを離し、メニューを閉じて、準備とフェーズを元へ戻す。
		void Finish()
		{
			if (!PC.IsValid()) return;
			SendLobbyKey(PC.Get(), ReadyKey, IE_Released);
			SendLobbyKey(PC.Get(), MenuKey, IE_Released);
			auto* State = PC->GetWorld()->GetGameState<ATBGameState>();
			if (State && PC->IsLeaveMenuOpen())
			{
				// 退出メニューを閉じるには試合中でなければならない。
				if (!Playing.IsSet()) Playing.Emplace(*State);
				Playing->Hold();
				PC->ToggleLeaveMenu();
			}
			Playing.Reset();
			if (bStarted)
			{
				if (auto* Info = PC->GetPlayerState<ATBPlayerState>()) Info->bReady = OriginalReady;
				if (State)
				{
					State->Phase = OriginalPhase;
					State->HidePreparation = OriginalPreparation;
					State->EndTime = OriginalEndTime;
					if (bTeamChanged) TBTest::RestoreViewerTeam(*PC, *State, OriginalTeam);
				}
			}
			PC->SyncInputContexts();
		}

		TWeakObjectPtr<ATBController> PC;
		FAutomationTestBase* Test;
		FKey ReadyKey, MenuKey;
		int32 Frame = 0;
		double CurtainWaitStart = -1;
		ETBTeam OriginalTeam = ETBTeam::None;
		bool bTeamChanged = false;
		bool bStarted = false;
		bool OriginalReady = false;
		ETBPhase OriginalPhase = ETBPhase::Lobby;
		FTBHidePreparation OriginalPreparation;
		double OriginalEndTime = 0;
		TOptional<TBTest::FPlayingScope> Playing;
	};
} // namespace

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBLobbyKeysTest, "ToonStory.Input.LobbyKeys",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBLobbyKeysTest::RunTest(const FString& Parameters)
{
	auto* World = LobbyTestWorld();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	if (!TestNotNull(TEXT("Standalone game"), PC)) return false;
	ADD_LATENT_AUTOMATION_COMMAND(FTBLobbyKeysCommand(PC, this));
	ADD_LATENT_AUTOMATION_COMMAND(FTBLobbyKeysCommand(PC, this, true));
	return true;
}

// 設定のIMCとIAが実行時に読め、キーが入っていること。コントローラにIAごとにStartedが結ばれていること。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBLobbyBindingsTest, "ToonStory.Input.LobbyBindings",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBLobbyBindingsTest::RunTest(const FString& Parameters)
{
	auto* World = LobbyTestWorld();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	if (!TestNotNull(TEXT("Standalone game"), PC)) return false;
	const auto* Settings = GetDefault<UTBInputSettings>();

	const auto HasKey = [](const UInputMappingContext* Imc, const FKey& Key, const UInputAction* Action)
	{
		if (!Imc || !Action) return false;
		for (const FEnhancedActionKeyMapping& Mapping : Imc->GetMappings())
		{
			if (Mapping.Key == Key && Mapping.Action == Action) return true;
		}
		return false;
	};
	const UInputAction* Ready = Settings->ReadyAction.LoadSynchronous();
	const UInputAction* Start = Settings->StartAction.LoadSynchronous();
	const UInputAction* Menu = Settings->MenuAction.LoadSynchronous();
	const UInputMappingContext* Lobby = Settings->LobbyContext.LoadSynchronous();
	const UInputMappingContext* Common = Settings->CommonContext.LoadSynchronous();
	TestTrue(TEXT("IMC_Lobby maps R to Ready"), HasKey(Lobby, EKeys::R, Ready));
	TestTrue(TEXT("IMC_Lobby maps F5 to Start"), HasKey(Lobby, EKeys::F5, Start));
	TestTrue(TEXT("IMC_Common maps Escape to Menu"), HasKey(Common, EKeys::Escape, Menu));

	auto* Input = Cast<UEnhancedInputComponent>(PC->InputComponent);
	if (!TestNotNull(TEXT("Enhanced input component"), Input)) return false;
	const auto IsStarted = [Input](const UInputAction* Action)
	{
		for (const auto& Binding : Input->GetActionEventBindings())
		{
			if (Action && Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Started) return true;
		}
		return false;
	};
	TestTrue(TEXT("Ready: Started"), IsStarted(Ready));
	TestTrue(TEXT("Start: Started"), IsStarted(Start));
	TestTrue(TEXT("Menu: Started"), IsStarted(Menu));
	return true;
}
#endif
