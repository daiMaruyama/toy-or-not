// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBGameViewportClient.h"
#include "Core/TBController.h"
#include "Core/TBGameState.h"
#include "Core/TBGameUserSettings.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBHUD.h"
#include "Engine/World.h"
#include "EngineGlobals.h"
#include "HAL/IConsoleManager.h"
#include "Framework/Application/AnalogCursor.h"
#include "Slate/SObjectWidget.h"
#include "UI/TBOptionsMenu.h"
#include "Framework/Application/SlateApplication.h"
#include "Layout/WidgetPath.h"
#include "Slate/SGameLayerManager.h"
#include "Widgets/SViewport.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Engine/Engine.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "RenderingThread.h"
#endif

namespace
{
	// Renderer warnings read this engine-wide flag after UGameViewportClient::Draw returns.
	// Hold the policy for the lifetime of all game viewports, including multiple PIE clients.
	class FTBScreenMessagePolicy
	{
	public:
		explicit FTBScreenMessagePolicy(bool& InEnabled) : Enabled(InEnabled) {}
		void Acquire(bool ShowWarnings)
		{
			if (Owners++ == 0) PreviousEnabled = Enabled;
			Apply(ShowWarnings);
		}
		void Apply(bool ShowWarnings)
		{
			if (Owners > 0) Enabled = ShowWarnings;
		}
		void Release()
		{
			if (Owners > 0 && --Owners == 0) Enabled = PreviousEnabled;
		}
	private:
		bool& Enabled;
		bool PreviousEnabled = false;
		int32 Owners = 0;
	};

	FTBScreenMessagePolicy GameScreenMessages(GAreScreenMessagesEnabled);
	int32 ShowGameEngineWarnings = 0;
	FAutoConsoleVariableRef CVarGameEngineWarnings(TEXT("tb.EngineWarnings"), ShowGameEngineWarnings,
	    TEXT("Show engine diagnostic overlays while a game viewport is active. Logs are unchanged. "
	         "This engine flag is process-wide, including editor views in the same PIE process."),
	    FConsoleVariableDelegate::CreateLambda([](IConsoleVariable*)
	    {
		    GameScreenMessages.Apply(ShowGameEngineWarnings != 0);
	    }));

	class FTBUIShortcut : public FAnalogCursor
	{
	public:
		explicit FTBUIShortcut(UTBGameViewportClient* InViewport) : Viewport(InViewport) {}
		virtual void Tick(float Delta, FSlateApplication& App, TSharedRef<ICursor> Cursor) override
		{
			auto* PC = Player(App);
			if (!PC || !PC->bShowMouseCursor || PC->IsMoveInputIgnored() || !TB::UsingGamepad()) bLobbyPointer = false;
			if (!CanPoint(App))
			{
				ClearAnalogValues();
				CurrentSpeed = FVector2D::ZeroVector;
				bUseCursorClick = false;
				return;
			}
			if (!bUseCursorClick && TB::UsingGamepad())
				if (auto* HUD = Cast<ATBHUD>(PC->GetHUD())) HUD->FocusMenu(bLobbyPointer);
			TGuardValue<bool> Guard(bSynthetic, true);
			FAnalogCursor::Tick(Delta, App, Cursor);
			// カーソル下のスクロール欄へ、右スティックの傾きに合わせてホイール入力を渡す。
			const float Scroll = -GetAnalogValues(EAnalogStick::Right).Y;
			if (FMath::Abs(Scroll) > FMath::Max(.12f, DeadZone)) App.OnMouseWheel(Scroll * 12.f * Delta);
		}
		virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent*) override
		{
			return HandleMouseButtonDownEvent(App, Event);
		}
		virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			if (!Event.GetCursorDelta().IsNearlyZero()) HandleMouseButtonDownEvent(App, Event);
			return false;
		}
		virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override
		{
			if (!bSynthetic && Player(App))
			{
				TB::NoteInputDevice(false, Event.GetInputDeviceId());
				bUseCursorClick = false;
			}
			return false;
		}
		virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event) override
		{
			if (!Event.GetKey().IsGamepadKey() || !Player(App) || !IsRelevantInput(Event)) return false;
			const auto* Settings = UTBGameUserSettings::Get();
			const float Threshold = Settings ? Settings->GetStickDeadZone() : .25f;
			const bool bTilt = FMath::Abs(Event.GetAnalogValue()) > FMath::Max(.12f, Threshold);
			if (bTilt) TB::NoteInputDevice(true, Event.GetInputDeviceId());
			if (!CanPoint(App)) return false;
			if (Event.GetKey() == EKeys::Gamepad_RightY) return FAnalogCursor::HandleAnalogInputEvent(App, Event);
			if (Event.GetKey() != EKeys::Gamepad_LeftX && Event.GetKey() != EKeys::Gamepad_LeftY) return false;
			SetDeadZone(Threshold);
			if (bTilt) bUseCursorClick = true;
			return FAnalogCursor::HandleAnalogInputEvent(App, Event);
		}
		virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override
		{
			if (!IsRelevantInput(Event)) return false;
			if (Event.GetKey() != EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
				return Event.GetKey().IsGamepadKey() && CanPoint(App) && FAnalogCursor::HandleKeyUpEvent(App, Event);
			if (!bClickHeld) return false;
			bClickHeld = false;
			TGuardValue<bool> Guard(bSynthetic, true);
			return FAnalogCursor::HandleKeyUpEvent(App, Event);
		}
		virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override
		{
			auto* PC = Player(App);
			if (!PC || !IsRelevantInput(Event)) return false;
			const FKey Key = Event.GetKey();
			if (!Event.IsRepeat()) TB::NoteInputDevice(Key.IsGamepadKey(), Event.GetInputDeviceId());
			if (Key == EKeys::F9)
			{
				if (!Event.IsRepeat()) Viewport->ToggleUI();
				return true;
			}
			if (!Key.IsGamepadKey()) return false;
			auto* HUD = Cast<ATBHUD>(PC->GetHUD());
			auto* Controller = Cast<ATBController>(PC);
			if (HUD && HUD->IsChatBlocked()) bLobbyPointer = false;
			if (Controller && Controller->IsChatOpen()) return false;
			const bool bBack = Key == EKeys::Gamepad_FaceButton_Right;
			const bool bMenu = Key == EKeys::Gamepad_Special_Right;
			if (Event.IsRepeat() && (bBack || bMenu || Key == EKeys::Gamepad_Special_Left)) return true;
			if (Controller && Key == EKeys::Gamepad_Special_Left && Controller->CanUseChat())
			{
				bLobbyPointer = false;
				Controller->OpenChat();
				return true;
			}
			if (Key == EKeys::Gamepad_DPad_Left && Controller && Controller->IsSpectatingResults() && !PC->IsMoveInputIgnored() && HUD && !HUD->IsChatBlocked())
			{
				if (!Event.IsRepeat()) Controller->ViewNextResultPlayer(true);
				return true;
			}
			if (HUD && !Event.IsRepeat() && HUD->HandleGamepadShortcut(Key)) return true;
			if (bLobbyPointer && (bBack || bMenu))
			{
				bLobbyPointer = false;
				App.SetAllUserFocusToGameViewport();
				return true;
			}
			// ロビーでは＋で画面上のボタンへ移り、試合中は既存のメニュー入力に渡す。
			if (bMenu && HUD && PC->bShowMouseCursor && !PC->IsMoveInputIgnored() && !HUD->IsChatBlocked())
			{
				const auto* State = PC->GetWorld()->GetGameState<ATBGameState>();
				if (!State || State->Phase != ETBPhase::Lobby) return false;
				bLobbyPointer = true;
				bUseCursorClick = false;
				HUD->FocusMenu(true);
				return true;
			}
			if (!CanPoint(App)) return false;
			if (Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right)
			{
				bUseCursorClick = false;
				if (HUD) HUD->FocusMenu(bLobbyPointer);
				// ロビー画面がまだ組み上がっていない間、方向入力を準備・開始に流さない。
				if (bLobbyPointer && !Viewport->GetGameViewportWidget()->HasFocusedDescendants()) return true;
			}
			if (Key != EKeys::Virtual_Gamepad_Accept.GetVirtualKey()) return FAnalogCursor::HandleKeyDownEvent(App, Event);
			if (!bUseCursorClick) return false;
			if (!Event.IsRepeat()) bClickHeld = true;
			TGuardValue<bool> Guard(bSynthetic, true);
			return FAnalogCursor::HandleKeyDownEvent(App, Event);
		}
	private:
		APlayerController* Player(FSlateApplication& App) const
		{
			const auto* Client = Viewport.Get();
			const auto Widget = Client ? Client->GetGameViewportWidget() : nullptr;
			if (!App.IsActive() || !Widget || (!Widget->HasKeyboardFocus() && !Widget->HasFocusedDescendants())) return nullptr;
			return Client->GetWorld() ? Client->GetWorld()->GetFirstPlayerController() : nullptr;
		}
		bool CanPoint(FSlateApplication& App) const
		{
			const auto* PC = Player(App);
			if (!PC || !PC->bShowMouseCursor) return false;
			if (const auto* Controller = Cast<ATBController>(PC); Controller && Controller->IsChatOpen()) return false;
			const auto Focus = App.GetUserFocusedWidget(GetOwnerUserIndex());
			if (Focus && Focus->GetType() == TEXT("SObjectWidget"))
			{
				const auto* Menu = Cast<UTBOptionsMenu>(StaticCastSharedPtr<SObjectWidget>(Focus)->GetWidgetObject());
				if (Menu && Menu->IsCapturing()) return false;
			}
			return !PC->IsA<ATBController>() || PC->IsMoveInputIgnored() || bLobbyPointer;
		}
		bool bSynthetic = false;
		bool bUseCursorClick = false;
		bool bClickHeld = false;
		bool bLobbyPointer = false;
		TWeakObjectPtr<UTBGameViewportClient> Viewport;
	};
}

void UTBGameViewportClient::Init(FWorldContext& WorldContext, UGameInstance* OwningGameInstance, bool bCreateNewAudioDevice)
{
	if (!bOwnsScreenMessagePolicy)
	{
		GameScreenMessages.Acquire(ShowGameEngineWarnings != 0);
		bOwnsScreenMessagePolicy = true;
	}
	Super::Init(WorldContext, OwningGameInstance, bCreateNewAudioDevice);
	if (FSlateApplication::IsInitialized())
	{
		TB::EnableSteamLabels(true);
		UIShortcut = MakeShared<FTBUIShortcut>(this);
		FSlateApplication::Get().RegisterInputPreProcessor(UIShortcut, 0);
	}
}

void UTBGameViewportClient::DetachViewportClient()
{
	ReleaseShortcut();
	Super::DetachViewportClient();
	ReleaseScreenMessagePolicy();
}

void UTBGameViewportClient::BeginDestroy()
{
	ReleaseShortcut();
	ReleaseScreenMessagePolicy();
	Super::BeginDestroy();
}

void UTBGameViewportClient::ReleaseScreenMessagePolicy()
{
	if (!bOwnsScreenMessagePolicy) return;
	bOwnsScreenMessagePolicy = false;
	GameScreenMessages.Release();
}

void UTBGameViewportClient::ReleaseShortcut()
{
	if (UIShortcut && FSlateApplication::IsInitialized()) FSlateApplication::Get().UnregisterInputPreProcessor(UIShortcut);
	if (UIShortcut) TB::EnableSteamLabels(false);
	UIShortcut.Reset();
	FocusBeforeHiding.Reset();
}

bool UTBGameViewportClient::IsUIHidden(const UWorld* World)
{
	const auto* Client = World ? Cast<UTBGameViewportClient>(World->GetGameViewport()) : nullptr;
	return Client && Client->IsUIHidden();
}

void UTBGameViewportClient::ToggleUI()
{
	bUIHidden = !bUIHidden;
	if (bUIHidden && GetWorld())
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
			if (auto* PC = Cast<ATBController>(It->Get()); PC && PC->IsLocalController()) PC->CloseChat();
	}
	if (bUIHidden && FSlateApplication::IsInitialized())
		FocusBeforeHiding = FSlateApplication::Get().GetKeyboardFocusedWidget();
	if (const auto Layers = GetGameLayerManager())
	{
		// Hidden/Collapsedはタイトル映像を進めるWidgetのTickも止めるため使わない。
		Layers->AsWidget()->SetRenderOpacity(bUIHidden ? 0.f : 1.f);
		Layers->AsWidget()->SetVisibility(bUIHidden ? EVisibility::HitTestInvisible : EVisibility::SelfHitTestInvisible);
	}
	if (FSlateApplication::IsInitialized())
	{
		auto& Slate = FSlateApplication::Get();
		if (bUIHidden) Slate.SetAllUserFocusToGameViewport();
		else
		{
			const auto ViewportWidget = GetGameViewportWidget();
			auto Restore = [&](const TSharedPtr<SWidget>& Widget)
			{
				FWidgetPath Path;
				if (!Widget || Widget == ViewportWidget || !Widget->SupportsKeyboardFocus() ||
				    !Slate.GeneratePathToWidgetUnchecked(Widget.ToSharedRef(), Path) ||
				    !Path.ContainsWidget(ViewportWidget.Get())) return false;
				for (int32 Index = 0; Index < Path.Widgets.Num(); ++Index)
					if (!Path.Widgets[Index].Widget->IsEnabled()) return false;
				// Slate returns false when focus already matches; that is success here.
				return Slate.GetKeyboardFocusedWidget() == Widget || Slate.SetKeyboardFocus(Widget, EFocusCause::SetDirectly);
			};
			// A menu may have changed while hidden. Prefer its new focus, and never
			// revive a removed/collapsed widget (or a chat box closed above).
			if (!Restore(Slate.GetKeyboardFocusedWidget()) && !Restore(FocusBeforeHiding.Pin()))
				Slate.SetAllUserFocusToGameViewport();
			FocusBeforeHiding.Reset();
		}
	}
}

void UTBGameViewportClient::Draw(FViewport* InViewport, FCanvas* SceneCanvas)
{
	// Do not restore true on return: the render thread can draw its warning overlay later.
	GameScreenMessages.Apply(ShowGameEngineWarnings != 0);
	Super::Draw(InViewport, SceneCanvas);
	GameScreenMessages.Apply(ShowGameEngineWarnings != 0);
}

EMouseCursor::Type UTBGameViewportClient::GetCursor(FViewport* InViewport, int32 X, int32 Y)
{
	return bUIHidden ? EMouseCursor::None : Super::GetCursor(InViewport, X, Y);
}

#if WITH_DEV_AUTOMATION_TESTS
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBEngineWarningLifetimeTest, "ToonStory.UI.EngineWarnings.Lifetime",
                                EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBEngineWarningLifetimeTest::RunTest(const FString&)
{
	bool Enabled = true;
	FTBScreenMessagePolicy Policy(Enabled);
	Policy.Acquire(false);
	TestFalse(TEXT("First game viewport suppresses engine overlays"), Enabled);
	Policy.Acquire(false);
	Policy.Release();
	TestFalse(TEXT("Closing one of two PIE clients cannot restore warnings"), Enabled);
	Policy.Apply(true);
	TestTrue(TEXT("Diagnostics can be explicitly enabled"), Enabled);
	Policy.Apply(false);
	TestFalse(TEXT("Diagnostics can be hidden again"), Enabled);
	Policy.Release();
	TestTrue(TEXT("Last viewport restores the original editor state"), Enabled);
	Policy.Release();
	TestTrue(TEXT("Repeated cleanup cannot change the restored state"), Enabled);
	Enabled = false;
	Policy.Acquire(true);
	TestTrue(TEXT("Explicit opt-in works even if overlays were previously disabled"), Enabled);
	Policy.Release();
	TestFalse(TEXT("Previously disabled editor overlays remain disabled after PIE"), Enabled);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBEngineWarningRenderThreadTest, "ToonStory.UI.EngineWarnings.RenderThread",
                                EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBEngineWarningRenderThreadTest::RunTest(const FString&)
{
	UTBGameViewportClient* Client = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		if (Context.World() && (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE))
		{
			Client = Cast<UTBGameViewportClient>(Context.World()->GetGameViewport());
			if (Client) break;
		}
	}
	if (!TestNotNull(TEXT("A live game viewport owns the diagnostic policy"), Client)) return false;
	auto* Variable = IConsoleManager::Get().FindConsoleVariable(TEXT("tb.EngineWarnings"));
	if (!TestNotNull(TEXT("Engine warning opt-in exists"), Variable)) return false;
	const int32 OldValue = Variable->GetInt();
	ON_SCOPE_EXIT { Variable->SetWithCurrentPriority(OldValue); };
	auto ReadOnRenderThread = []()
	{
		bool Enabled = true;
		ENQUEUE_RENDER_COMMAND(TBReadScreenMessages)([&Enabled](FRHICommandListImmediate&)
		{
			Enabled = GAreScreenMessagesEnabled;
		});
		FlushRenderingCommands();
		return Enabled;
	};
	Variable->SetWithCurrentPriority(0);
	TestFalse(TEXT("Suppression persists outside viewport Draw"), GAreScreenMessagesEnabled);
	TestFalse(TEXT("A later render-thread command still observes suppression"), ReadOnRenderThread());
	Variable->SetWithCurrentPriority(1);
	TestTrue(TEXT("Opt-in also reaches the renderer"), ReadOnRenderThread());
	Variable->SetWithCurrentPriority(0);
	TestFalse(TEXT("Returning to normal presentation does not need another Draw call"), ReadOnRenderThread());
	// Observe actual frames as well: a scoped Draw guard can pass in-Draw checks but
	// restore the flag before the renderer consumes its warning-overlay pass.
	const auto CompletedDraws = MakeShared<int32>(0);
	const FDelegateHandle DrawHandle = Client->OnEndDraw().AddLambda([CompletedDraws] { ++*CompletedDraws; });
	const TWeakObjectPtr<UTBGameViewportClient> WeakClient(Client);
	const double Started = FPlatformTime::Seconds();
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand(
	    [this, WeakClient, CompletedDraws, DrawHandle, Started, OldValue, ReadOnRenderThread]()
	    {
		    auto* ActiveClient = WeakClient.Get();
		    if (!ActiveClient) { AddError(TEXT("Game viewport closed before frame verification")); return true; }
		    if (*CompletedDraws < 2 && FPlatformTime::Seconds() - Started < 5.0) return false;
		    ActiveClient->OnEndDraw().Remove(DrawHandle);
		    TestTrue(TEXT("At least two real viewport draws completed"), *CompletedDraws >= 2);
		    TestEqual(TEXT("Viewport Draw does not restore a transient diagnostic state"),
		              GAreScreenMessagesEnabled, OldValue != 0);
		    TestEqual(TEXT("Renderer observes the same policy after completed frames"),
		              ReadOnRenderThread(), OldValue != 0);
		    return true;
	    }));
	return true;
}
#endif
