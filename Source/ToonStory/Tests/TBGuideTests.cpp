#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "Core/TBController.h"
#include "Engine/DataTable.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EnhancedInputSubsystems.h"
#include "Input/TBKeyLabels.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Tests/TBKeyRemapper.h"
#include "UI/TBGuideRow.h"
#include "UI/TBUIText.h"

namespace
{
	FTBGuideRow Row(FName Action, const TCHAR* Text, int32 Order, ETBGuideScene Scene, FGameplayTag Condition = FGameplayTag(),
	    bool bExpandedOnly = false, bool bHold = false, ETBGuideGroup Group = ETBGuideGroup::Main)
	{
		FTBGuideRow Out;
		Out.Action = Action;
		Out.Text = Text;
		Out.Order = Order;
		Out.Condition = Condition;
		Out.bExpandedOnly = bExpandedOnly;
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

	FTBGuideContext Context(ETBGuideScene Scene, std::initializer_list<FGameplayTag> States = {}, bool bExpanded = false)
	{
		FTBGuideContext Out;
		Out.Scene = Scene;
		for (const FGameplayTag& State : States) Out.States.AddTag(State);
		Out.bExpanded = bExpanded;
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
	    Row(TB::Keys::Jump, TEXT("Keys.Action.Common_Jump"), 30, ETBGuideScene::Human, FGameplayTag(), true),
	    Row(TB::Keys::HumanCrouch, TEXT("Keys.Action.Human_Crouch"), 15, ETBGuideScene::Human, FGameplayTag(), false, true),
	    Row(TB::Keys::EmoteWave, TEXT("Keys.Action.Common_EmoteWave"), 10, ETBGuideScene::Lobby, FGameplayTag(), false, false, ETBGuideGroup::Emote),
	    Row(TB::Keys::LobbyStart, TEXT("Keys.Action.Lobby_Start"), 20, ETBGuideScene::Lobby, Tags::Host),
	});

	// 場面で選ばれ、並び順で並ぶ（表の並びではない）。
	FTBGuideView Human = Build(Table, nullptr, Context(ETBGuideScene::Human));
	if (!TestEqual(TEXT("Human rows, H-only hidden"), Human.Lines.Num(), 3)) return false;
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

	// H を押している間だけ出る行。
	const FTBGuideView Expanded = Build(Table, nullptr, Context(ETBGuideScene::Human, {}, true));
	TestEqual(TEXT("H-only row appears while held"), Expanded.Lines.Num(), 4);
	TestEqual(TEXT("H-only row is last by order"), Expanded.Lines.Last().Key, FString(TEXT("Space")));
	TestTrue(TEXT("The view remembers H"), Expanded.bExpanded);

	// エモートは別の一覧に入る。出る場面は表で決まる。
	const FTBGuideView Lobby = Build(Table, nullptr, Context(ETBGuideScene::Lobby));
	TestEqual(TEXT("Emote goes to the emote list"), Lobby.Emotes.Num(), 1);
	TestEqual(TEXT("Not in the main list"), Lobby.Lines.Num(), 1);
	TestTrue(TEXT("Start is dim for a guest"), Lobby.Lines[0].bDim);
	TestFalse(TEXT("Start is bright for the host"), Build(Table, nullptr, Context(ETBGuideScene::Lobby, {Tags::Host})).Lines[0].bDim);
	TestEqual(TEXT("No emotes in a match"), Human.Emotes.Num(), 0);

	// 声を送っているかと声の大きさは、そのまま渡る。
	FTBGuideContext Talking = Context(ETBGuideScene::Human);
	Talking.bTalking = true;
	Talking.VoiceLevel = .5f;
	const FTBGuideView TalkingView = Build(Table, nullptr, Talking);
	TestTrue(TEXT("Talking passes through"), TalkingView.bTalking);
	TestEqual(TEXT("Voice level passes through"), TalkingView.VoiceLevel, .5f);

	// オープンマイク: 「マイク ON」の印が渡り、V（PushToTalk）の行は、濃さではなく有無で消える。プッシュトゥトークでは出る。
	FTBGuideRow Voice = Row(TB::Keys::PushToTalk, TEXT("Guide.Talk"), 80, ETBGuideScene::Human, Tags::PushToTalk);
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
	TestEqual(TEXT("Without the flag, the row stays (dim)"), Build(MakeTable({Row(TB::Keys::PushToTalk, TEXT("Guide.Talk"), 80, ETBGuideScene::Human, Tags::PushToTalk)}), nullptr, Context(ETBGuideScene::Human)).Lines.Num(), 1);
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

	FTBGuideRow Menu = Row(NAME_None, TEXT("Guide.Menu"), 20, ETBGuideScene::Human);
	Menu.FixedKey = TEXT("Esc");
	UDataTable* Table = MakeTable({
	    Row(TB::Keys::HumanInteract, TEXT("Keys.Action.Human_Interact"), 10, ETBGuideScene::Human),
	    Menu,
	    Row(NAME_None, TEXT("Guide.RemoteTV"), 30, ETBGuideScene::Human),
	    Row(TB::Keys::MoveForward, TEXT("Guide.Move"), 5, ETBGuideScene::Human),
	});
	const FTBGuideContext Human = Context(ETBGuideScene::Human);
	FTBGuideView Before = TB::Guide::Build(Table, PC, Human);
	if (!TestEqual(TEXT("Rows"), Before.Lines.Num(), 4)) return false;
	TestEqual(TEXT("Move shows the four keys together"), Before.Lines[0].Key, TB::MoveKeysLabel(PC));
	TestEqual(TEXT("Default interact key"), Before.Lines[1].Key, TB::KeyLabel(PC, TB::Keys::HumanInteract));
	TestEqual(TEXT("Fixed key"), Before.Lines[2].Key, FString(TEXT("Esc")));
	TestTrue(TEXT("No key, text only"), Before.Lines[3].Key.IsEmpty() && !Before.Lines[3].Text.IsEmpty());

	FTBKeyRemapper Remapper(*this, User);
	Remapper.Remap(TB::Keys::HumanInteract, EKeys::Y);
	const FTBGuideView After = TB::Guide::Build(Table, PC, Human);
	TestEqual(TEXT("The cap follows the new assignment"), After.Lines[1].Key, FString(TEXT("Y")));
	TestFalse(TEXT("The view changes, so the widget refreshes"), Before == After);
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
	TestEqual(TEXT("Japanese mic on"), TBText::String(TEXT("Guide.MicOn")), FString(TEXT("マイク ON")));
	if (!TestTrue(TEXT("English"), TBText::SetLanguage(TEXT("en")))) return false;
	const FTBGuideView English = TB::Guide::Build(Table, nullptr, Human);
	TestEqual(TEXT("English text"), English.Lines[0].Text, FString(TEXT("Move")));
	TestNotEqual(TEXT("English text from the key table"), English.Lines[1].Text, Japanese.Lines[1].Text);
	TestEqual(TEXT("English mic on"), TBText::String(TEXT("Guide.MicOn")), FString(TEXT("Mic on")));
	TestFalse(TEXT("The view changes, so the widget refreshes"), Japanese == English);
	return true;
}

#if WITH_EDITOR
// 表の元の CSV（Content/UI/Guide/DT_HudGuide.csv）が読めて、キーと文言が実在し、日英どちらにも文言がある。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBGuideTableCsvTest, "ToonStory.UI.Guide.TableCsv",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBGuideTableCsvTest::RunTest(const FString& Parameters)
{
	FString Csv;
	if (!TestTrue(TEXT("Table CSV exists"), FFileHelper::LoadFileToString(Csv, *(FPaths::ProjectContentDir() / TEXT("UI/Guide/DT_HudGuide.csv")))))
		return false;
	UDataTable* Table = NewObject<UDataTable>(GetTransientPackage());
	Table->RowStruct = FTBGuideRow::StaticStruct();
	for (const FString& Problem : Table->CreateTableFromCSVString(Csv)) AddError(Problem);
	TestTrue(TEXT("Has rows"), Table->GetRowMap().Num() > 0);

	const FString OriginalLanguage = TBText::GetLanguage();
	const FString OriginalCulture = FInternationalization::Get().GetCurrentCulture()->GetName();
	ON_SCOPE_EXIT
	{
		TBText::SetLanguage(OriginalLanguage);
		FInternationalization::Get().SetCurrentCulture(OriginalCulture);
	};
	for (const TCHAR* Language : {TEXT("ja"), TEXT("en")})
	{
		if (!TestTrue(Language, TBText::SetLanguage(Language))) continue;
		Table->ForeachRow<FTBGuideRow>(TEXT("Test"), [&](const FName& Name, const FTBGuideRow& Item)
		{
			const FString Where = FString::Printf(TEXT("%s (%s)"), *Name.ToString(), Language);
			if (!Item.Action.IsNone())
				TestTrue(*(Where + TEXT(" action is a TB::Keys name")), TB::Keys::All().Contains(Item.Action));
			const FString Text = TBText::String(*Item.Text.ToString());
			TestTrue(*(Where + TEXT(" text exists")), !Item.Text.IsNone() && !Text.IsEmpty() && !Text.Contains(TEXT("MISSING")));
			TestTrue(*(Where + TEXT(" has a scene")), Item.bLobby || Item.bHuman || Item.bToy || Item.bBox || Item.bResults);
			TestTrue(*(Where + TEXT(" hide flag needs a condition")), !Item.bHideUnlessCondition || Item.Condition.IsValid());
			TestTrue(*(Where + TEXT(" condition is registered")), !Item.Condition.IsValid() || Item.Condition.ToString().StartsWith(TEXT("TB.Guide.State.")));
		});
	}
	return true;
}
#endif
#endif
