// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Core/TBController.h"
#include "Audio/TBMicLevel.h"
#include "Components/Border.h"
#include "Components/Image.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "Components/PanelWidget.h"
#include "Components/TextBlock.h"
#include "Core/TBGameUserSettings.h"
#include "GameFramework/PlayerInput.h"
#include "InputKeyEventArgs.h"
#include "Misc/ConfigCacheIni.h"
#include "Engine/DataTable.h"
#include "EditorFramework/AssetImportData.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Input/TBKeyLabels.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/TBKeyRemapper.h"
#include "Tests/TBTestMatch.h"
#include "UI/TBHUD.h"
#include "UI/TBHudControls.h"
#include "UI/TBGuideRow.h"
#include "UI/TBUIText.h"

namespace
{
	FTBGuideRow Row(FName Action, const TCHAR* Text, int32 Order, ETBGuideScene Scene, FGameplayTag Condition = FGameplayTag(),
	    bool bHold = false, ETBGuideGroup Group = ETBGuideGroup::Main)
	{
		FTBGuideRow Out;
		Out.Action = Action;
		Out.Text = Text;
		Out.Order = Order;
		Out.Condition = Condition;
		Out.bHold = bHold;
		Out.Group = Group;
		Out.bLobby = Scene == ETBGuideScene::Lobby;
		Out.bHuman = Scene == ETBGuideScene::Human;
		Out.bToy = Scene == ETBGuideScene::Toy;
		Out.bBox = Scene == ETBGuideScene::Box;
		Out.bResults = Scene == ETBGuideScene::Results;
		return Out;
	}

	UDataTable* MakeTable(const TArray<FTBGuideRow>& Rows)
	{
		UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
		Table->RowStruct = FTBGuideRow::StaticStruct();
		int32 Index = 0;
		for (const FTBGuideRow& Item : Rows) Table->AddRow(*FString::Printf(TEXT("Row%d"), Index++), Item);
		return Table;
	}

	FTBGuideContext Context(ETBGuideScene Scene, std::initializer_list<FGameplayTag> States = {})
	{
		FTBGuideContext Out;
		Out.Scene = Scene;
		for (const FGameplayTag& State : States) Out.States.AddTag(State);
		return Out;
	}

	ATBController* FindController(UWorld*& World)
	{
		for (const auto& WorldContext : GEngine->GetWorldContexts())
		{
			if (WorldContext.WorldType == EWorldType::Game) World = WorldContext.World();
		}
		return World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	}
}

// 表の行から、場面に合う行が、並び順どおり、状態に応じた濃さで選ばれる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideSelectTest, "ToonStory.UI.Guide.Select",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideSelectTest::RunTest(const FString& Parameters)
{
	using namespace TB::Guide;
	UDataTable* Table = MakeTable({
	    Row(TB::Keys::HumanDrop, TEXT("Keys.Action.Human_Drop"), 20, ETBGuideScene::Human, Tags::Carrying),
	    Row(TB::Keys::HumanGaze, TEXT("Keys.Action.Human_Gaze"), 10, ETBGuideScene::Human),
	    Row(TB::Keys::ToyPush, TEXT("Keys.Action.Toy_Push"), 10, ETBGuideScene::Toy),
	    Row(TB::Keys::HumanCrouch, TEXT("Keys.Action.Human_Crouch"), 15, ETBGuideScene::Human, FGameplayTag(), true),
	    Row(TB::Keys::EmoteWave, TEXT("Keys.Action.Common_EmoteWave"), 10, ETBGuideScene::Lobby, FGameplayTag(), false, ETBGuideGroup::Emote),
	    Row(TB::Keys::LobbyStart, TEXT("Keys.Action.Lobby_Start"), 20, ETBGuideScene::Lobby, Tags::Host),
	});

	// 場面で選ばれ、並び順で並ぶ（表の並びではない）。
	FTBGuideView Human = Build(Table, nullptr, Context(ETBGuideScene::Human));
	if (!TestEqual(TEXT("Human rows"), Human.Lines.Num(), 3)) return false;
	TestEqual(TEXT("Order 10 first"), Human.Lines[0].Key, FString(TEXT("右クリック")));
	TestEqual(TEXT("Order 15 second"), Human.Lines[1].Key, FString(TEXT("Ctrl")));
	TestEqual(TEXT("Order 20 third"), Human.Lines[2].Key, FString(TEXT("Q")));
	TestTrue(TEXT("Hold flag follows the row"), Human.Lines[1].bHold);
	TestFalse(TEXT("No hold flag otherwise"), Human.Lines[0].bHold);
	TestEqual(TEXT("Other scenes' rows are not mixed in"), Build(Table, nullptr, Context(ETBGuideScene::Toy)).Lines.Num(), 1);
	TestEqual(TEXT("No scene, no rows"), Build(Table, nullptr, Context(ETBGuideScene::None)).Lines.Num(), 0);
	TestEqual(TEXT("No table, no rows"), Build(nullptr, nullptr, Context(ETBGuideScene::Human)).Lines.Num(), 0);

	// 濃さ: 条件が無い行はいつも濃い。条件がある行は、状態の札があるときだけ濃い。
	TestFalse(TEXT("No condition is always bright"), Human.Lines[0].bDim);
	TestTrue(TEXT("Condition not met is dim"), Human.Lines[2].bDim);
	const FTBGuideView Carrying = Build(Table, nullptr, Context(ETBGuideScene::Human, {Tags::Carrying}));
	TestFalse(TEXT("Condition met is bright"), Carrying.Lines[2].bDim);
	const FTBGuideView OtherState = Build(Table, nullptr, Context(ETBGuideScene::Human, {Tags::Host, Tags::BoxHasToy}));
	TestTrue(TEXT("A different state does not brighten it"), OtherState.Lines[2].bDim);

	// 消している印は、そのまま渡る。切り替えのキーは割り当てから出る。
	FTBGuideContext HiddenContext = Context(ETBGuideScene::Human);
	HiddenContext.bHidden = true;
	const FTBGuideView Hidden = Build(Table, nullptr, HiddenContext);
	TestTrue(TEXT("Hidden passes through"), Hidden.bHidden);
	TestFalse(TEXT("Hiding changes the view"), Hidden == Human);
	TestEqual(TEXT("Toggle key defaults to H"), Hidden.ToggleKey, FString(TEXT("H")));

	// エモートは別の一覧に入る。出る場面は表で決まる。
	const FTBGuideView Lobby = Build(Table, nullptr, Context(ETBGuideScene::Lobby));
	TestEqual(TEXT("Emote goes to the emote list"), Lobby.Emotes.Num(), 1);
	TestEqual(TEXT("Not in the main list"), Lobby.Lines.Num(), 1);
	TestTrue(TEXT("Start is dim for a guest"), Lobby.Lines[0].bDim);
	TestFalse(TEXT("Start is bright for the host"), Build(Table, nullptr, Context(ETBGuideScene::Lobby, {Tags::Host})).Lines[0].bDim);
	TestEqual(TEXT("No emotes in a match"), Human.Emotes.Num(), 0);
	auto Results = Context(ETBGuideScene::Results);
	TestTrue(TEXT("Spectators get no lobby gestures"), Build(Table, nullptr, Results).Emotes.IsEmpty());
	Results.bToyCelebration = true;
	const auto Winners = Build(Table, nullptr, Results);
	TestEqual(TEXT("Toy winners get the lobby gestures"), Winners.Emotes.Num(), 1);
	TestTrue(TEXT("No lobby commands during the celebration"), Winners.Lines.IsEmpty());

	// 声を送っているかと声の大きさは、そのまま渡る。
	FTBGuideContext Talking = Context(ETBGuideScene::Human);
	Talking.bTalking = true;
	Talking.VoiceLevel = .5f;
	const FTBGuideView TalkingView = Build(Table, nullptr, Talking);
	TestTrue(TEXT("Talking passes through"), TalkingView.bTalking);
	TestTrue(TEXT("Voice level passes through"), TalkingView.VoiceLevel.IsSet() && TalkingView.VoiceLevel.GetValue() == .5f);
	TestFalse(TEXT("No level unless one is given"), Human.VoiceLevel.IsSet());

	// オープンマイク: 印が渡り、V（PushToTalk）の行は、濃さではなく有無で消える。プッシュトゥトークでは出る。
	FTBGuideRow Voice = Row(TB::Keys::PushToTalk, TEXT("Guide.Move"), 80, ETBGuideScene::Human, Tags::PushToTalk);
	Voice.bHideUnlessCondition = true;
	UDataTable* VoiceTable = MakeTable({Row(TB::Keys::HumanGaze, TEXT("Keys.Action.Human_Gaze"), 10, ETBGuideScene::Human), Voice});
	const FTBGuideView PushToTalk = Build(VoiceTable, nullptr, Context(ETBGuideScene::Human, {Tags::PushToTalk}));
	TestEqual(TEXT("Push to talk keeps the V row"), PushToTalk.Lines.Num(), 2);
	TestFalse(TEXT("Push to talk is not open mic"), PushToTalk.bOpenMic);
	FTBGuideContext OpenMicContext = Context(ETBGuideScene::Human);
	OpenMicContext.bOpenMic = true;
	const FTBGuideView OpenMic = Build(VoiceTable, nullptr, OpenMicContext);
	TestEqual(TEXT("Open mic drops the V row"), OpenMic.Lines.Num(), 1);
	TestTrue(TEXT("Open mic is passed to the view"), OpenMic.bOpenMic);
	TestFalse(TEXT("Open mic changes the view"), OpenMic == PushToTalk);
	// 札の無い行が「薄くなる」だけの行（bHideUnlessCondition なし）は、従来どおり残る。
	TestEqual(TEXT("Without the flag, the row stays (dim)"), Build(MakeTable({Row(TB::Keys::PushToTalk, TEXT("Guide.Move"), 80, ETBGuideScene::Human, Tags::PushToTalk)}), nullptr, Context(ETBGuideScene::Human)).Lines.Num(), 1);
	return true;
}

// 札の文字は今のキーの割り当てから出る。割り当てを変えると変わる。固定キーや札なしの行も出せる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideKeysTest, "ToonStory.UI.Guide.Keys",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideKeysTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	auto* PC = FindController(World);
	auto* Input = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
	auto* User = Input ? Input->GetUserSettings() : nullptr;
	if (!TestNotNull(TEXT("Player controller"), PC) || !TestNotNull(TEXT("User settings"), User)) return false;

	FTBGuideRow Menu = Row(NAME_None, TEXT("Guide.Chat"), 20, ETBGuideScene::Human);
	Menu.FixedKey = TEXT("Esc");
	UDataTable* Table = MakeTable({
	    Row(TB::Keys::HumanInteract, TEXT("Keys.Action.Human_Interact"), 10, ETBGuideScene::Human),
	    Menu,
	    Row(NAME_None, TEXT("Guide.Chat"), 30, ETBGuideScene::Human),
	    Row(TB::Keys::MoveForward, TEXT("Guide.Move"), 5, ETBGuideScene::Human),
	});
	const FTBGuideContext Human = Context(ETBGuideScene::Human);
	FTBGuideView Before = TB::Guide::Build(Table, PC, Human);
	if (!TestEqual(TEXT("Rows"), Before.Lines.Num(), 4)) return false;
	TestEqual(TEXT("Move shows the four keys together"), Before.Lines[0].Key, TB::MoveKeysLabel(PC));
	TestEqual(TEXT("Default interact key"), Before.Lines[1].Key, TB::KeyLabel(PC, TB::Keys::HumanInteract));
	TestEqual(TEXT("Fixed key"), Before.Lines[2].Key, FString(TEXT("Esc")));
	TestTrue(TEXT("No key, text only"), Before.Lines[3].Key.IsEmpty() && !Before.Lines[3].Text.IsEmpty());

	TB::NoteInputDevice(true, INPUTDEVICEID_NONE);
	const auto Pad = TB::Guide::Build(Table, PC, Human);
	TB::NoteInputDevice(false, INPUTDEVICEID_NONE);
	TestTrue(TEXT("操作ガイドにパッド使用中と伝える"), Pad.bGamepad);
	TestTrue(TEXT("移動は省略せず左スティックと表示"), Pad.Lines.IsValidIndex(0) &&
	    Pad.Lines[0].Key == (TBText::GetLanguage() == TEXT("en") ? TEXT("Left Stick") : TEXT("左スティック")));
	TestEqual(TEXT("既存のメニュー行を重ねない"), Pad.Lines.Num(), Before.Lines.Num());
	TestTrue(TEXT("メニュー行をパッド表記にする"), Pad.Lines.IsValidIndex(2) && Pad.Lines[2].Key == TB::FormatKey(EKeys::Gamepad_Special_Right));

	FTBKeyRemapper Remapper(*this, User);
	Remapper.Remap(TB::Keys::HumanInteract, EKeys::Y);
	const FTBGuideView After = TB::Guide::Build(Table, PC, Human);
	TestEqual(TEXT("The cap follows the new assignment"), After.Lines[1].Key, FString(TEXT("Y")));
	TestFalse(TEXT("The view changes, so the widget refreshes"), Before == After);
	Remapper.Remap(TB::Keys::GuideToggle, EKeys::J);
	TestEqual(TEXT("The toggle cap follows the new assignment"), TB::Guide::Build(Table, PC, Human).ToggleKey, FString(TEXT("J")));
	Remapper.Remap(TB::Keys::PushToTalk, EKeys::ThumbMouseButton);
	TestEqual(TEXT("The talk cap follows the new assignment"), TB::Guide::Build(Table, PC, Human).TalkKey, TB::FormatKey(EKeys::ThumbMouseButton));
	Remapper.Remap(TB::Keys::HumanInteract, EKeys::Invalid);
	TestEqual(TEXT("Unassigned"), TB::Guide::Build(Table, PC, Human).Lines[1].Key, FString(TEXT("未割り当て")));
	return true;
}

// 言語を切り替えると、文言がその場で変わる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideLanguageTest, "ToonStory.UI.Guide.Language",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideLanguageTest::RunTest(const FString& Parameters)
{
	const FString OriginalLanguage = TBText::GetLanguage();
	const FString OriginalCulture = FInternationalization::Get().GetCurrentCulture()->GetName();
	ON_SCOPE_EXIT
	{
		TBText::SetLanguage(OriginalLanguage);
		FInternationalization::Get().SetCurrentCulture(OriginalCulture);
	};
	UDataTable* Table = MakeTable({
	    Row(TB::Keys::MoveForward, TEXT("Guide.Move"), 10, ETBGuideScene::Human),
	    Row(TB::Keys::HumanGaze, TEXT("Keys.Action.Human_Gaze"), 20, ETBGuideScene::Human),
	});
	const FTBGuideContext Human = Context(ETBGuideScene::Human);
	if (!TestTrue(TEXT("Japanese"), TBText::SetLanguage(TEXT("ja")))) return false;
	const FTBGuideView Japanese = TB::Guide::Build(Table, nullptr, Human);
	TestEqual(TEXT("Japanese text"), Japanese.Lines[0].Text, FString(TEXT("移動")));
	TestEqual(TEXT("Japanese text from the key table"), Japanese.Lines[1].Text, FString(TEXT("凝視")));
	TestEqual(TEXT("Japanese open mic"), TBText::String(TEXT("Guide.OpenMic")), FString(TEXT("マイクON")));
	TestEqual(TEXT("Japanese push to talk"), TBText::String(TEXT("Guide.PushToTalk")), FString(TEXT("押して話す")));
	if (!TestTrue(TEXT("English"), TBText::SetLanguage(TEXT("en")))) return false;
	const FTBGuideView English = TB::Guide::Build(Table, nullptr, Human);
	TestEqual(TEXT("English text"), English.Lines[0].Text, FString(TEXT("Move")));
	TestNotEqual(TEXT("English text from the key table"), English.Lines[1].Text, Japanese.Lines[1].Text);
	TestEqual(TEXT("English open mic"), TBText::String(TEXT("Guide.OpenMic")), FString(TEXT("Mic on")));
	TestEqual(TEXT("English push to talk"), TBText::String(TEXT("Guide.PushToTalk")), FString(TEXT("Hold to talk")));
	TestFalse(TEXT("The view changes, so the widget refreshes"), Japanese == English);
	return true;
}

// ロビーと試合中に H を入力へ流すと、消す・出すが切り替わって保存される。チャット・メニュー・ステージ設定の最中は反応しない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideToggleTest, "ToonStory.UI.Guide.Toggle",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideToggleTest::RunTest(const FString& Parameters)
{
	// 画面の無い実行でチャット欄を開くと、Mac の文字入力が窓を見つけられずに出すエラー。
	AddExpectedError(TEXT("context failed when its window couldn't be found"), EAutomationExpectedErrorFlags::Contains, -1);
	// 直前のテストの幕が残っていると、画面のボタンとチャットが受け付けないので、開くのを待つ。
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([this, WaitStart = -1.0]() mutable
	{
		UWorld* World = nullptr;
		auto* PC = FindController(World);
		if (PC && TBTest::WaitForCurtain(*PC, WaitStart)) return false;
		auto* Settings = UTBGameUserSettings::Get();
		auto* Input = PC ? ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(PC->GetLocalPlayer()) : nullptr;
		auto* HUD = PC ? PC->GetHUD<ATBHUD>() : nullptr;
		auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
		auto* Info = PC ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
		if (!TestNotNull(TEXT("Player controller"), PC) || !TestNotNull(TEXT("Player input"), PC->PlayerInput.Get()) ||
		    !TestNotNull(TEXT("Settings"), Settings) || !TestNotNull(TEXT("Input subsystem"), Input) ||
		    !TestNotNull(TEXT("HUD"), HUD) || !TestNotNull(TEXT("Game state"), State) || !TestNotNull(TEXT("Player state"), Info) ||
		    !TestTrue(TEXT("Starts in the lobby"), State->Phase == ETBPhase::Lobby)) return true;

		const bool bWasHidden = Settings->IsGuideHidden();
		const ETBTeam OldTeam = Info->Team;
		ON_SCOPE_EXIT
		{
			PC->FlushPressedKeys();
			PC->CloseChat();
			HUD->NotifyHitBoxClick(TEXT("CancelStage"));
			PC->bLeaveMenuOpen = false;
			Info->Team = OldTeam;
			PC->PlayerTick(0.f);
			Settings->SetGuideHidden(bWasHidden);
			Settings->SaveSettings();
		};
		// 入力の状態は、ゲームと同じく PlayerTick に決めさせる。
		auto Press = [&](FKey Key = EKeys::H)
		{
			PC->PlayerTick(0.f);
			FModifyContextOptions Options;
			Options.bForceImmediately = true;
			Input->RequestRebuildControlMappings(Options);
			const TArray<UInputComponent*> Stack = {PC->InputComponent};
			for (const EInputEvent Event : {IE_Pressed, IE_Released})
			{
				FInputKeyEventArgs Args(nullptr, FInputDeviceId::CreateFromInternalId(0), Key, Event == IE_Released ? 0.0 : 1.0, .016f, 1, 0);
				Args.Event = Event;
				PC->PlayerInput->InputKey(Args);
				PC->PlayerInput->ProcessInputStack(Stack, .016f, false);
			}
		};
		// 保存先の ini の値。
		auto Saved = []
		{
			bool bValue = false;
			GConfig->GetBool(TEXT("/Script/ToonStory.TBGameUserSettings"), TEXT("bGuideHidden"), bValue, GGameUserSettingsIni);
			return bValue;
		};
		auto Toggles = [&](const TCHAR* Where)
		{
			Settings->SetGuideHidden(false);
			Press();
			TestTrue(FString::Printf(TEXT("%s: first press hides"), Where), Settings->IsGuideHidden());
			TestTrue(FString::Printf(TEXT("%s: hidden is saved"), Where), Saved());
			Press();
			TestFalse(FString::Printf(TEXT("%s: second press shows"), Where), Settings->IsGuideHidden());
			TestFalse(FString::Printf(TEXT("%s: shown is saved"), Where), Saved());
		};
		auto Ignored = [&](const TCHAR* Where)
		{
			Settings->SetGuideHidden(false);
			Press();
			TestFalse(FString::Printf(TEXT("%s: ignored"), Where), Settings->IsGuideHidden());
		};

		Toggles(TEXT("Lobby"));
		Press(EKeys::Gamepad_FaceButton_Right);
		TestTrue(TEXT("通常時のBでガイドを閉じる"), Settings->IsGuideHidden());
		Press(EKeys::Gamepad_FaceButton_Right);
		TestFalse(TEXT("もう一度Bでガイドを表示"), Settings->IsGuideHidden());
		HUD->NotifyHitBoxClick(TEXT("OpenSettings"));
		if (TestTrue(TEXT("Stage settings open"), HUD->IsStagePickerOpen())) Ignored(TEXT("Stage settings"));
		HUD->NotifyHitBoxClick(TEXT("CancelStage"));
		PC->PlayerTick(0.f);
		PC->OpenChat();
		if (TestTrue(TEXT("Chat opens"), PC->IsChatOpen()))
		{
			Ignored(TEXT("Chat"));
			Press(EKeys::Gamepad_FaceButton_Right);
			TestFalse(TEXT("チャット中はBでガイドを閉じない"), Settings->IsGuideHidden());
		}
		PC->CloseChat();
		Toggles(TEXT("Lobby after closing"));

		{
			TBTest::FPlayingScope Playing(*State);
			TBTest::SetViewerTeam(*PC, *State, ETBTeam::Human);
			Toggles(TEXT("Match"));
			PC->bLeaveMenuOpen = true;
			Ignored(TEXT("Pause menu"));
			Press(EKeys::Gamepad_FaceButton_Right);
			TestFalse(TEXT("ポーズ中はBでガイドを閉じない"), Settings->IsGuideHidden());
			PC->bLeaveMenuOpen = false;
		}
		return true;
	}));
	return true;
}

// 同じ「A」をキーボードとパッドで切り替えても、使い回す行の枠と余白が戻る。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideKeyCapTest, "ToonStory.UI.Guide.KeyCap",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideKeyCapTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	auto* PC = FindController(World);
	for (bool bLobby : {false, true})
	{
		auto* Widget = UTBHudControls::Create(PC, bLobby);
		if (!TestNotNull(TEXT("操作ガイド"), Widget)) return false;
		// IsVisible は Slate の実体を参照するため、表示を切り替えている間も保持する。
		const auto Slate = Widget->TakeWidget();
		FTBGuideView View;
		View.Lines.Add({TEXT("A"), TEXT("ジャンプ")});
		View.ToggleKey = TEXT("B");
		Widget->Show(View);
		auto* Rows = Cast<UPanelWidget>(Widget->GetWidgetFromName(TEXT("RowBox")));
		auto* RowWidget = Rows ? Cast<UUserWidget>(Rows->GetChildAt(0)) : nullptr;
		auto* Cap = RowWidget ? Cast<UBorder>(RowWidget->GetWidgetFromName(TEXT("KeyCap"))) : nullptr;
		auto* Hidden = Cast<UBorder>(Widget->GetWidgetFromName(TEXT("HiddenKeyCap")));
		if (!TestNotNull(TEXT("行の枠"), Cap) || !TestNotNull(TEXT("非表示中の枠"), Hidden)) return false;
		const auto Padding = Cap->GetPadding();
		const auto Rounding = Cap->Background.OutlineSettings.RoundingType;
		View.bGamepad = true;
		Widget->Show(View);
		auto* Layers = Cast<UOverlay>(Cap->GetContent());
		auto* Icon = Layers ? Cast<UTextBlock>(Layers->GetChildAt(0)) : nullptr;
		auto* Caption = Layers ? Cast<UTextBlock>(Layers->GetChildAt(1)) : nullptr;
		if (!TestNotNull(TEXT("アイコン"), Icon) || !TestNotNull(TEXT("キー名"), Caption)) return false;
		Slate->SlatePrepass(1.f);
		const float BaseSize = Icon->GetFont().Size;
		TestTrue(TEXT("Aは文字込みのアイコンだけを表示"), Icon->IsVisible() && Icon->GetDesiredSize().X > 0 &&
		    Icon->GetText().ToString() == FString::Chr(0xE004) && !Caption->IsVisible());
		for (auto* Child : Layers->GetAllChildren())
		{
			const auto* Layer = Cast<UOverlaySlot>(Child->Slot);
			TestTrue(TEXT("文字と枠は同じ中心"), Layer && Layer->GetHorizontalAlignment() == HAlign_Center && Layer->GetVerticalAlignment() == VAlign_Center);
		}
		TestTrue(TEXT("非表示中のBにも適用"), Hidden->GetBrushColor().A == 0);
		View.bGamepad = false;
		Widget->Show(View);
		TestTrue(TEXT("同じ文字でもキーボードの枠に戻す"), !Icon->IsVisible() && Caption->IsVisible() &&
		    Cap->GetPadding() == Padding && Cap->Background.OutlineSettings.RoundingType == Rounding);
		View.bGamepad = true;
		View.Lines[0].Key = TEXT("↑");
		Widget->Show(View);
		TestTrue(TEXT("十字に方向を重ねる"), Icon->IsVisible() && Caption->IsVisible() && Caption->GetText().ToString() == TEXT("↑"));
		for (const TCHAR* Key : {TEXT("LB"), TEXT("RB"), TEXT("LT"), TEXT("RT"), TEXT("L"), TEXT("ZR"), TEXT("L2"), TEXT("×"), TEXT("X")})
		{
			View.Lines[0].Key = Key;
			Widget->Show(View);
			TestTrue(TEXT("各機種のアイコンを等倍描画"), Icon->IsVisible() && !Caption->IsVisible() &&
			    Icon->GetRenderTransform().Scale == FVector2D(1.f, 1.f));
			const bool bBumper = View.Lines[0].Key == TEXT("LB") || View.Lines[0].Key == TEXT("RB");
			TestTrue(TEXT("LB・RBの文字を大きくし、切替後は元に戻す"), bBumper ? Icon->GetFont().Size > BaseSize : Icon->GetFont().Size == BaseSize);
		}
		View.Lines[0].Key = TEXT("RS ↑↓");
		Widget->Show(View);
		TestTrue(TEXT("複合表記は元の文字を使う"), !Icon->IsVisible() && Caption->IsVisible() && Caption->GetText().ToString() == View.Lines[0].Key);
	}
	return !HasAnyErrors();
}

// 消している間は一覧を隠して札だけにする。声の行はいつも出し、キーの札と状態の文言と波の色を切り替える。試合用とロビー用の両方。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideHiddenWidgetTest, "ToonStory.UI.Guide.HiddenWidget",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideHiddenWidgetTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	auto* PC = FindController(World);
	if (!TestNotNull(TEXT("Player controller"), PC)) return false;
	for (const bool bLobby : {false, true})
	{
		UTBHudControls* Widget = UTBHudControls::Create(PC, bLobby);
		if (!TestNotNull(TEXT("Widget"), Widget)) continue;
		auto Shows = [Widget](const TCHAR* Name)
		{
			const UWidget* Part = Widget->GetWidgetFromName(Name);
			return Part && Part->GetVisibility() != ESlateVisibility::Collapsed && Part->GetVisibility() != ESlateVisibility::Hidden;
		};
		auto* Caption = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("TalkingText")));
		auto* Wave = Cast<UPanelWidget>(Widget->GetWidgetFromName(TEXT("WaveBox")));
		if (!TestNotNull(TEXT("Caption"), Caption) || !TestNotNull(TEXT("Wave"), Wave) || !TestTrue(TEXT("Wave has bars"), Wave->GetChildrenCount() > 0)) continue;
		FTBGuideView View;
		// 声の行は、親のどこも隠れていないときに画面に出る。
		auto MicShows = [Wave]
		{
			for (const UWidget* Part = Wave; Part; Part = Part->GetParent())
				if (Part->GetVisibility() == ESlateVisibility::Collapsed || Part->GetVisibility() == ESlateVisibility::Hidden) return false;
			return true;
		};
		auto Check = [&](const TCHAR* Where, const TCHAR* Key, bool bSpeaking)
		{
			TestTrue(FString::Printf(TEXT("%s: mic row stays"), Where), MicShows());
			TestEqual(FString::Printf(TEXT("%s: caption"), Where), Caption->GetText().ToString(), TBText::String(Key));
			TestEqual(FString::Printf(TEXT("%s: talk key cap only for push to talk"), Where), Shows(TEXT("TalkKeyCap")), !View.bOpenMic && !View.bMicMuted);
			const auto* Bar = Cast<UImage>(Wave->GetChildAt(0));
			// 静かなときは薄い（不透明度が低い）。
			TestTrue(FString::Printf(TEXT("%s: bar colour"), Where), Bar && (Bar->GetColorAndOpacity().A > .9f) == bSpeaking);
		};
		View.bHidden = true;
		Widget->Show(View);
		TestFalse(TEXT("The list is hidden"), Shows(TEXT("GuidePanel")));
		TestTrue(TEXT("The tag stays"), Shows(TEXT("HiddenPanel")));
		Check(TEXT("Push to talk, released"), TEXT("Guide.PushToTalk"), false);
		View.bMicMuted = true;
		Widget->Show(View);
		Check(TEXT("待機中にミュート"), TEXT("Guide.MicMuted"), false);
		View.bMicMuted = false;
		Widget->Show(View);
		Check(TEXT("待機中にミュート解除"), TEXT("Guide.PushToTalk"), false);
		View.bTalking = true;
		Widget->Show(View);
		Check(TEXT("Push to talk, held"), TEXT("Guide.Talking"), true);
		View.bOpenMic = true;
		Widget->Show(View);
		Check(TEXT("Open mic, no level"), TEXT("Guide.OpenMic"), false);
		View.VoiceLevel = 0.f;
		Widget->Show(View);
		Check(TEXT("Open mic, silent"), TEXT("Guide.OpenMic"), false);
		// 送られない大きさの声を、話している表示にしない。
		View.VoiceLevel = TB::VoiceSendThreshold();
		Widget->Show(View);
		Check(TEXT("Open mic, below the send threshold"), TEXT("Guide.OpenMic"), false);
		View.VoiceLevel = .6f;
		Widget->Show(View);
		Check(TEXT("Open mic, voice"), TEXT("Guide.OpenMic"), true);
		View.bTalking = false;
		View.bOpenMic = false;
		View.bMicMuted = true;
		Widget->Show(View);
		Check(TEXT("Muted while guide hidden"), TEXT("Guide.MicMuted"), false);
		View.bHidden = false;
		Widget->Show(View);
		TestTrue(TEXT("Shown again"), Shows(TEXT("GuidePanel")) && !Shows(TEXT("HiddenPanel")));
	}
	return !HasAnyErrors();
}

#if WITH_EDITOR
// DT_HudGuide の全行が正しく、間違いは行の名前つきで見つかる。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideTableTest, "ToonStory.UI.Guide.Table",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideTableTest::RunTest(const FString& Parameters)
{
	const auto* Table = LoadObject<UDataTable>(nullptr, TEXT("/Game/UI/Guide/DT_HudGuide.DT_HudGuide"));
	if (!TestNotNull(TEXT("Table asset"), Table)) return false;
	TestTrue(TEXT("Has rows"), Table->GetRowMap().Num() > 0);
	for (const FString& Problem : TB::Guide::Validate(*Table)) AddError(Problem);
	TestTrue(TEXT("Edited in the editor, not imported from a file"),
	         !Table->AssetImportData || Table->AssetImportData->SourceData.SourceFiles.IsEmpty());
	// チャットの案内はチャット欄の入り口が持つので、操作ガイドには載せない。
	for (const TCHAR* Name : {TEXT("PushToTalk"), TEXT("LobbyReady"), TEXT("LobbyStart"), TEXT("RemoteTV"), TEXT("Chat")})
		TestFalse(FString::Printf(TEXT("%s is gone"), Name), Table->GetRowMap().Contains(Name));
	const auto* Jump = Table->FindRow<FTBGuideRow>(TEXT("Jump"), TEXT("Test"));
	TestTrue(TEXT("Jump is shown in the lobby, to humans, toys and the box"), Jump && Jump->bLobby && Jump->bHuman && Jump->bToy && Jump->bBox);
	const auto* Next = Table->FindRow<FTBGuideRow>(TEXT("ResultsNext"), TEXT("Test"));
	TestTrue(TEXT("Next player is shown only when there is someone to switch to"),
	         Next && Next->Condition == TB::Guide::Tags::CanSwitchView && Next->bHideUnlessCondition);
	const auto* Place = Table->FindRow<FTBGuideRow>(TEXT("HumanPlaceItem"), TEXT("Test"));
	TestTrue(TEXT("Put down tool is a human row shown only while holding one"),
	         Place && Place->bHuman && !Place->bToy && Place->Action == TB::Keys::HumanInteract &&
	             Place->Condition == TB::Guide::Tags::CarryingItem && Place->bHideUnlessCondition);
	Table->ForeachRow<FTBGuideRow>(TEXT("Test"), [&](const FName& Name, const FTBGuideRow& Item)
	{
		if (Item.Group == ETBGuideGroup::Emote) TestFalse(FString::Printf(TEXT("%s is not offered in the box"), *Name.ToString()), Item.bBox);
	});

	TestTrue(TEXT("Actions can be left empty"), UTBGuideOptions::GetActions().Contains(NAME_None));
	TestTrue(TEXT("Actions come from TB::Keys"), UTBGuideOptions::GetActions().Contains(TB::Keys::HumanGaze));
	TestTrue(TEXT("Texts come from ja.csv"), UTBGuideOptions::GetTexts().Contains(FName(TEXT("Guide.Chat"))));

	// それぞれの間違いが、その行の名前で1件ずつ返る。
	UDataTable* Broken = NewObject<UDataTable>(GetTransientPackage());
	Broken->RowStruct = FTBGuideRow::StaticStruct();
	FTBGuideRow Good;
	Good.Text = TEXT("Guide.Chat");
	Good.bLobby = true;
	Broken->AddRow(TEXT("Good"), Good);
	FTBGuideRow Bad = Good;
	Bad.Action = TEXT("No_Such_Action");
	Broken->AddRow(TEXT("BadAction"), Bad);
	Bad = Good;
	Bad.Text = TEXT("No.Such.Text");
	Broken->AddRow(TEXT("BadText"), Bad);
	Bad = Good;
	Bad.Text = NAME_None;
	Broken->AddRow(TEXT("NoText"), Bad);
	Bad = Good;
	Bad.bLobby = false;
	Broken->AddRow(TEXT("NoScene"), Bad);
	Bad = Good;
	Bad.bHideUnlessCondition = true;
	Broken->AddRow(TEXT("NoCondition"), Bad);
	const TArray<FString> Problems = TB::Guide::Validate(*Broken);
	auto Count = [&Problems](const TCHAR* Row)
	{
		return Problems.FilterByPredicate([Row](const FString& Problem) { return Problem.StartsWith(FString(Row) + TEXT(":")); }).Num();
	};
	TestEqual(TEXT("A correct row has no problem"), Count(TEXT("Good")), 0);
	TestEqual(TEXT("Unknown action"), Count(TEXT("BadAction")), 1);
	TestEqual(TEXT("Text missing from both languages"), Count(TEXT("BadText")), 2);
	TestEqual(TEXT("Empty text"), Count(TEXT("NoText")), 1);
	TestEqual(TEXT("No scene"), Count(TEXT("NoScene")), 1);
	TestEqual(TEXT("Hide flag without a condition"), Count(TEXT("NoCondition")), 1);
	return true;
}
#endif
#endif
