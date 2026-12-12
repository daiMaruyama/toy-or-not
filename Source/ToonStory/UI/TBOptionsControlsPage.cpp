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
	auto* Device = Menu.AddRow(TBOptionsPage::Controls, Label(TEXT("操作機器"), TEXT("Input device")), false);
	Device->Value = [&Menu, Keyboard, Gamepad] { return Menu.UsesGamepadControls() ? Gamepad : Keyboard; };
	Device->Choices = [Keyboard, Gamepad] { return TArray<FString>{Keyboard, Gamepad}; };
	Device->Select = [&Menu](int32 Index) { Menu.SelectGamepadControls(Index == 1); };

	using S = UTBGameUserSettings;
	Slider(TBText::Get(TEXT("Options.MouseSensitivity")), Controls.MouseSensitivity, &S::GetMouseSensitivity, &S::SetMouseSensitivity, false);
	Invert(TBText::Get(TEXT("Options.InvertY")), false);
	Slider(Label(TEXT("右スティック感度"), TEXT("Look sensitivity")), Controls.StickSensitivity, &S::GetStickSensitivity, &S::SetStickSensitivity);
	Invert(Label(TEXT("右スティック上下反転"), TEXT("Invert stick Y")), true);
	Slider(Label(TEXT("デッドゾーン"), TEXT("Stick dead zone")), Controls.StickDeadZone, &S::GetStickDeadZone, &S::SetStickDeadZone);
	Slider(Label(TEXT("振動の強さ"), TEXT("Vibration")), Controls.Rumble, &S::GetRumble, &S::SetRumble);
	auto* Style = Menu.AddRow(TBOptionsPage::Controls, Label(TEXT("ボタン表記"), TEXT("Button icons")), false);
	const TArray<FString> Styles = {bEnglish ? TEXT("Auto") : TEXT("自動"), TEXT("Xbox"), TEXT("PlayStation")};
	Style->VisibleFor = [&Menu] { return Menu.UsesGamepadControls(); };
	Style->Choices = [Styles] { return Styles; };
	Style->Value = [&Settings, Styles] { return Styles[Settings.GetButtonStyle()]; };
	Style->Select = [&Settings](int32 Index) { Settings.SetButtonStyle(Index); Settings.SaveSettings(); };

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
