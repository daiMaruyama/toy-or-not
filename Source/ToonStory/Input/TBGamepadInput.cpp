// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Input/TBGamepadInput.h"
#include "Core/TBController.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBGameViewportClient.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "Widgets/SViewport.h"
#include "Core/TBGameState.h"
#include "Core/TBGameUserSettings.h"
#include "UI/TBHUD.h"
#include "Slate/SObjectWidget.h"
#include "UI/TBOptionsMenu.h"

FTBGamepadInput::FTBGamepadInput(UTBGameViewportClient* InViewport) : Viewport(InViewport) {}

static UTBOptionsMenu* CapturingMenu(FSlateApplication& App, int32 User)
{
	const auto Focus = App.GetUserFocusedWidget(User);
	if (!Focus || Focus->GetType() != TEXT("SObjectWidget")) return nullptr;
	auto* Menu = Cast<UTBOptionsMenu>(StaticCastSharedPtr<SObjectWidget>(Focus)->GetWidgetObject());
	return Menu && Menu->IsCapturing() ? Menu : nullptr;
}

void FTBGamepadInput::ResetCursor()
{
	ClearAnalogValues();
	CurrentSpeed = FVector2D::ZeroVector;
	CurrentOffset = FVector2D::ZeroVector;
	CursorDevice = INPUTDEVICEID_NONE;
	bUseCursorClick = false;
}

void FTBGamepadInput::Tick(float Delta, FSlateApplication& App, TSharedRef<ICursor> Cursor)
{
	auto* PC = Player(App);
	const bool bPad = TB::UsingGamepad();
	// ほかのパッドが接続中でも、カーソルを動かしていた機器が抜けたら止める。
	const bool bDisconnected = CursorDevice.IsValid() &&
	    IPlatformInputDeviceMapper::Get().GetInputDeviceConnectionState(CursorDevice) == EInputDeviceConnectionState::Disconnected;
	if (!PC || !PC->bShowMouseCursor || PC->IsMoveInputIgnored() || !bPad || bDisconnected) bLobbyPointer = false;
	if (!bPad || bDisconnected || !CanPoint(App))
	{
		ResetCursor();
		return;
	}
	if (!bUseCursorClick)
		if (auto* HUD = Cast<ATBHUD>(PC->GetHUD())) HUD->FocusMenu(bLobbyPointer);
	TGuardValue<bool> Guard(bSynthetic, true);
	FAnalogCursor::Tick(Delta, App, Cursor);
	// カーソル下のスクロール欄へ、右スティックの傾きに合わせてホイール入力を渡す。
	const float Scroll = -GetAnalogValues(EAnalogStick::Right).Y;
	if (FMath::Abs(Scroll) > FMath::Max(.12f, DeadZone)) App.OnMouseWheel(Scroll * 12.f * Delta);
}

bool FTBGamepadInput::HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent*)
{
	return HandleMouseButtonDownEvent(App, Event);
}

bool FTBGamepadInput::HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!Event.GetCursorDelta().IsNearlyZero()) HandleMouseButtonDownEvent(App, Event);
	return false;
}

bool FTBGamepadInput::HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event)
{
	if (!bSynthetic && IsRelevantInput(Event) && Player(App))
	{
		TB::NoteInputDevice(false, Event.GetInputDeviceId());
		ResetCursor();
		Viewport->SetShowMenuFocus(false);
	}
	return false;
}

bool FTBGamepadInput::HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event)
{
	if (!Event.GetKey().IsGamepadKey() || !Player(App) || !IsRelevantInput(Event)) return false;
	const auto* Settings = UTBGameUserSettings::Get();
	const float Threshold = Settings ? Settings->GetStickDeadZone() : .25f;
	const bool bTilt = FMath::Abs(Event.GetAnalogValue()) > FMath::Max(.12f, Threshold);
	if (bTilt) TB::NoteInputDevice(true, Event.GetInputDeviceId());
	if (!CanPoint(App)) return false;
	const bool bScroll = Event.GetKey() == EKeys::Gamepad_RightY;
	if (!bScroll && Event.GetKey() != EKeys::Gamepad_LeftX && Event.GetKey() != EKeys::Gamepad_LeftY) return false;
	if (CursorDevice != Event.GetInputDeviceId())
	{
		if (!bTilt) return false;
		ResetCursor();
		CursorDevice = Event.GetInputDeviceId();
	}
	SetDeadZone(Threshold);
	if (bTilt && !bScroll)
	{
		bUseCursorClick = true;
		Viewport->SetShowMenuFocus(false);
	}
	return FAnalogCursor::HandleAnalogInputEvent(App, Event);
}

bool FTBGamepadInput::HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event)
{
	if (!IsRelevantInput(Event)) return false;
	if (Event.GetKey() != EKeys::Virtual_Gamepad_Accept.GetVirtualKey())
		return Event.GetKey().IsGamepadKey() && CanPoint(App) && FAnalogCursor::HandleKeyUpEvent(App, Event);
	if (!bClickHeld) return false;
	bClickHeld = false;
	TGuardValue<bool> Guard(bSynthetic, true);
	return FAnalogCursor::HandleKeyUpEvent(App, Event);
}

bool FTBGamepadInput::HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event)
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
	// 入力待ち中は、メニューやチャットのショートカットより割り当てを優先する。
	if (auto* Menu = CapturingMenu(App, GetOwnerUserIndex()))
	{
		if (!Event.IsRepeat()) Menu->ReceiveCapturedKey(Key);
		return true;
	}
	if (!Key.IsGamepadKey())
	{
		if (App.GetNavigationDirectionFromKey(Event) != EUINavigation::Invalid || Key == EKeys::Enter || Key == EKeys::SpaceBar)
			Viewport->SetShowMenuFocus(true);
		return false;
	}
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
		ResetCursor();
		Viewport->SetShowMenuFocus(true);
		HUD->FocusMenu(true);
		return true;
	}
	if (!CanPoint(App)) return false;
	if (Key == EKeys::Gamepad_DPad_Up || Key == EKeys::Gamepad_DPad_Down || Key == EKeys::Gamepad_DPad_Left || Key == EKeys::Gamepad_DPad_Right)
	{
		ResetCursor();
		Viewport->SetShowMenuFocus(true);
		if (HUD) HUD->FocusMenu(bLobbyPointer);
		// ロビー画面がまだ組み上がっていない間、方向入力を準備・開始に流さない。
		if (bLobbyPointer && !Viewport->GetGameViewportWidget()->HasFocusedDescendants()) return true;
	}
	if (Key != EKeys::Virtual_Gamepad_Accept.GetVirtualKey()) return FAnalogCursor::HandleKeyDownEvent(App, Event);
	if (!bUseCursorClick)
	{
		Viewport->SetShowMenuFocus(true);
		return false;
	}
	if (!Event.IsRepeat()) bClickHeld = true;
	TGuardValue<bool> Guard(bSynthetic, true);
	return FAnalogCursor::HandleKeyDownEvent(App, Event);
}

APlayerController* FTBGamepadInput::Player(FSlateApplication& App) const
{
	const auto* Client = Viewport.Get();
	const auto Widget = Client ? Client->GetGameViewportWidget() : nullptr;
	if (!App.IsActive() || !Widget || (!Widget->HasKeyboardFocus() && !Widget->HasFocusedDescendants())) return nullptr;
	return Client->GetWorld() ? Client->GetWorld()->GetFirstPlayerController() : nullptr;
}

bool FTBGamepadInput::CanPoint(FSlateApplication& App) const
{
	const auto* PC = Player(App);
	if (!PC || !PC->bShowMouseCursor) return false;
	if (const auto* Controller = Cast<ATBController>(PC); Controller && Controller->IsChatOpen()) return false;
	if (CapturingMenu(App, GetOwnerUserIndex())) return false;
	return !PC->IsA<ATBController>() || PC->IsMoveInputIgnored() || bLobbyPointer;
}
