// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Core/TBGameUserSettings.h"
#include "Input/TBKeyLabels.h"
#include "TBOptionRow.h"
#include "TBOptionsMenu.h"
#include "TBOptionsPages.h"

void TBOptionsPages::BuildControls(UTBOptionsMenu& Menu, UTBGameUserSettings& Settings)
{
	const auto& Controls = TB::ConfigData().Controls;
	const bool bEnglish = TBText::GetLanguage() == TEXT("en");
	auto Label = [bEnglish](const TCHAR* Japanese, const TCHAR* English) { return FText::FromString(bEnglish ? English : Japanese); };
	auto Slider = [&](FText Text, const FTBNumberSetting& Range, auto Get, auto Set, bool bPad = true)
	{
		auto* Row = Menu.AddRow(TBOptionsPage::Controls, Text, true);
		Row->VisibleFor = [&Menu, bPad] { return Menu.UsesGamepadControls() == bPad; };
		auto Read = [&Settings, Get] { return (Settings.*Get)(); };
		Row->Value = [Read, Range] { return FString::Printf(TEXT("%.*f"), Range.Step < .1f ? 2 : 1, Read()); };
		Row->Fill = [Read, Range] { return Fraction(Read(), Range.Min, Range.Max); };
		BindSlider(*Row, Range.Min, Range.Max, Range.Step, [&Settings, Set](float Value) { (Settings.*Set)(Value); },
		           nullptr, [&Settings] { Settings.SaveSettings(); });
	};
	auto Invert = [&](FText Text, bool bPad)
	{
		auto* Row = Menu.AddRow(TBOptionsPage::Controls, Text, false);
		Row->VisibleFor = [&Menu, bPad] { return Menu.UsesGamepadControls() == bPad; };
		Row->Value = [&Settings, bPad] { return OnOff(bPad ? Settings.IsStickYInverted() : Settings.IsMouseYInverted()); };
		Row->Choices = ToggleChoices;
		Row->Select = [&Settings, bPad](int32 Index)
		{
			if (bPad) Settings.SetStickYInverted(Index != 0);
			else Settings.SetMouseYInverted(Index != 0);
			Settings.SaveSettings();
		};
	};

	const FString Keyboard = Label(TEXT("キーボード・マウス"), TEXT("Keyboard / Mouse")).ToString();
	const FString Gamepad = Label(TEXT("コントローラー"), TEXT("Controller")).ToString();
	const TArray<FString> Devices = {bEnglish ? TEXT("Auto") : TEXT("自動"), Keyboard, Gamepad};
	auto* Device = Menu.AddRow(TBOptionsPage::Controls, Label(TEXT("設定する機器"), TEXT("Edit controls for")), false);
	Device->Value = [&Menu, Devices] { return Devices[Menu.ControlDeviceIndex()]; };
	Device->Choices = [Devices] { return Devices; };
	Device->Select = [&Menu](int32 Index) { Menu.SelectGamepadControls(Index ? TOptional<bool>(Index == 2) : TOptional<bool>()); };

	using S = UTBGameUserSettings;
	Slider(TBText::Get(TEXT("Options.MouseSensitivity")), Controls.MouseSensitivity, &S::GetMouseSensitivity, &S::SetMouseSensitivity, false);
	Invert(TBText::Get(TEXT("Options.InvertY")), false);
	Slider(Label(TEXT("右スティック感度"), TEXT("Look sensitivity")), Controls.StickSensitivity, &S::GetStickSensitivity, &S::SetStickSensitivity);
	Invert(Label(TEXT("右スティック上下反転"), TEXT("Invert stick Y")), true);
	Slider(Label(TEXT("デッドゾーン"), TEXT("Stick dead zone")), Controls.StickDeadZone, &S::GetStickDeadZone, &S::SetStickDeadZone);
	Slider(Label(TEXT("振動の強さ"), TEXT("Vibration")), Controls.Rumble, &S::GetRumble, &S::SetRumble);
	auto PadChoice = [&](FText Text, TArray<FString> Choices, auto Get, auto Set)
	{
		auto* Row = Menu.AddRow(TBOptionsPage::Controls, Text, false);
		Row->VisibleFor = [&Menu] { return Menu.UsesGamepadControls(); };
		Row->Choices = [Choices] { return Choices; };
		Row->Value = [&Settings, Choices, Get] { return Choices[(Settings.*Get)()]; };
		Row->Select = [&Settings, Set](int32 Index) { Set(Index); Settings.SaveSettings(); };
	};
	PadChoice(Label(TEXT("ダッシュ操作"), TEXT("Sprint mode")), {bEnglish ? TEXT("Hold") : TEXT("長押し"), bEnglish ? TEXT("Toggle") : TEXT("切り替え")},
	          &S::UsesToggleSprint, [&Settings](int32 Index) { Settings.SetToggleSprint(Index == 1); });
	PadChoice(Label(TEXT("ボタン表記"), TEXT("Button icons")), {bEnglish ? TEXT("Auto") : TEXT("自動"), TEXT("Xbox"), TEXT("PlayStation"),
	          bEnglish ? TEXT("Nintendo (B confirm)") : TEXT("Nintendo (B決定)"), bEnglish ? TEXT("Nintendo (A confirm)") : TEXT("Nintendo (A決定)")},
	          &S::GetButtonStyle, [&Settings](int32 Index) { Settings.SetButtonStyle(Index); });

	const TCHAR* SectionKeys[] = {TEXT("Keys.Common"), TEXT("Keys.Human"), TEXT("Keys.Toy"), TEXT("Keys.Lobby"), TEXT("Keys.Results")};
	int32 SectionIndex = 0;
	for (const TB::FKeySection& Section : TB::KeySections())
	{
		Menu.AddHeading(TBOptionsPage::Controls, TBText::Get(SectionKeys[SectionIndex++]));
		for (const TB::FKeyRowInfo& Row : Section.Rows)
		{
			Menu.AddKeyRow(TBOptionsPage::Controls, TBText::Get(*(FString(TEXT("Keys.Action.")) + Row.Name.ToString())), Row.Name);
		}
	}
}
