// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Input/TBKeyLabels.h"
#include "Core/TBGameUserSettings.h"
#include "GenericPlatform/InputDeviceRegistry.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/TBInputSettings.h"
#include "UI/TBUIText.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "PlayerMappableKeySettings.h"
#include "UserSettings/EnhancedInputUserSettings.h"

namespace
{
	bool bPadActive = false;
	bool bPlayStation = false;
	FInputDeviceId LastPad = INPUTDEVICEID_NONE;

	bool IsPlayStation(FInputDeviceId Device)
	{
		const auto Info = FInputDeviceRegistry::FindDescriptor(Device);
		if (!Info) return false;
		const FString Id = Info->InputDeviceName.ToString() + Info->HardwareDeviceIdentifier.ToString();
		return Id.Contains(TEXT("DualSense")) || Id.Contains(TEXT("DualShock")) || Id.Contains(TEXT("PlayStation")) ||
		       Id.Contains(TEXT("PS4")) || Id.Contains(TEXT("PS5"));
	}

	// 印の中身がこれより長ければ、印とみなさない。
	constexpr int32 MaxTokenLength = 64;

	// UserSettingsがまだ引けないとき（接続直後など）のために、IMCに書いた既定のキー（パッドでないもの）を返す。
	FKey DefaultKey(FName MappingName, bool bGamepad)
	{
		for (const UInputMappingContext* Context : GetDefault<UTBInputSettings>()->GetAllContexts())
		{
			for (const FEnhancedActionKeyMapping& Mapping : Context->GetMappings())
			{
				const UPlayerMappableKeySettings* Settings = Mapping.GetPlayerMappableKeySettings();
				if (Settings && Settings->Name == MappingName && Mapping.Key.IsGamepadKey() == bGamepad)
				{
					return Mapping.Key;
				}
			}
		}
		return EKeys::Invalid;
	}
}

const TArray<FName>& TB::Keys::All()
{
	static const TArray<FName> Names = {MoveForward, MoveBack, MoveLeft, MoveRight, Jump, PushToTalk, EmoteWave, EmoteCheer, EmoteDance, EmoteSurprise, EmoteHairDisappear, GuideToggle, HumanCrouch, HumanInteract,
	                                    HumanDrop, HumanGaze, ToyFall, ToySprint, ToyInteract, ToyPush, ToyTaunt, LobbyReady, LobbyStart, ResultsNext};
	return Names;
}

const TArray<TB::FKeySection>& TB::KeySections()
{
	static TArray<FKeySection> Sections;
	static uint32 Revision = MAX_uint32;
	if (Revision == TBText::GetRevision() && !Sections.IsEmpty()) return Sections;
	Sections = {
	    {TBText::String(TEXT("Keys.Common")),
	     {{Keys::MoveForward, TBText::String(TEXT("Keys.Action.Common_Move_Forward"))},
	      {Keys::MoveBack, TBText::String(TEXT("Keys.Action.Common_Move_Back"))},
	      {Keys::MoveLeft, TBText::String(TEXT("Keys.Action.Common_Move_Left"))},
	      {Keys::MoveRight, TBText::String(TEXT("Keys.Action.Common_Move_Right"))},
	      {Keys::Jump, TBText::String(TEXT("Keys.Action.Common_Jump"))},
	      {Keys::PushToTalk, TBText::String(TEXT("Keys.Action.Common_PushToTalk"))},
	      {Keys::EmoteWave, TBText::String(TEXT("Keys.Action.Common_EmoteWave"))},
	      {Keys::EmoteCheer, TBText::String(TEXT("Keys.Action.Common_EmoteCheer"))},
	      {Keys::EmoteDance, TBText::String(TEXT("Keys.Action.Common_EmoteDance"))},
	      {Keys::EmoteSurprise, TBText::String(TEXT("Keys.Action.Common_EmoteSurprise"))}, {Keys::EmoteHairDisappear, TBText::String(TEXT("Keys.Action.Common_EmoteHairDisappear"))},
	      {Keys::GuideToggle, TBText::String(TEXT("Keys.Action.Common_GuideToggle"))}}},
	    {TBText::String(TEXT("Keys.Human")),
	     {{Keys::HumanCrouch, TBText::String(TEXT("Keys.Action.Human_Crouch"))},
	      {Keys::HumanInteract, TBText::String(TEXT("Keys.Action.Human_Interact"))},
	      {Keys::HumanDrop, TBText::String(TEXT("Keys.Action.Human_Drop"))},
	      {Keys::HumanGaze, TBText::String(TEXT("Keys.Action.Human_Gaze"))}}},
	    {TBText::String(TEXT("Keys.Toy")),
	     {{Keys::ToyFall, TBText::String(TEXT("Keys.Action.Toy_Fall"))},
	      {Keys::ToySprint, TBText::String(TEXT("Keys.Action.Toy_Sprint"))},
	      {Keys::ToyInteract, TBText::String(TEXT("Keys.Action.Toy_Interact"))},
	      {Keys::ToyPush, TBText::String(TEXT("Keys.Action.Toy_Push"))},
	      {Keys::ToyTaunt, TBText::String(TEXT("Keys.Action.Toy_Taunt"))}}},
	    {TBText::String(TEXT("Keys.Lobby")), {{Keys::LobbyReady, TBText::String(TEXT("Keys.Action.Lobby_Ready"))}, {Keys::LobbyStart, TBText::String(TEXT("Keys.Action.Lobby_Start"))}}},
	    {TBText::String(TEXT("Keys.Results")), {{Keys::ResultsNext, TBText::String(TEXT("Keys.Action.Results_Next"))}}},
	};
	Revision = TBText::GetRevision();
	return Sections;
}

FString TB::FormatKey(const FKey& Key)
{
	if (!Key.IsValid())
	{
		return TBText::String(TEXT("Keys.Unbound"));
	}
	if (Key.IsGamepadKey())
	{
		static const TMap<FKey, TPair<FString, FString>> Labels = {
		    {EKeys::Gamepad_Left2D, {TEXT("LS"), TEXT("LS")}}, {EKeys::Gamepad_Right2D, {TEXT("RS"), TEXT("RS")}},
		    {EKeys::Gamepad_LeftThumbstick, {TEXT("LSB"), TEXT("L3")}}, {EKeys::Gamepad_RightThumbstick, {TEXT("RSB"), TEXT("R3")}},
		    {EKeys::Gamepad_DPad_Up, {TEXT("↑"), TEXT("↑")}}, {EKeys::Gamepad_DPad_Down, {TEXT("↓"), TEXT("↓")}},
		    {EKeys::Gamepad_DPad_Left, {TEXT("←"), TEXT("←")}}, {EKeys::Gamepad_DPad_Right, {TEXT("→"), TEXT("→")}},
		    {EKeys::Gamepad_LeftTrigger, {TEXT("LT"), TEXT("L2")}}, {EKeys::Gamepad_RightTrigger, {TEXT("RT"), TEXT("R2")}},
		    {EKeys::Gamepad_LeftShoulder, {TEXT("LB"), TEXT("L1")}}, {EKeys::Gamepad_RightShoulder, {TEXT("RB"), TEXT("R1")}},
		    {EKeys::Gamepad_FaceButton_Bottom, {TEXT("A"), TEXT("×")}}, {EKeys::Gamepad_FaceButton_Right, {TEXT("B"), TEXT("○")}},
		    {EKeys::Gamepad_FaceButton_Left, {TEXT("X"), TEXT("□")}}, {EKeys::Gamepad_FaceButton_Top, {TEXT("Y"), TEXT("△")}},
		    {EKeys::Gamepad_Special_Left, {TEXT("View"), TEXT("Share")}}, {EKeys::Gamepad_Special_Right, {TEXT("Menu"), TEXT("Options")}}};
		const auto* Settings = UTBGameUserSettings::Get();
		const int32 Style = Settings ? Settings->GetButtonStyle() : 0;
		const bool bPS = Style == 0 ? bPlayStation : Style == 2;
		if (const auto* Label = Labels.Find(Key)) return bPS ? Label->Value : Label->Key;
	}
	if (Key == EKeys::LeftMouseButton) return TBText::String(TEXT("Keys.MouseLeft"));
	if (Key == EKeys::RightMouseButton) return TBText::String(TEXT("Keys.MouseRight"));
	if (Key == EKeys::SpaceBar)
	{
		return TEXT("Space");
	}
	if (Key == EKeys::LeftShift)
	{
		return TEXT("Shift");
	}
	if (Key == EKeys::RightShift)
	{
		return TBText::String(TEXT("Keys.RightShift"));
	}
	if (Key == EKeys::LeftControl)
	{
		return TEXT("Ctrl");
	}
	if (Key == EKeys::RightControl)
	{
		return TBText::String(TEXT("Keys.RightCtrl"));
	}
	if (Key == EKeys::LeftAlt)
	{
		return TEXT("Alt");
	}
	if (Key == EKeys::RightAlt)
	{
		return TBText::String(TEXT("Keys.RightAlt"));
	}
	return Key.GetDisplayName(false).ToString();
}

// FindCurrentMappingForSlotとFindMappingsInRowは、行を作る副作用や警告があるので使わない。
// キーボード側かどうかは今のキーではなく既定のキーで決める（外した枠もキーボード側のまま）。
bool TB::FindKeyboardKey(const APlayerController* PC, FName MappingName, FKeyboardKey& Out)
{
	return FindDeviceKey(PC, MappingName, Out, false);
}

bool TB::GamepadConnected()
{
	static uint64 LastFrame = MAX_uint64;
	static bool bConnected = false;
	if (LastFrame != GFrameCounter)
	{
		LastFrame = GFrameCounter;
		const bool bAttached = FSlateApplication::IsInitialized() && FSlateApplication::Get().IsGamepadAttached();
		if (bAttached != bConnected)
		{
			bPadActive = bConnected = bAttached;
			LastPad = INPUTDEVICEID_NONE;
			TArray<FInputDeviceId> Devices;
			if (bAttached) IPlatformInputDeviceMapper::Get().GetAllConnectedInputDevices(Devices);
			bPlayStation = Devices.ContainsByPredicate(IsPlayStation);
		}
	}
	return bConnected;
}

FString TB::PadChatKey(bool bLobby)
{
	return FormatKey(EKeys::Gamepad_DPad_Left) + (bLobby ? TEXT(", ") + FormatKey(EKeys::Gamepad_FaceButton_Left) : FString());
}

bool TB::UsingGamepad()
{
	GamepadConnected();
	return bPadActive;
}

void TB::NoteInputDevice(bool bPad, FInputDeviceId Device)
{
	GamepadConnected();
	bPadActive = bPad;
	if (bPad && Device.IsValid() && LastPad != Device)
	{
		bPlayStation = IsPlayStation(Device);
		LastPad = Device;
	}
}

bool TB::FindDeviceKey(const APlayerController* PC, FName MappingName, FKeyboardKey& Out, bool bGamepad)
{
	const ULocalPlayer* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const auto* Input = LocalPlayer ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer) : nullptr;
	const auto* User = Input ? Input->GetUserSettings() : nullptr;
	const auto* Profile = User ? User->GetActiveKeyProfile() : nullptr;
	const FKeyMappingRow* Row = Profile ? Profile->GetPlayerMappingRows().Find(MappingName) : nullptr;
	if (!Row)
	{
		return false;
	}
	const FPlayerKeyMapping* Best = nullptr;
	const FPlayerKeyMapping* Empty = nullptr;
	for (const FPlayerKeyMapping& Mapping : Row->Mappings)
	{
		if (Mapping.GetDefaultKey().IsGamepadKey() != bGamepad)
		{
			continue;
		}
		const FPlayerKeyMapping*& Slot = Mapping.GetCurrentKey().IsValid() ? Best : Empty;
		if (!Slot || Mapping.GetSlot() < Slot->GetSlot())
		{
			Slot = &Mapping;
		}
	}
	const FPlayerKeyMapping* Found = Best ? Best : Empty;
	if (!Found)
	{
		return false;
	}
	Out.Key = Found->GetCurrentKey();
	Out.DefaultKey = Found->GetDefaultKey();
	Out.Slot = static_cast<int32>(Found->GetSlot());
	Out.DeviceId = Found->GetHardwareDeviceId().HardwareDeviceIdentifier;
	return true;
}

FString TB::KeyLabel(const APlayerController* PC, FName MappingName)
{
	FKeyboardKey Row;
	const bool bGamepad = PC && UsingGamepad();
	if (FindDeviceKey(PC, MappingName, Row, bGamepad))
	{
		return FormatKey(Row.Key);
	}
	const FKey Default = DefaultKey(MappingName, bGamepad);
	return Default.IsValid() ? FormatKey(Default) : FString(TEXT("?"));
}

FString TB::MoveKeysLabel(const APlayerController* PC)
{
	if (PC && UsingGamepad()) return FormatKey(EKeys::Gamepad_Left2D);
	const FString Labels[] = {KeyLabel(PC, Keys::MoveForward), KeyLabel(PC, Keys::MoveLeft), KeyLabel(PC, Keys::MoveBack),
	                          KeyLabel(PC, Keys::MoveRight)};
	bool bAllSingle = true;
	bool bAllUnknown = true;
	for (const FString& Label : Labels)
	{
		bAllSingle &= Label.Len() == 1;
		bAllUnknown &= Label == TEXT("?");
	}
	// どれも引けないときは「????」ではなく「?」にする。
	return bAllUnknown ? FString(TEXT("?")) : FString::Join(Labels, bAllSingle ? TEXT("") : TEXT("/"));
}

FString TB::ExpandKeyTokens(const APlayerController* PC, const FString& Text)
{
	FString Result;
	int32 Pos = 0;
	while (Pos < Text.Len())
	{
		const int32 Close = Text.Find(TEXT("}"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Pos);
		if (Close == INDEX_NONE)
		{
			break;
		}
		// }の手前で一番近い{を名前の始まりにする。{{A}は{とAの印。
		int32 Open = INDEX_NONE;
		for (int32 Index = Close - 1; Index >= Pos; --Index)
		{
			if (Text[Index] == TEXT('{'))
			{
				Open = Index;
				break;
			}
		}
		if (Open == INDEX_NONE)
		{
			Result += Text.Mid(Pos, Close + 1 - Pos);
			Pos = Close + 1;
			continue;
		}
		// 名前テーブルを増やさないよう、既にある名前だけを引く。長すぎる中身は印とみなさない。
		const int32 NameLength = Close - Open - 1;
		const bool bCandidate = NameLength > 0 && NameLength <= MaxTokenLength;
		const FString NameText = bCandidate ? Text.Mid(Open + 1, NameLength) : FString();
		const FName Name = bCandidate ? FName(*NameText, FNAME_Find) : FName();
		Result += Text.Mid(Pos, Open - Pos);
		if (Keys::All().Contains(Name))
		{
			Result += KeyLabel(PC, Name);
		}
		else
		{
			// 知らない名前は{}ごと残す。スペルミスに気づけるよう、開発中はWarningを出す。
			UE_CLOG(bCandidate, LogTemp, Warning, TEXT("[ToonStoryInput] Unknown key token {%s} was left as is."), *NameText);
			Result += Text.Mid(Open, Close - Open + 1);
		}
		Pos = Close + 1;
	}
	return Result + Text.Mid(Pos);
}
