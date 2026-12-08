// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "UI/TBGuideRow.h"
#include "Input/TBKeyLabels.h"
#include "UI/TBUIText.h"

namespace TB::Guide::Tags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Carrying, "TB.Guide.State.Carrying", "おもちゃを運んでいる（人間）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(CanInteract, "TB.Guide.State.CanInteract", "つかめる物が手元にある、または運んでいる（人間）");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(BoxHasToy, "TB.Guide.State.BoxHasToy", "箱に入れられたおもちゃがいる");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Host, "TB.Guide.State.Host", "自分がホスト");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(PushToTalk, "TB.Guide.State.PushToTalk", "V を押している間だけ話す設定（オープンマイクではない）");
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
	View.bHidden = Context.bHidden;
	View.ToggleKey = TB::KeyLabel(PC, TB::Keys::GuideToggle);
	View.TalkKey = TB::KeyLabel(PC, TB::Keys::PushToTalk);
	View.bTalking = Context.bTalking;
	View.bOpenMic = Context.bOpenMic;
	View.VoiceLevel = Context.VoiceLevel;
	if (!Table || Context.Scene == ETBGuideScene::None) return View;

	TArray<const FTBGuideRow*> Rows;
	Table->ForeachRow<FTBGuideRow>(TEXT("TBGuide"), [&](const FName&, const FTBGuideRow& Row)
	{
		if (Row.AppliesTo(Context.Scene)) Rows.Add(&Row);
	});
	// 同じ並びの行は、表の並びのまま。
	Rows.StableSort([](const FTBGuideRow& A, const FTBGuideRow& B) { return A.Order < B.Order; });

	for (const FTBGuideRow* Row : Rows)
	{
		// 濃さではなく有無で切り替える行。条件の札が無ければ、並べずに飛ばす。
		if (Row->bHideUnlessCondition && Row->Condition.IsValid() && !Context.States.HasTag(Row->Condition)) continue;
		FTBGuideLine Line;
		if (!Row->Action.IsNone())
		{
			Line.Key = Row->Action == TB::Keys::MoveForward ? TB::MoveKeysLabel(PC) : TB::KeyLabel(PC, Row->Action);
		}
		else
		{
			Line.Key = Row->FixedKey;
		}
		Line.Text = Row->Text.IsNone() ? FString() : TBText::String(*Row->Text.ToString());
		Line.bHold = Row->bHold;
		Line.bDim = Row->Condition.IsValid() && !Context.States.HasTag(Row->Condition);
		(Row->Group == ETBGuideGroup::Emote ? View.Emotes : View.Lines).Add(MoveTemp(Line));
	}
	return View;
}
