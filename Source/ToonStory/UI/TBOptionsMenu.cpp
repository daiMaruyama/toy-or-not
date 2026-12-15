// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBOptionsMenu.h"
#include "Audio/TBAudioSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Core/TBGameUserSettings.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "UserSettings/EnhancedInputUserSettings.h"
#include "Input/TBKeyLabels.h"
#include "Input/TBKeyPrompt.h"
#include "Input/TBKeyRemap.h"
#include "InputCoreTypes.h"
#include "TBKeyRow.h"
#include "TBOptionLabel.h"
#include "TBOptionRow.h"
#include "ToonStory.h"
#include "TBOptionsPages.h"
#include "TBPaperButtonWidget.h"
#include "TBUIText.h"

UTBOptionsMenu* UTBOptionsMenu::Create(APlayerController* Player)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_OptionsMenu.WBP_OptionsMenu_C");
	UClass* MenuClass = LoadClass<UTBOptionsMenu>(nullptr, Path);
	if (!MenuClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が見つからないので、設定画面を開けない"), Path);
		return nullptr;
	}
	auto* Menu = Player ? CreateWidget<UTBOptionsMenu>(Player, MenuClass) : nullptr;
	// 部品が足りずに作れなかった設定画面は返さない（閉じるボタンもないまま入力を取ってしまうため）。理由は Build がログに出す。
	return Menu && Menu->bBuilt ? Menu : nullptr;
}

UTBOptionsMenu* UTBOptionsMenu::Open(APlayerController* Player, TFunction<void()> OnClosed)
{
	auto* Menu = Create(Player);
	if (!Menu)
	{
		return nullptr;
	}
	Menu->Closed = MoveTemp(OnClosed);
	Menu->AddToViewport(50);
	Menu->Tabs[0]->SetKeyboardFocus();
	return Menu;
}

void UTBOptionsMenu::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	SetIsFocusable(true);
	if (auto* Settings = UTBGameUserSettings::Get())
	{
		if (!Build(*Settings))
		{
			return;
		}
		bBuilt = true;
		ShowPage(0);
		LanguageChangedHandle = TBText::OnLanguageChanged().AddUObject(this, &ThisClass::RefreshLocalizedText);
	}
}

bool UTBOptionsMenu::Build(UTBGameUserSettings& Settings)
{
	if (!ConfirmOverlay)
	{
		UE_LOG(LogToonStory, Error, TEXT("設定画面は WBP_OptionsMenu から作ること（UTBOptionsMenu::Create / Open）"));
		return false;
	}
	// 見た目は WBP が持つ。行・見出し・注記の WBP が 1 つでも無ければ、ページの中身は作らない。
	SliderRowClass = LoadClass<UTBOptionRow>(nullptr, TEXT("/Game/UI/Designer/WBP_OptionSliderRow.WBP_OptionSliderRow_C"));
	ChoiceRowClass = LoadClass<UTBOptionRow>(nullptr, TEXT("/Game/UI/Designer/WBP_OptionChoiceRow.WBP_OptionChoiceRow_C"));
	KeyRowClass = LoadClass<UTBKeyRow>(nullptr, TEXT("/Game/UI/Designer/WBP_KeyRow.WBP_KeyRow_C"));
	HeadingClass = LoadClass<UTBOptionLabel>(nullptr, TEXT("/Game/UI/Designer/WBP_OptionHeading.WBP_OptionHeading_C"));
	NoteClass = LoadClass<UTBOptionLabel>(nullptr, TEXT("/Game/UI/Designer/WBP_OptionNote.WBP_OptionNote_C"));
	if (!SliderRowClass || !ChoiceRowClass || !KeyRowClass || !HeadingClass || !NoteClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("設定の行の WBP（WBP_OptionSliderRow、WBP_OptionChoiceRow、WBP_KeyRow、WBP_OptionHeading、WBP_OptionNote）が見つからないので、設定画面を作らない"));
		return false;
	}

	// WBP の部品から、操作に使う配列とボタンを取り出す。
	Pages = {PageAudio, PageDisplay, PageControls, PageLanguage};
	PageRoots = {ScrollAudio, ScrollDisplay, ScrollControls, ScrollLanguage};
	ControlsScroll = ScrollControls;
	UTBPaperButton* const TabParts[] = {SettingsTab0, SettingsTab1, SettingsTab2, SettingsTab3};
	const TCHAR* TabKeys[] = {TEXT("Options.Audio"), TEXT("Options.Display"), TEXT("Options.Controls"), TEXT("Options.Language")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabParts); ++Index)
	{
		TabParts[Index]->SetCaption(TBText::Get(TabKeys[Index]));
		Tabs.Add(TabParts[Index]->GetButton());
	}
	ResetButton = SettingsReset->GetButton();
	CloseButton = SettingsClose->GetButton();
	JapaneseButton = LanguageJapanese->GetButton();
	EnglishButton = LanguageEnglish->GetButton();
	KeepButton = ConfirmKeep->GetButton();
	KeySwapButton = KeySwap->GetButton();
	KeyCancelButton = KeyCancel->GetButton();
	KeyCloseButton = KeyClose->GetButton();

	// 文字だけを入れる。
	TitleLabel->SetText(TBText::Get(TEXT("Options.Title")));
	SettingsReset->SetCaption(TBText::Get(TEXT("Options.ResetAll")));
	SettingsClose->SetCaption(TBText::Get(TEXT("Options.Close")));
	LanguageHeading->SetText(TBText::Get(TEXT("Options.DisplayLanguage")));
	LanguageJapanese->SetCaption(TBText::Get(TEXT("Language.Japanese")));
	LanguageEnglish->SetCaption(TBText::Get(TEXT("Language.English")));
	ConfirmHeading->SetText(TBText::Get(TEXT("Options.ConfirmTitle")));
	ConfirmKeep->SetCaption(TBText::Get(TEXT("Options.Keep")));
	ConfirmRevert->SetCaption(TBText::Get(TEXT("Options.Revert")));
	KeyHeading->SetText(TBText::Get(TEXT("Keys.Title")));
	KeySwap->SetCaption(TBText::Get(TEXT("Keys.Swap")));
	KeyCancel->SetCaption(TBText::Get(TEXT("Keys.Cancel")));
	KeyClose->SetCaption(TBText::Get(TEXT("Keys.Close")));

	// 押されたときの動き。
	Tabs[0]->OnClicked.AddDynamic(this, &ThisClass::ShowAudio);
	Tabs[1]->OnClicked.AddDynamic(this, &ThisClass::ShowDisplay);
	Tabs[2]->OnClicked.AddDynamic(this, &ThisClass::ShowControls);
	Tabs[3]->OnClicked.AddDynamic(this, &ThisClass::ShowLanguage);
	ResetButton->OnClicked.AddDynamic(this, &ThisClass::ResetPage);
	CloseButton->OnClicked.AddDynamic(this, &ThisClass::Close);
	JapaneseButton->OnClicked.AddDynamic(this, &ThisClass::SelectJapanese);
	EnglishButton->OnClicked.AddDynamic(this, &ThisClass::SelectEnglish);
	KeepButton->OnClicked.AddDynamic(this, &ThisClass::KeepVideoMode);
	ConfirmRevert->GetButton()->OnClicked.AddDynamic(this, &ThisClass::RevertVideoMode);
	KeySwapButton->OnClicked.AddDynamic(this, &ThisClass::SwapKey);
	KeyCancelButton->OnClicked.AddDynamic(this, &ThisClass::CancelKey);
	KeyCloseButton->OnClicked.AddDynamic(this, &ThisClass::CancelKey);

	TBOptionsPages::BuildAudio(*this, Settings);
	TBOptionsPages::BuildDisplay(*this, Settings);
	bPadAttached = TB::GamepadConnected();
	bGamepadControls = TB::UsingGamepad();
	TBOptionsPages::BuildControls(*this, Settings);
	return true;
}

UTBOptionRow* UTBOptionsMenu::AddRow(int32 PageIndex, const FText& Label, bool bBar)
{
	// 見た目は WBP が持つ。スライダー型と選択肢型は別の WBP（Build で読み込み済み）。
	auto* Row = CreateWidget<UTBOptionRow>(this, bBar ? SliderRowClass : ChoiceRowClass);
	Row->SetLabel(Label);
	// 変えたあとの音量・設定で鳴らす。ほかの行の表示も変わることがあるので、全部の行を更新する。
	Row->Changed = [this]
	{
		PlayClick();
		RefreshRows();
	};
	Pages[PageIndex]->AddChildToVerticalBox(Row);
	Rows.Add(Row);
	return Row;
}

void UTBOptionsMenu::AddNote(int32 PageIndex, const FText& Text)
{
	auto* Note = CreateWidget<UTBOptionLabel>(this, NoteClass);
	Note->SetText(Text);
	Pages[PageIndex]->AddChildToVerticalBox(Note);
}

UTBOptionLabel* UTBOptionsMenu::AddHeading(int32 PageIndex, const FText& Text)
{
	auto* Heading = CreateWidget<UTBOptionLabel>(this, HeadingClass);
	Heading->SetText(Text);
	Pages[PageIndex]->AddChildToVerticalBox(Heading);
	return Heading;
}

UTBKeyRow* UTBOptionsMenu::AddKeyRow(int32 PageIndex, const FText& Label, FName MappingName)
{
	auto* Row = CreateWidget<UTBKeyRow>(this, KeyRowClass);
	Row->Setup(Label, MappingName);
	Row->Pressed = [this, MappingName] { BeginKeyCapture(MappingName); };
	Row->Reset = [this, MappingName] { BeginKeyReset(MappingName); };
	Pages[PageIndex]->AddChildToVerticalBox(Row);
	KeyRows.Add(Row);
	return Row;
}

void UTBOptionsMenu::ShowPage(int32 Index)
{
	Page = FMath::Clamp(Index, 0, Pages.Num() - 1);
	if (Page == TBOptionsPage::Controls && !IsCapturing() && !ControlsOverride.IsSet()) bGamepadControls = TB::UsingGamepad();
	if (Page == TBOptionsPage::Audio)
	{
		SpeakerRefreshElapsed = 0.f;
		RefreshSpeakerRows();
	}
	UTBPaperButton* const TabParts[] = {SettingsTab0, SettingsTab1, SettingsTab2, SettingsTab3};
	for (int32 Other = 0; Other < PageRoots.Num(); ++Other)
	{
		PageRoots[Other]->SetVisibility(Other == Page ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
		const bool Selected = Other == Page;
		// 選ばれたタブの見た目は WBP の層が持つ。ここでは出し入れだけ。
		TabParts[Other]->SetSelected(Selected);
		if (Selected) PageHeading->SetText(TabParts[Other]->GetCaption());
	}
	ResetButton->SetVisibility(Page == TBOptionsPage::Language ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	if (Page == TBOptionsPage::Controls && ControlsScroll)
	{
		ControlsScroll->ScrollToStart();
	}
	if (Page == TBOptionsPage::Language)
	{
		const bool bEnglish = TBText::GetLanguage() == TEXT("en");
		LanguageJapanese->SetSelected(!bEnglish);
		LanguageEnglish->SetSelected(bEnglish);
	}
	RefreshRows();
}

void UTBOptionsMenu::ShowAudio()
{
	if (IsCapturing()) return;
	PlayClick();
	ShowPage(0);
}

void UTBOptionsMenu::ShowDisplay()
{
	if (IsCapturing()) return;
	PlayClick();
	ShowPage(1);
}

void UTBOptionsMenu::ShowControls()
{
	if (IsCapturing()) return;
	PlayClick();
	ShowPage(2);
}

void UTBOptionsMenu::ShowLanguage()
{
	if (IsCapturing()) return;
	PlayClick();
	ShowPage(TBOptionsPage::Language);
}

void UTBOptionsMenu::SelectJapanese() { SelectLanguage(TEXT("ja")); }
void UTBOptionsMenu::SelectEnglish() { SelectLanguage(TEXT("en")); }

void UTBOptionsMenu::SelectLanguage(const TCHAR* Code)
{
	auto* Settings = UTBGameUserSettings::Get();
	if (!Settings || IsCapturing() || IsConfirming()) return;
	Settings->SetLanguage(Code);
	Settings->CommitLanguage();
	PlayClick();
}

void UTBOptionsMenu::RefreshLocalizedText()
{
	ShowPage(Page);
}

void UTBOptionsMenu::SelectGamepadControls(TOptional<bool> Gamepad)
{
	if (IsCapturing()) return;
	ControlsOverride = Gamepad;
	bGamepadControls = Gamepad.Get(TB::UsingGamepad());
	RefreshRows();
}

void UTBOptionsMenu::RefreshRows()
{
	for (UTBOptionRow* Row : Rows)
	{
		Row->Refresh();
	}
	for (UTBKeyRow* Row : KeyRows)
	{
		Row->Refresh(bGamepadControls);
	}
}

void UTBOptionsMenu::ResetPage()
{
	auto* Settings = UTBGameUserSettings::Get();
	if (!Settings || IsConfirming() || IsCapturing())
	{
		return;
	}
	if (Page == TBOptionsPage::Audio)
	{
		Settings->ResetVolumes();
		Settings->CommitVolumes(GetOwningPlayer() ? GetOwningPlayer()->GetGameInstance() : nullptr);
	}
	else if (Page == TBOptionsPage::Display)
	{
		Settings->ResetDisplay();
		Settings->CommitDisplay();
	}
	else if (Page == TBOptionsPage::Language)
	{
		Settings->SetLanguage(TEXT("ja"));
		Settings->CommitLanguage();
	}
	else
	{
		if (bGamepadControls) Settings->ResetGamepad();
		else Settings->ResetControls();
		Settings->SaveSettings();
		if (TB::ResetAll(GetOwningPlayer(), bGamepadControls).Result == TB::ERemapResult::OK)
		{
			SaveKeys();
		}
	}
	PlayClick();
	RefreshRows();
}

void UTBOptionsMenu::ChangeVideoMode(TFunctionRef<void(UTBGameUserSettings&)> Change)
{
	auto* Settings = UTBGameUserSettings::Get();
	if (!Settings || IsCapturing())
	{
		return;
	}
	PreviousResolution = Settings->GetScreenResolution();
	PreviousWindowMode = Settings->GetFullscreenMode();
	Change(*Settings);
	Settings->ApplyResolutionSettings(false);
	ConfirmUntil = FPlatformTime::Seconds() + TB::ConfigData().Display.VideoModeConfirmSeconds;
	ConfirmOverlay->SetVisibility(ESlateVisibility::Visible);
	SetBackgroundEnabled(false);
	KeepButton->SetKeyboardFocus();
}

bool UTBOptionsMenu::IsConfirming() const
{
	return ConfirmOverlay && ConfirmOverlay->GetVisibility() == ESlateVisibility::Visible;
}

void UTBOptionsMenu::KeepVideoMode()
{
	if (auto* Settings = UTBGameUserSettings::Get())
	{
		Settings->ConfirmVideoMode();
		Settings->SaveSettings();
	}
	ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
	SetBackgroundEnabled(true);
	PlayClick();
	RefreshRows();
	Tabs[Page]->SetKeyboardFocus();
}

void UTBOptionsMenu::RestoreVideoMode(UTBGameUserSettings& Settings) const
{
	Settings.SetScreenResolution(PreviousResolution);
	Settings.SetFullscreenMode(PreviousWindowMode);
	Settings.ApplyResolutionSettings(false);
	Settings.ConfirmVideoMode();
}

void UTBOptionsMenu::RevertVideoMode()
{
	if (auto* Settings = UTBGameUserSettings::Get())
	{
		RestoreVideoMode(*Settings);
	}
	ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
	SetBackgroundEnabled(true);
	PlayClick(true);
	RefreshRows();
	Tabs[Page]->SetKeyboardFocus();
}

void UTBOptionsMenu::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	if (bBuilt && Page == TBOptionsPage::Controls)
	{
		const bool bConnected = TB::GamepadConnected();
		if (bPadAttached && !bConnected && bGamepadControls && IsCapturing()) CancelKeyCapture(false);
		bPadAttached = bConnected;
		// 選択肢やキー割り当ての操作中は編集先を変えない。
		if (!ControlsOverride.IsSet() && !IsCapturing() && bGamepadControls != TB::UsingGamepad() &&
		    !Rows.ContainsByPredicate([](const UTBOptionRow* Row) { return Row->IsChoiceOpen(); }))
			SelectGamepadControls({});
	}
	if (bBuilt && Page == TBOptionsPage::Audio)
	{
		SpeakerRefreshElapsed += DeltaTime;
		if (SpeakerRefreshElapsed >= .5f)
		{
			SpeakerRefreshElapsed = 0.f;
			RefreshSpeakerRows();
		}
	}
	if (!IsConfirming())
	{
		return;
	}
	const double Left = ConfirmUntil - FPlatformTime::Seconds();
	if (Left <= 0)
	{
		RevertVideoMode();
		return;
	}
	ConfirmText->SetText(FText::Format(TBText::Get(TEXT("Options.ConfirmCountdown")), FMath::CeilToInt(Left)));
}

FString UTBOptionsMenu::CaptureHint() const
{
	if (!bGamepadControls) return TB::WaitingText(CaptureRow);
	const TCHAR* Pattern = TBText::GetLanguage() == TEXT("en") ? TEXT("{0}: press a button ({1} to cancel)") : TEXT("「{0}」にするボタンを押してください（{1}で取り消し）");
	return FString::Format(Pattern, {TB::KeyRowName(CaptureRow), TB::FormatKey(EKeys::Gamepad_Special_Right)});
}

void UTBOptionsMenu::BeginKeyCapture(FName MappingName)
{
	if (IsConfirming() || IsCapturing())
	{
		return;
	}
	CaptureRow = MappingName;
	PendingKey = EKeys::Invalid;
	PlayClick();
	SetKeyOverlay(EKeyCapture::Waiting, CaptureHint());
	// 後ろを押せなくしてから、待っている間のキーを受けるメニューにフォーカスを移す。
	SetBackgroundEnabled(false);
	SetKeyboardFocus();
}

TFunction<void()> UTBOptionsMenu::KeySaveOverride;

void UTBOptionsMenu::SaveKeys() const
{
	if (KeySaveOverride)
	{
		KeySaveOverride();
		return;
	}
	const ULocalPlayer* LocalPlayer = GetOwningLocalPlayer();
	auto* Input = LocalPlayer ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(LocalPlayer) : nullptr;
	if (auto* User = Input ? Input->GetUserSettings() : nullptr)
	{
		User->SaveSettings();
	}
}

void UTBOptionsMenu::BeginKeyReset(FName MappingName)
{
	if (IsConfirming() || IsCapturing())
	{
		return;
	}
	TB::FKeyboardKey Row;
	if (!TB::FindDeviceKey(GetOwningPlayer(), MappingName, Row, bGamepadControls))
	{
		return;
	}
	const TB::FKeyPrompt Prompt = TB::PromptForReset(TB::ResetToDefault(GetOwningPlayer(), MappingName, bGamepadControls), Row.DefaultKey);
	PlayClick();
	if (Prompt.Kind == TB::EKeyPromptKind::Done)
	{
		SaveKeys();
		RefreshRows();
		return;
	}
	// 戻せなかったとき。かぶりが1行なら入れ替えを聞き、それ以外はお知らせ。
	CaptureRow = MappingName;
	PendingKey = Row.DefaultKey;
	bResetting = true;
	SetBackgroundEnabled(false);
	SetKeyboardFocus();
	ApplyKeyPrompt(Prompt.Kind == TB::EKeyPromptKind::AskSwap ? Prompt : TB::FKeyPrompt{TB::EKeyPromptKind::Notice, Prompt.Text},
	               Row.DefaultKey);
}

void UTBOptionsMenu::ReceiveCapturedKey(const FKey& Key)
{
	if (KeyCapture == EKeyCapture::None)
	{
		return;
	}
	// このキーを押したままのリピートとKeyUpは、メニューの先読みで止める（マウスのボタンにKeyUpは来ない）。
	if (!Key.IsMouseButton())
	{
		HeldTriggerKey = Key;
	}
	// パッドの割り当て待ちだけは、戻るボタン自体も割り当てられる。
	const bool bBack = Key == EKeys::Gamepad_FaceButton_Right && !(bGamepadControls && KeyCapture == EKeyCapture::Waiting);
	if (Key == EKeys::Escape || Key == EKeys::Gamepad_Special_Right || bBack)
	{
		CancelKey();
		return;
	}
	if (KeyCapture != EKeyCapture::Waiting)
	{
		return;
	}
	ApplyKeyPrompt(TB::PromptForRemap(TB::Remap(GetOwningPlayer(), CaptureRow, Key, bGamepadControls), Key), Key);
}

void UTBOptionsMenu::ConfirmKeySwap()
{
	if (KeyCapture != EKeyCapture::AskSwap)
	{
		return;
	}
	const TB::FKeyPrompt Prompt = TB::PromptForSwap(TB::SwapRemap(GetOwningPlayer(), CaptureRow, PendingKey, bGamepadControls));
	if (Prompt.Kind == TB::EKeyPromptKind::Redo)
	{
		// 相手がいなくなっていた。普通の付け替えをやり直す。
		ApplyKeyPrompt(TB::PromptForRemap(TB::Remap(GetOwningPlayer(), CaptureRow, PendingKey, bGamepadControls), PendingKey), PendingKey);
		return;
	}
	ApplyKeyPrompt(Prompt, PendingKey);
}

void UTBOptionsMenu::ApplyKeyPrompt(const TB::FKeyPrompt& Prompt, const FKey& Key)
{
	switch (Prompt.Kind)
	{
	case TB::EKeyPromptKind::Done:
		SaveKeys();
		CancelKeyCapture(false);
		RefreshRows();
		break;
	case TB::EKeyPromptKind::Retry:
		SetKeyOverlay(EKeyCapture::Waiting, CaptureHint(), Prompt.Text);
		break;
	case TB::EKeyPromptKind::AskSwap:
		PendingKey = Key;
		SetKeyOverlay(EKeyCapture::AskSwap, Prompt.Text);
		// 押し間違いで入れ替わらないよう、初めは「やめる」にフォーカスを置く。
		KeyCancelButton->SetKeyboardFocus();
		break;
	default:
		SetKeyOverlay(EKeyCapture::Notice, Prompt.Text);
		KeyCloseButton->SetKeyboardFocus();
		break;
	}
}

void UTBOptionsMenu::CancelKeyCapture(bool bBack)
{
	if (KeyCapture == EKeyCapture::None)
	{
		return;
	}
	KeyCapture = EKeyCapture::None;
	bResetting = false;
	KeyOverlay->SetVisibility(ESlateVisibility::Collapsed);
	SetBackgroundEnabled(true);
	PlayClick(bBack);
	// 押した行の「変える」にフォーカスを戻す。
	if (auto* Row = KeyRows.FindByPredicate([this](const UTBKeyRow* Other) { return Other->GetMappingName() == CaptureRow; }))
	{
		(*Row)->FocusButton();
	}
	else
	{
		SetKeyboardFocus();
	}
}

void UTBOptionsMenu::ReturnToWaiting()
{
	if (KeyCapture == EKeyCapture::None)
	{
		return;
	}
	if (bResetting)
	{
		CancelKeyCapture();
		return;
	}
	PlayClick(true);
	SetKeyOverlay(EKeyCapture::Waiting, CaptureHint());
	SetKeyboardFocus();
}

void UTBOptionsMenu::SetBackgroundEnabled(bool bEnabled)
{
	for (UWidget* Root : PageRoots)
	{
		Root->SetIsEnabled(bEnabled);
	}
	for (UButton* Tab : Tabs)
	{
		Tab->SetIsEnabled(bEnabled);
	}
	// 押せる・押せないで、選ばれたタブの層が切り替わる（見た目は WBP）。
	UTBPaperButton* const TabParts[] = {SettingsTab0, SettingsTab1, SettingsTab2, SettingsTab3};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(TabParts); ++Index)
	{
		TabParts[Index]->SetSelected(Index == Page);
	}
	ResetButton->SetIsEnabled(bEnabled);
	CloseButton->SetIsEnabled(bEnabled);
}

bool UTBOptionsMenu::IsBackgroundEnabled() const
{
	return CloseButton && CloseButton->GetIsEnabled();
}

void UTBOptionsMenu::SetKeyOverlay(EKeyCapture State, const FString& Text, const FString& Error)
{
	KeyCapture = State;
	KeyPromptText->SetText(FText::FromString(Text));
	KeyErrorText->SetText(FText::FromString(Error));
	const bool bCancelable = State == EKeyCapture::Waiting || State == EKeyCapture::AskSwap;
	KeySwapButton->SetVisibility(State == EKeyCapture::AskSwap ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	KeyCancelButton->SetVisibility(bCancelable ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	KeyCloseButton->SetVisibility(State == EKeyCapture::Notice ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	KeyOverlay->SetVisibility(ESlateVisibility::Visible);
}

FString UTBOptionsMenu::GetKeyPromptText() const
{
	return KeyPromptText ? KeyPromptText->GetText().ToString() : FString();
}

FString UTBOptionsMenu::GetKeyErrorText() const
{
	return KeyErrorText ? KeyErrorText->GetText().ToString() : FString();
}

void UTBOptionsMenu::SwapKey()
{
	ConfirmKeySwap();
}

void UTBOptionsMenu::CancelKey()
{
	// お知らせは閉じてキー待ちに戻る。待ちと入れ替えの確認では、取り消す。
	if (KeyCapture == EKeyCapture::Notice)
	{
		ReturnToWaiting();
		return;
	}
	CancelKeyCapture();
}

FReply UTBOptionsMenu::NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent)
{
	// 待っている間は、マウスのボタンも次のキーとして受け、ゲームや後ろの画面へ渡さない。
	// 「やめる」ボタンの上のクリックだけは割り当てに使わず、ボタンに渡す。
	if (KeyCapture == EKeyCapture::Waiting &&
	    !KeyCancelButton->GetCachedGeometry().IsUnderLocation(MouseEvent.GetScreenSpacePosition()))
	{
		ReceiveCapturedKey(MouseEvent.GetEffectingButton());
		return FReply::Handled();
	}
	return Super::NativeOnPreviewMouseButtonDown(Geometry, MouseEvent);
}

FReply UTBOptionsMenu::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (HeldTriggerKey.IsValid() && KeyEvent.GetKey() == HeldTriggerKey)
	{
		HeldTriggerKey = EKeys::Invalid;
		return FReply::Handled();
	}
	// 待ちと確認の間に離したキーは、ゲーム側へ渡さない。
	return IsCapturing() ? FReply::Handled() : Super::NativeOnKeyUp(Geometry, KeyEvent);
}

FReply UTBOptionsMenu::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	const FKey Key = KeyEvent.GetKey();
	if (HeldTriggerKey.IsValid() && Key == HeldTriggerKey)
	{
		// 状態を変えたキーを押したままのリピートは止める。押し直したら（リピートでない）新しい押下として扱う。
		if (KeyEvent.IsRepeat())
		{
			return FReply::Handled();
		}
		HeldTriggerKey = EKeys::Invalid;
	}
	if (IsCapturing())
	{
		// 確認とお知らせでは、ボタンを選ぶ・押すキー（左右、Enter、Space、パッドのAと十字）だけ通す。Tabは通さない。
		// 押したままのリピートは通さない。
		const bool bPassToButtons = KeyCapture != EKeyCapture::Waiting && !KeyEvent.IsRepeat() &&
		                            (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Left || Key == EKeys::Right ||
		                             Key == EKeys::Gamepad_FaceButton_Bottom || Key == EKeys::Gamepad_DPad_Left ||
		                             Key == EKeys::Gamepad_DPad_Right);
		if (bPassToButtons)
		{
			return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
		}
		if (!KeyEvent.IsRepeat())
		{
			ReceiveCapturedKey(Key);
		}
		return FReply::Handled();
	}
	const bool bBack = Key == EKeys::Escape || Key == EKeys::Gamepad_FaceButton_Right;
	const bool bTab = Key == EKeys::Gamepad_LeftShoulder || Key == EKeys::Gamepad_RightShoulder;
	if ((bBack || bTab) && Rows.ContainsByPredicate([](const UTBOptionRow* Row) { return Row->IsChoiceOpen(); }))
		return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
	if (bTab)
	{
		if (!KeyEvent.IsRepeat() && !IsConfirming())
		{
			PlayClick();
			ShowPage((Page + (Key == EKeys::Gamepad_RightShoulder ? 1 : -1) + Tabs.Num()) % Tabs.Num());
			Tabs[Page]->SetKeyboardFocus();
		}
		return FReply::Handled();
	}
	if (bBack)
	{
		if (KeyEvent.IsRepeat()) return FReply::Handled();
		if (IsConfirming())
		{
			RevertVideoMode();
		}
		else
		{
			Close();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

void UTBOptionsMenu::PlayClick(bool bBack) const
{
	const auto* Player = GetOwningPlayer();
	if (auto* Audio = Player && Player->GetGameInstance() ? Player->GetGameInstance()->GetSubsystem<UTBAudioSubsystem>() : nullptr)
	{
		Audio->PlaySoundEvent(bBack ? ETBSoundEvent::UIBack : ETBSoundEvent::UIClick);
	}
}

void UTBOptionsMenu::Close()
{
	if (IsCapturing())
	{
		return;
	}
	PlayClick(true);
	Dismiss();
}

void UTBOptionsMenu::NativeDestruct()
{
	TBText::OnLanguageChanged().Remove(LanguageChangedHandle);
	LanguageChangedHandle.Reset();
	// 確認していない解像度・画面モードは、閉じるときに元に戻す。ステージの移動で画面ごと消えたときも、ここを通る。
	if (IsConfirming())
	{
		if (auto* Settings = UTBGameUserSettings::Get())
		{
			RestoreVideoMode(*Settings);
		}
		ConfirmOverlay->SetVisibility(ESlateVisibility::Collapsed);
	}
	Super::NativeDestruct();
}

void UTBOptionsMenu::Dismiss()
{
	RemoveFromParent();
	if (Closed)
	{
		const auto Callback = MoveTemp(Closed);
		Closed = nullptr;
		Callback();
	}
}
