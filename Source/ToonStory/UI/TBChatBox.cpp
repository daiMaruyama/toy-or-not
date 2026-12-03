// Copyright (c) 2026 Mamodou. All Rights Reserved.

#include "TBChatBox.h"
#include "UI/TBUIText.h"
#include "Audio/TBAudioSubsystem.h"
#include "Blueprint/WidgetTree.h"
#include "Components/Button.h"
#include "Components/EditableText.h"
#include "Components/ScrollBox.h"
#include "Components/SizeBox.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Core/TBChat.h"
#include "Core/TBController.h"
#include "Data/TBRuleData.h"
#include "Engine/GameInstance.h"
#include "HAL/PlatformTime.h"
#include "ToonStory.h"
#include "UI/TBChatLine.h"

namespace
{
	const TCHAR* ChatBoxPath = TEXT("/Game/UI/Designer/WBP_ChatBox.WBP_ChatBox_C");

	UClass* LoadChatBoxClass()
	{
		UClass* Class = LoadClass<UTBChatBox>(nullptr, ChatBoxPath);
		if (!Class)
		{
			UE_LOG(LogToonStory, Error, TEXT("%s が見つからないので、チャットを出せない"), ChatBoxPath);
		}
		return Class;
	}
}

UTBChatBox* UTBChatBox::Create(APlayerController* Owner)
{
	UClass* Class = Owner ? LoadChatBoxClass() : nullptr;
	return Class ? CreateWidget<UTBChatBox>(Owner, Class) : nullptr;
}

UTBChatBox* UTBChatBox::Create(UGameInstance* Owner)
{
	UClass* Class = Owner ? LoadChatBoxClass() : nullptr;
	return Class ? CreateWidget<UTBChatBox>(Owner, Class) : nullptr;
}

void UTBChatBox::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	if (!Panel)
	{
		UE_LOG(LogToonStory, Error, TEXT("チャットは WBP_ChatBox から作ること（UTBChatBox::Create）"));
		return;
	}
	bLinesReady = LineClass && NoticeClass;
	if (!bLinesReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_ChatBox の LineClass と NoticeClass が未設定なので、チャットの行を出せない"));
	}
	// 板の外のクリックはHUDのボタンへ通す。
	SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Input->OnTextChanged.AddDynamic(this, &UTBChatBox::TextChanged);
	Input->OnTextCommitted.AddDynamic(this, &UTBChatBox::TextCommitted);
	SendChatButton->OnClicked.AddDynamic(this, &UTBChatBox::SendClicked);
	OpenChatButton->OnClicked.AddDynamic(this, &UTBChatBox::OpenClicked);
	OpenChatCompactButton->OnClicked.AddDynamic(this, &UTBChatBox::OpenClicked);
	ApplyTexts();
	SetResultsLayout(false);
	SetOpen(false);
}

void UTBChatBox::ApplyTexts()
{
	Input->SetHintText(TBText::Get(TEXT("Root.Chat.Placeholder")));
	SendCaption->SetText(TBText::Get(TEXT("Root.Chat.Send")));
	OpenCaption->SetText(TBText::Get(TEXT("Root.Chat.EnterPrompt")));
	OpenCompactCaption->SetText(TBText::Get(TEXT("Root.Chat.Open")));
}

void UTBChatBox::SetResultsLayout(bool bInResults)
{
	if (bLayoutApplied && bResults == bInResults)
	{
		return;
	}
	bLayoutApplied = true;
	bResults = bInResults;
	UpdatePanelLayout();
}

// 状態（開いている・結果画面で閉じている）に合わせて、WBP の部品を選ぶ。見た目と寸法は WBP が持つ。
void UTBChatBox::UpdatePanelLayout()
{
	const bool Compact = bResults && !bOpen;
	PanelSize->SetHeightOverride(bOpen ? OpenHeight : ClosedHeight);
	BottomMargin->SetHeightOverride(bResults ? ResultsBottomMargin : LobbyBottomMargin);
	InputPlate->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::SelfHitTestInvisible);
	SendChatButton->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	LogFace->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	InputFace->SetVisibility(Compact ? ESlateVisibility::Collapsed : ESlateVisibility::HitTestInvisible);
	OpenChatButton->SetVisibility(bOpen || Compact ? ESlateVisibility::Collapsed : ESlateVisibility::Visible);
	OpenChatCompactButton->SetVisibility(Compact ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UTBChatBox::SetOpen(bool bInOpen)
{
	bOpen = bInOpen;
	UpdatePanelLayout();
	Panel->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::SelfHitTestInvisible);
	LogBack->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::HitTestInvisible);
	InputBack->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	Input->SetVisibility(bOpen ? ESlateVisibility::Visible : ESlateVisibility::Hidden);
	if (bOpen)
	{
		Input->SetKeyboardFocus();
	}
	RequestScrollToEnd();
}

// ScrollToEndは次のTickで、その時点の高さを使って消費される。行を出した直後は高さがまだ古いので、数フレーム続けて頼む。
void UTBChatBox::RequestScrollToEnd()
{
	ScrollRetryFrames = 3;
}

// 履歴は後ろに足すか、前から消すか、全部消すかだけ。消えた行を前から外し、増えた行を後ろに足す。
void UTBChatBox::Sync(const UTBChatLog& Log)
{
	BuiltRevision = Log.GetRevision();
	const auto& Lines = Log.GetLines();
	const uint64 FirstId = Lines.IsEmpty() ? MAX_uint64 : Lines[0].Id;
	int32 Removed = 0;
	while (Removed < LineIds.Num() && LineIds[Removed] < FirstId)
	{
		LineBox->RemoveChild(LineWidgets[Removed]);
		++Removed;
	}
	LineWidgets.RemoveAt(0, Removed);
	LineIds.RemoveAt(0, Removed);
	LineOpacity.RemoveAt(0, Removed);
	const uint64 LastId = LineIds.IsEmpty() ? 0 : LineIds.Last();
	for (const FTBChatLine& Line : Lines)
	{
		if (Line.Id > LastId)
		{
			AddLine(Line);
		}
	}
	RequestScrollToEnd();
}

void UTBChatBox::AddLine(const FTBChatLine& Line)
{
	auto* Row = CreateWidget<UTBChatLine>(this, Line.bNotice ? NoticeClass : LineClass);
	// 履歴に陣営情報は無い。青いラベルは送信者の表示で、陣営色ではない。
	Row->SetLine(Line.Name, Line.bNotice ? TBText::TranslateNotice(Line.Text) : Line.Text);
	LineBox->AddChildToVerticalBox(Row);
	LineWidgets.Add(Row);
	LineIds.Add(Line.Id);
	LineOpacity.Add(-1.f); // まだ何も入れていない
}

// 開いている間は全部。閉じている間は新しい発言だけを出し、最後の1秒で薄れさせる。変わった行にだけ入れる。
// 消えた行はCollapsedにせず、透明のまま場所を残す。高さが減ると、ScrollToEndが古い高さで処理される数フレームに、残りの行がずれるため。
void UTBChatBox::RefreshLines(const UTBChatLog& Log, double Now)
{
	if (!bLinesReady)
	{
		return;
	}
	if (BuiltLanguageRevision != TBText::GetRevision())
	{
		LineBox->ClearChildren();
		LineWidgets.Reset();
		LineIds.Reset();
		LineOpacity.Reset();
		ApplyTexts();
	}
	if (Log.GetRevision() != BuiltRevision || BuiltLanguageRevision != TBText::GetRevision())
	{
		Sync(Log);
		BuiltLanguageRevision = TBText::GetRevision();
	}
	const double ShowSeconds = TB::Rules().Chat.ShowSeconds;
	const auto& Lines = Log.GetLines();
	// ログの板は、閉じている間は最後の行と一緒に出て一緒に薄れる。行が無ければ空の板は出さない。
	const float BoardOpacity = bOpen ? 1.f
	    : Lines.IsEmpty() ? 0.f : FMath::Clamp(float(ShowSeconds - (Now - Lines.Last().Time)), 0.f, 1.f);
	if (LogFace->GetRenderOpacity() != BoardOpacity)
	{
		LogFace->SetRenderOpacity(BoardOpacity);
	}
	for (int32 Index = 0; Index < LineWidgets.Num() && Index < Lines.Num(); ++Index)
	{
		const float Opacity = bOpen ? 1.f : FMath::Clamp(float(ShowSeconds - (Now - Lines[Index].Time)), 0.f, 1.f);
		if (Opacity == LineOpacity[Index])
		{
			continue;
		}
		if (LineOpacity[Index] < 0)
		{
			LineWidgets[Index]->SetVisibility(ESlateVisibility::HitTestInvisible);
		}
		LineWidgets[Index]->SetRenderOpacity(Opacity);
		LineOpacity[Index] = Opacity;
	}
}

void UTBChatBox::NativeTick(const FGeometry& Geometry, float DeltaTime)
{
	Super::NativeTick(Geometry, DeltaTime);
	const auto* Log = GetGameInstance() ? GetGameInstance()->GetSubsystem<UTBChatLog>() : nullptr;
	if (!Log)
	{
		return;
	}
	RefreshLines(*Log, FPlatformTime::Seconds());
	if (ScrollRetryFrames > 0)
	{
		--ScrollRetryFrames;
		Scroll->ScrollToEnd();
	}
}

void UTBChatBox::TextChanged(const FText& Text)
{
	const FString Value = Text.ToString();
	const int32 MaxLength = TB::Rules().Chat.MaxLength;
	if (Value.Len() > MaxLength)
	{
		Input->SetText(FText::FromString(TB::Chat::Limit(Value, MaxLength)));
	}
}

void UTBChatBox::TextCommitted(const FText& Text, ETextCommit::Type Method)
{
	auto* PC = Cast<ATBController>(GetOwningPlayer());
	// 閉じたあとのフォーカス移動でも呼ばれる。
	if (!bOpen || !PC)
	{
		return;
	}
	if (Method != ETextCommit::OnEnter)
	{
		PC->CloseChat(); // ほかをクリックした。書きかけは残す
		return;
	}
	const FString Message = TB::Chat::Clean(Text.ToString());
	if (!Message.IsEmpty() && !PC->SendChat(Message))
	{
		if (auto* Audio = PC->GetGameInstance()->GetSubsystem<UTBAudioSubsystem>())
		{
			Audio->PlaySoundEvent(ETBSoundEvent::UIError);
		}
		return;
	}
	Input->SetText(FText::GetEmpty());
	PC->CloseChat();
}

void UTBChatBox::SendClicked()
{
	if (!bOpen) { OpenClicked(); return; }
	if (!Input) return;
	TextCommitted(Input->GetText(), ETextCommit::OnEnter);
	// 連続送信制限などで送れなかった場合は、入力を残してすぐ修正できるようにする。
	if (bOpen) Input->SetKeyboardFocus();
}

void UTBChatBox::OpenClicked()
{
	if (auto* PC = Cast<ATBController>(GetOwningPlayer())) PC->OpenChat();
}

FReply UTBChatBox::NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	if (bOpen && KeyEvent.GetKey() == EKeys::Escape)
	{
		Input->SetText(FText::GetEmpty());
		if (auto* PC = Cast<ATBController>(GetOwningPlayer()))
		{
			PC->CloseChat();
		}
		return FReply::Handled();
	}
	return Super::NativeOnPreviewKeyDown(Geometry, KeyEvent);
}

// 打っている間のキーは、入力欄が使わなかったものもゲーム（準備・開始など）へ渡さない。
FReply UTBChatBox::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	return bOpen ? FReply::Handled() : Super::NativeOnKeyDown(Geometry, KeyEvent);
}

FReply UTBChatBox::NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent)
{
	return bOpen ? FReply::Handled() : Super::NativeOnKeyUp(Geometry, KeyEvent);
}
