// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Character/TBNPCController.h"
#include "Components/Button.h"
#include "Components/EditableText.h"
#include "Framework/Application/SlateApplication.h"
#include "Input/TBKeyLabels.h"
#include "Components/HorizontalBox.h"
#include "Components/PanelWidget.h"
#include "Components/RichTextBlock.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "UI/TBChatBox.h"
#include "UI/TBChatLine.h"
#include "UI/TBHUD.h"
#include "UI/TBOptionsMenu.h"
#include "Misc/App.h"
#include "UI/TBUIText.h"
#include "Core/TBChat.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBPlayerState.h"
#include "Data/TBRuleData.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerState.h"
#include "HAL/PlatformTime.h"
#include "Misc/ScopeExit.h"

// 改行と制御文字は空白に、前後は詰める。1回の文字数で切り、絵文字の途中では切らない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatCleanTest, "ToonStory.Chat.Clean",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatCleanTest::RunTest(const FString& Parameters)
{
	using TB::Chat::Clean;
	const int32 MaxLength = TB::Rules().Chat.MaxLength;
	TestEqual(TEXT("Plain"), Clean(TEXT("よろしく")), FString(TEXT("よろしく")));
	TestEqual(TEXT("Trim"), Clean(TEXT("  gg  ")), FString(TEXT("gg")));
	TestEqual(TEXT("Newline and tab"), Clean(TEXT("a\nb\tc\r")), FString(TEXT("a b c")));
	// Unicode の改行も空白にする。残るとチャットの RichText がそこで行を分け、名前の書式タグが対にならない。
	TestEqual(TEXT("Unicode line breaks"), Clean(TEXT("a b c\u0085d")), FString(TEXT("a b c d")));
	TestEqual(TEXT("Only spaces"), Clean(TEXT(" \n ")), FString());
	TestEqual(TEXT("Empty"), Clean(TEXT("")), FString());

	const FString Long = FString::ChrN(MaxLength + 5, TEXT('あ'));
	TestEqual(TEXT("Cut at the limit"), Clean(Long).Len(), MaxLength);
	const FString Exact = FString::ChrN(MaxLength, TEXT('a'));
	TestEqual(TEXT("Exactly the limit stays"), Clean(Exact), Exact);
	// 59文字目までが普通の文字で、60〜61文字目が絵文字（サロゲートペア）。半分だけ残さない。
	const FString Emoji = FString::ChrN(MaxLength - 1, TEXT('a')) + TEXT("\U0001F600");
	TestEqual(TEXT("Surrogate pair is not split"), Clean(Emoji), FString::ChrN(MaxLength - 1, TEXT('a')));
	// 切った後ろの空白は詰める。
	const FString SpaceAtCut = FString::ChrN(MaxLength - 1, TEXT('a')) + TEXT(" b");
	TestEqual(TEXT("Trailing space after cut"), Clean(SpaceAtCut), FString::ChrN(MaxLength - 1, TEXT('a')));

	// 見えない幅・向きの文字は消す。それだけの発言は空になる。
	TestEqual(TEXT("Zero width space only"), Clean(TEXT("​​")), FString());
	TestEqual(TEXT("Right-to-left override removed"), Clean(TEXT("a‮b")), FString(TEXT("ab")));
	TestEqual(TEXT("BOM removed"), Clean(TEXT("﻿gg")), FString(TEXT("gg")));

	// 名前の長さでも、絵文字の途中では切らない。
	using TB::Chat::Limit;
	const FString Name = FString::ChrN(TB::Chat::NameLength - 1, TEXT('n')) + TEXT("\U0001F600");
	TestEqual(TEXT("Name keeps the pair whole"), Limit(Name, TB::Chat::NameLength), FString::ChrN(TB::Chat::NameLength - 1, TEXT('n')));
	TestEqual(TEXT("Short text stays"), Limit(TEXT("abc"), 5), FString(TEXT("abc")));
	TestEqual(TEXT("Zero length"), Limit(TEXT("abc"), 0), FString());
	return true;
}

// 遊んでいる最中だけ使えない。連投は間隔で弾き、最初の1回は通す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatRulesTest, "ToonStory.Chat.Rules",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatRulesTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("Lobby"), TB::Chat::IsAvailable(ETBPhase::Lobby));
	TestFalse(TEXT("Playing"), TB::Chat::IsAvailable(ETBPhase::Playing));
	TestTrue(TEXT("Results"), TB::Chat::IsAvailable(ETBPhase::Results));
	TestTrue(TEXT("Aborted"), TB::Chat::IsAvailable(ETBPhase::Aborted));

	TestFalse(TEXT("First message"), TB::Chat::IsTooSoon(-1, 0, 1));
	TestTrue(TEXT("Too soon"), TB::Chat::IsTooSoon(10, 10.5, 1));
	TestFalse(TEXT("Just the interval"), TB::Chat::IsTooSoon(10, 11, 1));
	TestTrue(TEXT("Server is looser than the sender"), TB::Chat::ServerSlack < 1);

	// Steamで遊んでいないときの伏せ字は、そのまま返す。
	TestEqual(TEXT("Filter without a world"), TB::Chat::Filter(nullptr, TEXT("gg"), TEXT("76561197960287930")), FString(TEXT("gg")));
	TestEqual(TEXT("Filter without a sender"), TB::Chat::Filter(nullptr, TEXT("gg"), FString()), FString(TEXT("gg")));
	return true;
}

// 履歴は上限を超えたら古いものから消す。変わるたびにRevisionが進む。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatLogTest, "ToonStory.Chat.Log",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatLogTest::RunTest(const FString& Parameters)
{
	// GameInstanceSubsystemはGameInstanceの中にしか作れない。
	auto* Log = NewObject<UTBChatLog>(NewObject<UGameInstance>());
	const uint32 Start = Log->GetRevision();
	Log->Add(TEXT("A"), TEXT("hi"), true);
	TestEqual(TEXT("One line"), Log->GetLines().Num(), 1);
	TestTrue(TEXT("Self flag"), Log->GetLines()[0].bSelf);
	TestNotEqual(TEXT("Revision moves on add"), Log->GetRevision(), Start);

	for (int32 Index = 0; Index < TB::Chat::MaxLines + 10; ++Index)
	{
		Log->Add(TEXT("B"), FString::FromInt(Index), false);
	}
	TestEqual(TEXT("Capped"), Log->GetLines().Num(), TB::Chat::MaxLines);
	TestEqual(TEXT("Oldest dropped"), Log->GetLines()[0].Text, FString::FromInt(10));
	TestEqual(TEXT("Newest kept"), Log->GetLines().Last().Text, FString::FromInt(TB::Chat::MaxLines + 9));

	Log->AddNotice(TEXT("notice"));
	TestTrue(TEXT("Notice line"), Log->GetLines().Last().bNotice && Log->GetLines().Last().Name.IsEmpty());
	TestFalse(TEXT("Chat line is not a notice"), Log->GetLines()[0].bNotice);

	const uint32 BeforeClear = Log->GetRevision();
	Log->Clear();
	TestEqual(TEXT("Cleared"), Log->GetLines().Num(), 0);
	TestNotEqual(TEXT("Revision moves on clear"), Log->GetRevision(), BeforeClear);
	return true;
}

// 出入りのお知らせの文言。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatNoticeTest, "ToonStory.Chat.Notice",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatNoticeTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("Joined"), TB::Chat::NoticeText(ETBChatNotice::Joined, TEXT("A")), FString(TEXT("Aがあそびにきた！")));
	TestEqual(TEXT("Left"), TB::Chat::NoticeText(ETBChatNotice::Left, TEXT("A")), FString(TEXT("Aがかえっていった")));
	TestEqual(TEXT("Kicked"), TB::Chat::NoticeText(ETBChatNotice::Kicked, TEXT("A")), FString(TEXT("Aはホストにおうちへ帰された")));
	// 本人向けは名前を使わず、表示の言語に合わせて出す。
	TestEqual(TEXT("Self joined ignores the name"), TB::Chat::NoticeText(ETBChatNotice::SelfJoined, TEXT("A")), FString(TEXT("ルームに入室しました。")));
	TestEqual(TEXT("Self joined is translated"), TBText::TranslateNotice(TB::Chat::NoticeText(ETBChatNotice::SelfJoined, FString())),
	          TBText::String(TEXT("Lobby.Joined")));
	return true;
}

// 名前と本文の記号は書式として読まれないよう置き換え、名前だけを Name のスタイルで囲む。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatLineMarkupTest, "ToonStory.Chat.LineMarkup",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatLineMarkupTest::RunTest(const FString& Parameters)
{
	const FString OldLanguage = TBText::GetLanguage();
	ON_SCOPE_EXIT { TBText::SetLanguage(OldLanguage); };
	// 区切りは文言の表から読む。英語の後ろの空白も CSV から消えずに届く。
	if (!TestTrue(TEXT("Switch to English"), TBText::SetLanguage(TEXT("en")))) return false;
	TestEqual(TEXT("English separator keeps its space"), UTBChatLine::LineMarkup(TEXT("Bear"), TEXT("hi")), FString(TEXT("<Name>Bear</>: hi")));
	if (!TestTrue(TEXT("Switch to Japanese"), TBText::SetLanguage(TEXT("ja")))) return false;
	TestEqual(TEXT("Plain line"), UTBChatLine::LineMarkup(TEXT("くま"), TEXT("よろしく")), FString(TEXT("<Name>くま</>：よろしく")));
	TestEqual(TEXT("Markup characters are escaped"), UTBChatLine::LineMarkup(TEXT("<Name>A&B"), TEXT("x<y> \"z\" &lt;")),
	          FString(TEXT("<Name>&lt;Name&gt;A&amp;B</>：x&lt;y&gt; &quot;z&quot; &amp;lt;")));
	TestEqual(TEXT("A closing tag in the name stays text"), UTBChatLine::LineMarkup(TEXT("A</>B"), TEXT("c")),
	          FString(TEXT("<Name>A&lt;/&gt;B</>：c")));
	TestEqual(TEXT("No name, body only"), UTBChatLine::LineMarkup(FString(), TEXT("<b>")), FString(TEXT("&lt;b&gt;")));
	return true;
}

// 入った本人には「入室しました」が1回だけ、ほかの人には名前つきの入室が届く。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatJoinNoticeTest, "ToonStory.Chat.JoinNotice",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatJoinNoticeTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone || !World->GetFirstPlayerController())
	{
		AddError(TEXT("Needs a standalone world with a local player"));
		return false;
	}
	auto* Log = World->GetGameInstance()->GetSubsystem<UTBChatLog>();
	if (!Log) return false;
	TArray<ATBController*> Others;
	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		if (auto* Other = Cast<ATBController>(It->Get())) Others.Add(Other);
	auto* Newcomer = World->SpawnActor<ATBController>();
	if (!Newcomer || !Newcomer->PlayerState) return false;
	ON_SCOPE_EXIT { Newcomer->Destroy(); };
	Newcomer->PlayerState->SetPlayerName(TEXT("Newcomer"));
	// 受け取る人ごとに、出すお知らせを確かめる。スタンドアロンでは全員の分が同じ履歴に入り、届け先を見分けられないため。
	TestTrue(TEXT("The newcomer gets the self join"), TB::Chat::JoinNoticeFor(Newcomer, Newcomer) == ETBChatNotice::SelfJoined);
	for (const ATBController* Other : Others)
		TestTrue(TEXT("Someone already in the room gets the named join"), TB::Chat::JoinNoticeFor(Other, Newcomer) == ETBChatNotice::Joined);
	// 新しい行は番号で見分ける。履歴が上限だと、足した分だけ古い行が消えて数が増えないため。
	const uint64 LastId = Log->GetLines().IsEmpty() ? 0 : Log->GetLines().Last().Id;
	TB::Chat::AnnounceJoin(World, Newcomer);
	int32 Named = 0, Self = 0, Added = 0;
	for (const FTBChatLine& Line : Log->GetLines())
	{
		if (Line.Id <= LastId) continue;
		++Added;
		Named += Line.Text == TB::Chat::NoticeText(ETBChatNotice::Joined, TEXT("Newcomer"));
		Self += Line.Text == TB::Chat::NoticeText(ETBChatNotice::SelfJoined, FString());
		TestTrue(TEXT("Join lines are notices"), Line.bNotice);
	}
	TestEqual(TEXT("Everyone else hears the named join"), Named, Others.Num());
	TestEqual(TEXT("The newcomer gets one self join line"), Self, 1);
	TestEqual(TEXT("No other join lines"), Added, Others.Num() + 1);
	return true;
}

// 閉じている間に行が消えても、行の場所は残す（Collapsedにすると高さが減り、残りの行が一瞬ずれる）。配置そのものは見ない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatFadeLayoutTest, "ToonStory.Chat.FadeKeepsLayout",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatFadeLayoutTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || !World->GetGameInstance()) return false;
	auto* Log = World->GetGameInstance()->GetSubsystem<UTBChatLog>();
	auto* Box = UTBChatBox::Create(World->GetGameInstance());
	if (!Log || !Box) return false;
	Log->Clear();
	Log->Add(TEXT("A"), TEXT("one"), false);
	Log->Add(TEXT("A"), TEXT("two"), false);
	const double Shown = Log->GetLines().Last().Time;
	TArray<UWidget*> Rows;
	Box->RefreshLines(*Log, Shown);
	Box->WidgetTree->ForEachWidget([&Rows](UWidget* Widget)
	{
		if (Cast<UTBChatLine>(Widget)) Rows.Add(Widget);
	});
	TestEqual(TEXT("Both lines built"), Rows.Num(), 2);
	// 発言の行は「名前：本文」を1つの RichText で出す。名前の列で切れたり、本文の列から折り返したりしない。
	if (const auto* Line = Rows.IsEmpty() ? nullptr : Cast<UTBChatLine>(Rows[0]))
	{
		const auto* Rich = Cast<URichTextBlock>(Line->WidgetTree->FindWidget(TEXT("LineText")));
		if (TestNotNull(TEXT("A chat line is one rich text"), Rich))
		{
			TestEqual(TEXT("The rich text holds the name and the body"), Rich->GetText().ToString(), UTBChatLine::LineMarkup(TEXT("A"), TEXT("one")));
			TestTrue(TEXT("The rich text wraps"), Rich->GetAutoWrapText());
			const UDataTable* Styles = Rich->GetTextStyleSet();
			TestTrue(TEXT("The style table colours the name"), Styles && Styles->FindRow<FRichTextStyleRow>(TEXT("Name"), TEXT("Chat")));
		}
	}
	for (UWidget* Row : Rows)
	{
		TestEqual(TEXT("Shown line is visible"), Row->GetVisibility(), ESlateVisibility::HitTestInvisible);
		TestEqual(TEXT("Shown line is opaque"), Row->GetRenderOpacity(), 1.f);
	}

	Box->RefreshLines(*Log, Shown + TB::Rules().Chat.ShowSeconds + 5);
	for (UWidget* Row : Rows)
	{
		TestNotEqual(TEXT("Expired line keeps its place"), Row->GetVisibility(), ESlateVisibility::Collapsed);
		TestEqual(TEXT("Expired line is transparent"), Row->GetRenderOpacity(), 0.f);
	}
	// 場所を残すとスクロール位置が0を超えるので、上下の影（罫線に見える）は描かない設定にする。
	bool bFoundScroll = false;
	Box->WidgetTree->ForEachWidget([this, &bFoundScroll](UWidget* Widget)
	{
		if (const auto* Scroll = Cast<UScrollBox>(Widget))
		{
			bFoundScroll = true;
			TestEqual(TEXT("Top shadow is not drawn"), Scroll->GetWidgetStyle().TopShadowBrush.DrawAs, ESlateBrushDrawType::NoDrawType);
			TestEqual(TEXT("Bottom shadow is not drawn"), Scroll->GetWidgetStyle().BottomShadowBrush.DrawAs, ESlateBrushDrawType::NoDrawType);
		}
	});
	TestTrue(TEXT("Scroll box exists"), bFoundScroll);
	Log->Clear();
	return true;
}

// 履歴が空でも期限切れでも、閉じたチャットを再び開ける入口を残す。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatClosedEntryTest, "ToonStory.Chat.ClosedEntry",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatClosedEntryTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || !World->GetGameInstance()) return false;
	auto* Box = UTBChatBox::Create(World->GetGameInstance());
	if (!TestNotNull(TEXT("Chat widget"), Box)) return false;
	auto* Entry = Cast<UButton>(Box->WidgetTree->FindWidget(TEXT("OpenChatButton")));
	if (!TestNotNull(TEXT("Closed chat has an opener"), Entry)) return false;
	TestFalse(TEXT("The empty chat starts closed"), Box->IsOpen());
	TestEqual(TEXT("The empty chat opener is visible"), Entry->GetVisibility(), ESlateVisibility::Visible);
	TestTrue(TEXT("The opener is enabled"), Entry->GetIsEnabled());
	for (UWidget* Parent = Entry->GetParent(); Parent; Parent = Parent->GetParent())
	{
		TestTrue(TEXT("No ancestor hides or disables clicks on the opener"),
			Parent->GetVisibility() == ESlateVisibility::Visible || Parent->GetVisibility() == ESlateVisibility::SelfHitTestInvisible);
	}
	const auto* Caption = Cast<UTextBlock>(Entry->GetContent());
	if (TestNotNull(TEXT("Chat entry caption"), Caption))
	{
		TestEqual(TEXT("Lobby entry explains how to start typing"), Caption->GetText().ToString(), TBText::String(TEXT("Root.Chat.EnterPrompt")));
		// 結果画面もロビーと同じく、閉じていても入り口を出す（操作ガイドにはチャットを載せない）。
		Box->SetResultsLayout(true);
		TestEqual(TEXT("Closed results chat keeps the opener"), Entry->GetVisibility(), ESlateVisibility::Visible);
		Box->SetResultsLayout(false);
	}
	// 独立したログを使い、実際の部屋の履歴には触らない。
	auto* Log = NewObject<UTBChatLog>(World->GetGameInstance());
	const UWidget* Board = Box->WidgetTree->FindWidget(TEXT("LogFace"));
	if (!TestNotNull(TEXT("Log board"), Board)) return false;
	Box->RefreshLines(*Log, FPlatformTime::Seconds());
	TestEqual(TEXT("Closed chat without lines shows no empty board"), Board->GetRenderOpacity(), 0.f);
	Log->Add(TEXT("A"), TEXT("expired"), false);
	const double Sent = Log->GetLines().Last().Time;
	const double ShowSeconds = TB::Rules().Chat.ShowSeconds;
	// 閉じている間、板は最後の行と一緒に出て、一緒に薄れて消える。
	Box->RefreshLines(*Log, Sent);
	TestEqual(TEXT("A new line brings the board"), Board->GetRenderOpacity(), 1.f);
	Box->RefreshLines(*Log, Sent + ShowSeconds - .5);
	TestEqual(TEXT("The board fades with the last line"), Board->GetRenderOpacity(), .5f, .01f);
	Box->RefreshLines(*Log, Sent + ShowSeconds + 5);
	TestEqual(TEXT("The board leaves with the last line"), Board->GetRenderOpacity(), 0.f);
	TestEqual(TEXT("The opener survives message fading"), Entry->GetVisibility(), ESlateVisibility::Visible);
	// 開いている間は、行が消えた後でも板を出して履歴を見せる。
	Box->SetOpen(true);
	Box->RefreshLines(*Log, Sent + ShowSeconds + 5);
	TestEqual(TEXT("Open chat always shows the board"), Board->GetRenderOpacity(), 1.f);
	Box->SetOpen(false);
	// 結果画面で閉じていても、ロビーと同じ板を使う。
	Box->SetResultsLayout(true);
	TestEqual(TEXT("Closed results chat keeps the board"), Board->GetVisibility(), ESlateVisibility::HitTestInvisible);
	Box->SetResultsLayout(false);
	return true;
}

// 設定を閉じた次のフレームには、再作成されたチャットをマウスでも開ける。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatLobbyRecoveryTest, "ToonStory.Chat.LobbyEntryRecovery",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatLobbyRecoveryTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game && Context.World() && TBLobbySettings::IsLobby(Context.World())) World = Context.World();
	if (!TestNotNull(TEXT("Standalone TB_Lobby world"), World)) return false;
	if (!TestEqual(TEXT("Isolated local process"), World->GetNetMode(), NM_Standalone)) return false;
	auto* PC = Cast<ATBController>(World->GetFirstPlayerController());
	auto* HUD = PC ? Cast<ATBHUD>(PC->GetHUD()) : nullptr;
	auto* State = World->GetGameState<ATBGameState>();
	auto* Pending = World->GetGameInstance()->GetSubsystem<UTBLobbySettings>();
	if (!TestNotNull(TEXT("Local controller"), PC) || !TestNotNull(TEXT("HUD"), HUD) ||
		!TestNotNull(TEXT("Lobby state"), State) || !TestNotNull(TEXT("Lobby handoff"), Pending)) return false;
	if (!TestEqual(TEXT("Lobby phase"), State->Phase, ETBPhase::Lobby) ||
		!TestFalse(TEXT("No travel is pending"), State->bTravelPending) ||
		!TestFalse(TEXT("No other panel is open"), HUD->IsChatBlocked())) return false;
	const FTBSettings OriginalRules = State->Settings;
	const int32 OriginalStage = State->SelectedStage, OriginalPendingStage = Pending->SelectedStage;
	const FString OriginalName = State->StageName;
	const bool bStageSelected = Pending->bStageSelected, bChatWasOpen = PC->IsChatOpen();
	ON_SCOPE_EXIT
	{
		PC->CloseChat();
		HUD->NotifyHitBoxClick(TEXT("CloseSettings"));
		State->Settings = OriginalRules;
		State->SelectedStage = OriginalStage;
		State->StageName = OriginalName;
		Pending->SelectedStage = OriginalPendingStage;
		Pending->bStageSelected = bStageSelected;
		State->ForceNetUpdate();
		PC->PlayerTick(0.f);
		if (bChatWasOpen) PC->OpenChat();
	};
	auto VisibleChat = [&]() -> UTBChatBox*
	{
		TArray<UUserWidget*> Widgets;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, UTBChatBox::StaticClass(), true);
		for (UUserWidget* Widget : Widgets)
			if (Widget->GetOwningPlayer() == PC && Widget->IsInViewport()) return Cast<UTBChatBox>(Widget);
		return nullptr;
	};
	PC->CloseChat();
	for (const FName Exit : {FName(TEXT("CancelStage")), FName(TEXT("SaveStage")), FName(TEXT("Escape"))})
	{
		HUD->NotifyHitBoxClick(TEXT("OpenSettings"));
		TestTrue(TEXT("Game settings opens the stage editor directly"), HUD->IsStagePickerOpen());
		PC->PlayerTick(0.f);
		TestFalse(TEXT("Settings blocks chat input"), PC->CanUseChat());
		TestNull(TEXT("Settings removes the chat widget"), VisibleChat());
		if (Exit == TEXT("Escape")) PC->ToggleLeaveMenu();
		else HUD->NotifyHitBoxClick(Exit);
		TestFalse(*FString::Printf(TEXT("%s returns to the lobby"), *Exit.ToString()), HUD->IsLobbySettingsOpen());
		TestFalse(TEXT("Stage editor closes"), HUD->IsStagePickerOpen());
		PC->PlayerTick(0.f);
		TestTrue(TEXT("Lobby chat is available again"), PC->CanUseChat());
		auto* Box = VisibleChat();
		if (!TestNotNull(TEXT("Chat is recreated after closing settings"), Box)) return false;
		auto* Entry = Cast<UButton>(Box->WidgetTree->FindWidget(TEXT("OpenChatButton")));
		if (!TestNotNull(TEXT("Recreated chat has its entry button"), Entry)) return false;
		TestEqual(TEXT("The entry button is visible"), Entry->GetVisibility(), ESlateVisibility::Visible);
		Entry->OnClicked.Broadcast();
		TestTrue(TEXT("Click opens the normal chat input"), PC->IsChatOpen());
		TestEqual(TEXT("The opener hides while typing"), Entry->GetVisibility(), ESlateVisibility::Collapsed);
		PC->CloseChat();
		TestEqual(TEXT("Closing chat restores the opener"), Entry->GetVisibility(), ESlateVisibility::Visible);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBPadChatTest, "ToonStory.Chat.Gamepad",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBPadChatTest::RunTest(const FString&)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
	if (!PC || !PC->CanUseChat() || !FSlateApplication::IsInitialized()) return false;
	auto& Slate = FSlateApplication::Get();
	const bool bPad = TB::UsingGamepad();
	ON_SCOPE_EXIT
	{
		PC->CloseChat();
		TB::NoteInputDevice(bPad, INPUTDEVICEID_NONE);
	};
	auto Press = [&](FKey Key)
	{
		const FKeyEvent Event(Key, FModifierKeysState(), 0, false, 0, 0);
		Slate.ProcessKeyDownEvent(Event);
		Slate.ProcessKeyUpEvent(Event);
	};
	Slate.SetAllUserFocusToGameViewport();
	if (FApp::CanEverRender() && World->GetMapName().EndsWith(TEXT("TB_Lobby")))
	{
		const auto Viewport = Slate.GetKeyboardFocusedWidget();
		Press(EKeys::Gamepad_Special_Right);
		const auto Start = Slate.GetKeyboardFocusedWidget();
		TestTrue(TEXT("＋でロビーメニューに移る"), Start != Viewport && !PC->IsChatOpen());
		const bool bReady = PC->GetPlayerState<ATBPlayerState>()->bReady;
		for (FKey Key : {EKeys::Gamepad_DPad_Down, EKeys::Gamepad_DPad_Right, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Left})
		{
			Press(Key);
			if (Slate.GetKeyboardFocusedWidget() != Start) break;
		}
		TestEqual(TEXT("選択移動で準備状態を変えない"), PC->GetPlayerState<ATBPlayerState>()->bReady, bReady);
		TestTrue(TEXT("十字キーでロビーの選択が移る"), Slate.GetKeyboardFocusedWidget() != Start);
		Press(EKeys::Gamepad_FaceButton_Right);
		TestTrue(TEXT("Bでロビー操作に戻る"), Slate.GetKeyboardFocusedWidget() == Viewport);
		Press(EKeys::Gamepad_Special_Right);
		Press(EKeys::Gamepad_FaceButton_Bottom);
		TArray<UUserWidget*> Options;
		UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Options, UTBOptionsMenu::StaticClass(), true);
		if (!TestTrue(TEXT("決定で設定を開く"), Options.Num() == 1)) return false;
		Press(EKeys::Gamepad_FaceButton_Right);
		TestFalse(TEXT("戻るでロビーに戻る"), Options[0]->IsInViewport());
		Press(EKeys::Gamepad_DPad_Left);
		Press(EKeys::Gamepad_FaceButton_Left);
		TestFalse(TEXT("旧ショートカットではチャットを開かない"), PC->IsChatOpen());
	}
	Press(EKeys::Gamepad_Special_Left);
	if (!TestTrue(TEXT("−だけでチャットを開く"), PC->IsChatOpen())) return false;
	TArray<UUserWidget*> Widgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, UTBChatBox::StaticClass(), true);
	if (Widgets.IsEmpty()) return false;
	const auto* Input = Cast<UEditableText>(Widgets[0]->WidgetTree->FindWidget(TEXT("Input")));
	if (!TestNotNull(TEXT("チャット入力欄"), Input)) return false;
	Press(EKeys::Gamepad_DPad_Down);
	Press(EKeys::Gamepad_FaceButton_Bottom);
	TestEqual(TEXT("文字を追加"), Input->GetText().ToString(), FString(TEXT("a")));
	Press(EKeys::Gamepad_FaceButton_Left);
	TestTrue(TEXT("末尾を削除"), Input->GetText().IsEmpty());
	Press(EKeys::Gamepad_DPad_Up);
	Press(EKeys::Gamepad_FaceButton_Bottom);
	TestFalse(TEXT("定型文を下書きに入れる"), Input->GetText().IsEmpty());
	Press(EKeys::Gamepad_FaceButton_Right);
	TestFalse(TEXT("送らずに閉じる"), PC->IsChatOpen());
	return !HasAnyErrors();
}

// 抜けたお知らせは本物のプレイヤーだけ。NPCのコントローラーを壊しても（RemoveNPCsと同じ）出さない。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBChatLeaveNoticeTest, "ToonStory.Chat.LeaveNotice",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBChatLeaveNoticeTest::RunTest(const FString& Parameters)
{
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
		if (Context.WorldType == EWorldType::Game) World = Context.World();
	if (!World || World->GetNetMode() != NM_Standalone || !World->GetAuthGameMode<ATBGameMode>())
	{
		AddError(FString::Printf(TEXT("Needs a standalone lobby world (world=%s mode=%s)"), World ? *World->GetMapName() : TEXT("none"),
		                         World && World->GetAuthGameMode() ? *World->GetAuthGameMode()->GetClass()->GetName() : TEXT("none")));
		return false;
	}
	auto* Log = World->GetGameInstance()->GetSubsystem<UTBChatLog>();
	if (!Log) return false;

	// 本物が抜けたときは、残った人（このテストの本人）にお知らせが届く。ここが届かないと、下のNPCの確認が意味を持たない。
	const int32 Before = Log->GetLines().Num();
	auto* Real = World->SpawnActor<ATBController>();
	if (!Real || !Real->PlayerState) return false;
	Real->PlayerState->SetPlayerName(TEXT("Real"));
	Real->Destroy();
	TestEqual(TEXT("Real player leave is announced"), Log->GetLines().Num(), Before + 1);
	if (Log->GetLines().Num() > Before)
	{
		TestEqual(TEXT("Real player leave text"), Log->GetLines().Last().Text, TB::Chat::NoticeText(ETBChatNotice::Left, TEXT("Real")));
	}

	const int32 BeforeBot = Log->GetLines().Num();
	auto* Bot = World->SpawnActor<ATBNPCController>();
	auto* Info = Bot ? Bot->GetPlayerState<ATBPlayerState>() : nullptr;
	if (!Info) return false;
	Info->SetIsABot(true);
	Info->SetPlayerName(TEXT("NPC Human 1"));
	Bot->Destroy();
	TestEqual(TEXT("NPC leave is not announced"), Log->GetLines().Num(), BeforeBot);
	return true;
}
#endif
