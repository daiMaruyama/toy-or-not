// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Input/TBGamepadEmotes.h"
#include "Character/TBCharacter.h"
#include "Core/TBController.h"
#include "Input/TBInputSettings.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBGuideRow.h"

static ETBEmoteKind EmoteKindFor(FName Action)
{
	static const TMap<FName, ETBEmoteKind> Kinds = {{TB::Keys::EmoteWave, ETBEmoteKind::Wave}, {TB::Keys::EmoteCheer, ETBEmoteKind::Cheer},
	    {TB::Keys::EmoteDance, ETBEmoteKind::Dance}, {TB::Keys::EmoteSurprise, ETBEmoteKind::Surprise}, {TB::Keys::EmoteHairDisappear, ETBEmoteKind::HairDisappear}};
	return Kinds.FindRef(Action);
}

void FTBGamepadEmotes::Tick(ATBController& Controller, TArray<FTBGuideLine>& Choices)
{
	auto* Character = Controller.GetPawn<ATBCharacter>();
	if (!Character || Controller.IsChatOpen() || Controller.IsLeaveMenuOpen() || !Character->CanRequestEmote())
		Choices.Reset();
	else
		Choices.RemoveAll([Character](const FTBGuideLine& Line) { return !Character->SupportsEmoteKind(EmoteKindFor(Line.Action)); });
	if (Choices.IsEmpty())
	{
		*this = {};
		return;
	}
	const FKey Hold = EKeys::Gamepad_DPad_Up;
	Update(*Character, Choices, Controller.GetInputKeyTimeDown(Hold), Controller.GetInputAnalogKeyState(EKeys::Gamepad_RightY),
	       Controller.WasInputKeyJustReleased(Hold));
}

void FTBGamepadEmotes::Update(ATBCharacter& Character, const TArray<FTBGuideLine>& Choices, float HeldSeconds, float StickY, bool bReleased)
{
	if (HeldSeconds <= 0.f || bReleased) bCanceled = false;
	if (!bReleased && !bCanceled && HeldSeconds >= FMath::Max(.1f, GetDefault<UTBInputSettings>()->EmoteHoldSeconds))
	{
		if (!Choices.IsValidIndex(Selected))
		{
			Selected = 0;
			bTilted = false;
		}
		if (!bTilted && FMath::Abs(StickY) > .6f)
		{
			const int32 Count = Choices.Num();
			Selected = (Selected + (StickY > 0 ? -1 : 1) + Count) % Count;
			bTilted = true;
		}
		if (FMath::Abs(StickY) < .3f) bTilted = false;
		return;
	}
	if (bReleased && Choices.IsValidIndex(Selected)) Character.RequestEmote(EmoteKindFor(Choices[Selected].Action));
	Selected = INDEX_NONE;
}

bool FTBGamepadEmotes::HandleShortcut(const FKey& Key, ATBCharacter* Character)
{
	// 隠しダンスは候補を開いている間だけ受け取り、通常の割り当てには渡さない。
	const bool bSecretDance = Key == EKeys::Gamepad_FaceButton_Top;
	if (Selected == INDEX_NONE || (!bSecretDance && Key != EKeys::Gamepad_FaceButton_Right)) return false;
	Selected = INDEX_NONE;
	bCanceled = true;
	if (bSecretDance && Character) Character->RequestEmote(ETBEmoteKind::WildDance);
	return true;
}
