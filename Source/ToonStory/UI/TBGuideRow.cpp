// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBGuideRow.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBUIText.h"
#include "Core/TBGameUserSettings.h"

namespace TB::Guide::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Carrying, "TB.Guide.State.Carrying", "おもちゃか道具を持っていて、おろせる（人間）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(CanInteract, "TB.Guide.State.CanInteract", "Eで操作できる相手がいる、または運んでいる（人間）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(BoxHasToy, "TB.Guide.State.BoxHasToy", "箱に入れられたおもちゃがいる");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Host, "TB.Guide.State.Host", "自分がホスト");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PushToTalk, "TB.Guide.State.PushToTalk", "V を押している間だけ話す設定（オープンマイクではない）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(CanSwitchView, "TB.Guide.State.CanSwitchView", "結果の観戦で、切り替え先の勝者がいる");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(CarryingItem, "TB.Guide.State.CarryingItem", "道具を持っている（人間）");
}

TArray<FName> UTBGuideOptions::GetActions()
{
	TArray<FName> Names = {NAME_None};
	Names.Append(TB::Keys::All());
	return Names;
}

TArray<FName> UTBGuideOptions::GetTexts()
{
	TArray<FName> Names;
	for (const FString& Key : TBText::Keys(TEXT("ja"))) Names.Add(*Key);
	Names.Sort(FNameLexicalLess());
	return Names;
}

TArray<FString> TB::Guide::Validate(const UDataTable& Table)
{
	TArray<FString> Problems;
	if (Table.GetRowStruct() != FTBGuideRow::StaticStruct())
	{
		Problems.Add(TEXT("行の構造体が FTBGuideRow ではない"));
		return Problems;
	}
	const TSet<FString> Japanese(TBText::Keys(TEXT("ja")));
	const TSet<FString> English(TBText::Keys(TEXT("en")));
	Table.ForeachRow<FTBGuideRow>(TEXT("TBGuide"), [&](const FName& Name, const FTBGuideRow& Row)
	{
		auto Report = [&](const FString& What) { Problems.Add(FString::Printf(TEXT("%s: %s"), *Name.ToString(), *What)); };
		if (!Row.Action.IsNone() && !TB::Keys::All().Contains(Row.Action))
			Report(FString::Printf(TEXT("Action の %s という操作は無い"), *Row.Action.ToString()));
		if (Row.Text.IsNone())
		{
			Report(TEXT("Text が空"));
		}
		else
		{
			if (!Japanese.Contains(Row.Text.ToString())) Report(FString::Printf(TEXT("Text の %s が ja.csv に無い"), *Row.Text.ToString()));
			if (!English.Contains(Row.Text.ToString())) Report(FString::Printf(TEXT("Text の %s が en.csv に無い"), *Row.Text.ToString()));
		}
		if (!Row.bLobby && !Row.bHuman && !Row.bToy && !Row.bBox && !Row.bResults) Report(TEXT("出す場面が1つも選ばれていない"));
		if (Row.bHideUnlessCondition && !Row.Condition.IsValid()) Report(TEXT("bHideUnlessCondition には Condition が要る"));
		if (Row.Condition.IsValid() && !Row.Condition.ToString().StartsWith(TEXT("TB.Guide.State.")))
			Report(TEXT("Condition は TB.Guide.State の下から選ぶ"));
	});
	return Problems;
}

bool FTBGuideRow::AppliesTo(ETBGuideScene Scene) const
{
	switch (Scene)
	{
	case ETBGuideScene::Lobby: return bLobby;
	case ETBGuideScene::Human: return bHuman;
	case ETBGuideScene::Toy: return bToy;
	case ETBGuideScene::Box: return bBox;
	case ETBGuideScene::Results: return bResults;
	default: return false;
	}
}

FTBGuideView TB::Guide::Build(const UDataTable* Table, const APlayerController* PC, const FTBGuideContext& Context)
{
	FTBGuideView View;
	View.bGamepad = PC && TB::UsingGamepad();
	View.bHidden = Context.bHidden;
	View.ToggleKey = TB::KeyLabel(PC, TB::Keys::GuideToggle);
	View.TalkKey = TB::KeyLabel(PC, TB::Keys::PushToTalk);
	View.bTalking = Context.bTalking;
	View.bOpenMic = Context.bOpenMic;
	View.bMicMuted = Context.bMicMuted;
	View.VoiceLevel = Context.VoiceLevel;
	if (!Table || Context.Scene == ETBGuideScene::None) return View;

	const bool bPad = View.bGamepad;
	bool bHasMenu = false;
	TArray<const FTBGuideRow*> Rows;
	Table->ForeachRow<FTBGuideRow>(TEXT("TBGuide"), [&](const FName&, const FTBGuideRow& Row)
	{
		if (Context.bToyCelebration && Row.Group == ETBGuideGroup::Emote)
		{
			if (Row.bLobby && Row.Action != TB::Keys::EmoteHairDisappear) Rows.Add(&Row);
		}
		else if (Row.AppliesTo(Context.Scene)) Rows.Add(&Row);
	});
	// 同じ並びの行は、表の並びのまま。
	Rows.StableSort([](const FTBGuideRow& A, const FTBGuideRow& B) { return A.Order < B.Order; });

	for (const FTBGuideRow* Row : Rows)
	{
		// 濃さではなく有無で切り替える行。条件の札が無ければ、並べずに飛ばす。
		if (Row->bHideUnlessCondition && Row->Condition.IsValid() && !Context.States.HasTag(Row->Condition)) continue;
		FTBGuideLine Line;
		Line.Action = Row->Action;
		if (Row->Group == ETBGuideGroup::Emote && bPad) Line.Key.Reset();
		else if (!Row->Action.IsNone())
		{
			Line.Key = Row->Action == TB::Keys::MoveForward ? TB::MoveKeysLabel(PC) : TB::KeyLabel(PC, Row->Action);
		}
		else
		{
			Line.Key = Row->FixedKey;
			if (bPad)
			{
				if (Line.Key == TEXT("Enter")) Line.Key = TB::FormatKey(EKeys::Gamepad_Special_Left);
				else if (Line.Key == TEXT("Esc"))
				{
					bHasMenu = true;
					Line.Key = TB::FormatKey(EKeys::Gamepad_Special_Right);
				}
			}
		}
		Line.Text = Row->Text.IsNone() ? FString() : TBText::String(*Row->Text.ToString());
		Line.bHold = Row->bHold;
		if (bPad && Row->Action == TB::Keys::ToySprint)
			if (const auto* Settings = UTBGameUserSettings::Get()) Line.bHold = !Settings->UsesToggleSprint();
		if (bPad && Row->Action == TB::Keys::ResultsNext)
			View.Lines.Add({TB::FormatKey(EKeys::Gamepad_DPad_Left), TBText::GetLanguage() == TEXT("en") ? TEXT("Previous player") : TEXT("前のプレイヤー")});
		Line.bDim = Row->Condition.IsValid() && !Context.States.HasTag(Row->Condition);
		(Row->Group == ETBGuideGroup::Emote ? View.Emotes : View.Lines).Add(MoveTemp(Line));
	}
	if (bPad && !bHasMenu && Context.Scene != ETBGuideScene::Results)
		View.Lines.Add({TB::FormatKey(EKeys::Gamepad_Special_Right), TBText::GetLanguage() == TEXT("en") ? TEXT("Menu") : TEXT("メニュー")});
	return View;
}
