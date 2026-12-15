// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Framework/Application/AnalogCursor.h"

class APlayerController;
class UTBGameViewportClient;

/** ゲーム画面ごとの入力機器判定、アナログカーソル、メニュー操作。 */
class FTBGamepadInput : public FAnalogCursor
{
public:
	explicit FTBGamepadInput(UTBGameViewportClient* InViewport);
	virtual void Tick(float Delta, FSlateApplication& App, TSharedRef<ICursor> Cursor) override;
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& App, const FPointerEvent& Event, const FPointerEvent*) override;
	virtual bool HandleMouseMoveEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& App, const FPointerEvent& Event) override;
	virtual bool HandleAnalogInputEvent(FSlateApplication& App, const FAnalogInputEvent& Event) override;
	virtual bool HandleKeyUpEvent(FSlateApplication& App, const FKeyEvent& Event) override;
	virtual bool HandleKeyDownEvent(FSlateApplication& App, const FKeyEvent& Event) override;
private:
	APlayerController* Player(FSlateApplication& App) const;
	bool CanPoint(FSlateApplication& App) const;
	void ResetCursor();
	FInputDeviceId CursorDevice = INPUTDEVICEID_NONE;
	bool bSynthetic = false;
	bool bUseCursorClick = false;
	bool bClickHeld = false;
	bool bLobbyPointer = false;
	TWeakObjectPtr<UTBGameViewportClient> Viewport;
};
