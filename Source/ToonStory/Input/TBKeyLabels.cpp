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

#if WITH_TB_STEAM
#include "OnlineSubsystem.h"
#include "OnlineSubsystemNames.h"
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

namespace
{
	bool bPadActive = false;
	int32 DetectedStyle = 1;
	FInputDeviceId LastPad = INPUTDEVICEID_NONE;

#if WITH_TB_STEAM
	bool bSteamLabels = false;

	// UE に Xbox として届いたボタンの元の印字を調べる。複数台で特定できない時は手動設定を優先。
	int32 SteamStyle()
	{
		auto* Input = bSteamLabels ? SteamInput() : nullptr;
		if (!Input) return 1;
		InputHandle_t Handles[STEAM_INPUT_MAX_COUNT];
		if (Input->GetConnectedControllers(Handles) != 1) return 1;
		auto Origin = Input->GetActionOriginFromXboxOrigin(Handles[0], k_EXboxOrigin_A);
		// 同梱 SDK より新しい機種は、Steam に既知のボタンへ変換してもらう。
		if (Origin >= k_EInputActionOrigin_Count)
			Origin = Input->TranslateActionOrigin(k_ESteamInputType_Unknown, Origin);
		if (Origin == k_EInputActionOrigin_Switch_B) return 3;
		if (Origin == k_EInputActionOrigin_Switch_A) return 4;
		if (Origin == k_EInputActionOrigin_PS4_X || Origin == k_EInputActionOrigin_PS5_X) return 2;
		return 1;
	}
#endif

	int32 DeviceStyle(FInputDeviceId Device)
	{
		const auto Info = FInputDeviceRegistry::FindDescriptor(Device);
#if WITH_TB_STEAM
		if (!Info || Info->HardwareDeviceIdentifier == TEXT("XInputController")) return SteamStyle();
#endif
		if (!Info) return 1;
		const FString Id = Info->InputDeviceName.ToString() + Info->HardwareDeviceIdentifier.ToString();
		if (Id.Contains(TEXT("Nintendo")) || Id.Contains(TEXT("Switch")) || Id.Contains(TEXT("Pro Controller"))) return 3;
		if (Id.Contains(TEXT("DualSense")) || Id.Contains(TEXT("DualShock")) || Id.Contains(TEXT("PlayStation")) ||
		    Id.Contains(TEXT("PS4")) || Id.Contains(TEXT("PS5"))) return 2;
		return 1;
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
		const auto* Settings = UTBGameUserSettings::Get();
		const int32 Style = Settings ? Settings->GetButtonStyle() : 0;
		const int32 Layout = Style == 0 ? DetectedStyle : Style;
		// Steam Input の AB・XY 入れ替えは表記だけで吸収し、入力を二重に変換しない。
		struct FLabels { const TCHAR* Xbox; const TCHAR* PS; const TCHAR* Nintendo; bool bFace = false; };
		static const TMap<FKey, FLabels> Labels = {
		    {EKeys::Gamepad_Left2D, {TEXT("LS"), TEXT("LS"), TEXT("LS")}},
		    {EKeys::Gamepad_Right2D, {TEXT("RS"), TEXT("RS"), TEXT("RS")}},
		    {EKeys::Gamepad_LeftThumbstick, {TEXT("LSB"), TEXT("L3"), TEXT("L3")}},
		    {EKeys::Gamepad_RightThumbstick, {TEXT("RSB"), TEXT("R3"), TEXT("R3")}},
		    {EKeys::Gamepad_DPad_Up, {TEXT("↑"), TEXT("↑"), TEXT("↑")}},
		    {EKeys::Gamepad_DPad_Down, {TEXT("↓"), TEXT("↓"), TEXT("↓")}},
		    {EKeys::Gamepad_DPad_Left, {TEXT("←"), TEXT("←"), TEXT("←")}},
		    {EKeys::Gamepad_DPad_Right, {TEXT("→"), TEXT("→"), TEXT("→")}},
		    {EKeys::Gamepad_LeftTrigger, {TEXT("LT"), TEXT("L2"), TEXT("ZL")}},
		    {EKeys::Gamepad_RightTrigger, {TEXT("RT"), TEXT("R2"), TEXT("ZR")}},
		    {EKeys::Gamepad_LeftShoulder, {TEXT("LB"), TEXT("L1"), TEXT("L")}},
		    {EKeys::Gamepad_RightShoulder, {TEXT("RB"), TEXT("R1"), TEXT("R")}},
		    {EKeys::Gamepad_FaceButton_Bottom, {TEXT("A"), TEXT("×"), TEXT("B"), true}},
		    {EKeys::Gamepad_FaceButton_Right, {TEXT("B"), TEXT("○"), TEXT("A"), true}},
		    {EKeys::Gamepad_FaceButton_Left, {TEXT("X"), TEXT("□"), TEXT("Y"), true}},
		    {EKeys::Gamepad_FaceButton_Top, {TEXT("Y"), TEXT("△"), TEXT("X"), true}},
		    {EKeys::Gamepad_Special_Left, {TEXT("−"), TEXT("Share"), TEXT("−")}},
		    {EKeys::Gamepad_Special_Right, {TEXT("+"), TEXT("Options"), TEXT("+")}}};
		if (const auto* Label = Labels.Find(Key))
		{
			if (Layout == 2) return Label->PS;
			if (Layout == 3 || (Layout == 4 && !Label->bFace)) return Label->Nintendo;
			return Label->Xbox;
		}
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

void TB::EnableSteamLabels(bool bEnable)
{
#if WITH_TB_STEAM
	if (bEnable == bSteamLabels || !IsRunningGame()) return;
	if (bEnable)
	{
		const auto* Online = IOnlineSubsystem::Get();
		bSteamLabels = Online && Online->GetSubsystemName() == STEAM_SUBSYSTEM && SteamInput() && SteamInput()->Init(false);
	}
	else
	{
		if (SteamInput()) SteamInput()->Shutdown();
		bSteamLabels = false;
	}
	LastPad = INPUTDEVICEID_NONE;
#endif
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
			DetectedStyle = 1;
			for (FInputDeviceId Device : Devices)
				if ((DetectedStyle = DeviceStyle(Device)) != 1) break;
		}
	}
	return bConnected;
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
		DetectedStyle = DeviceStyle(Device);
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
	if (PC && UsingGamepad()) return TBText::GetLanguage() == TEXT("en") ? TEXT("Left Stick") : TEXT("左スティック");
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
