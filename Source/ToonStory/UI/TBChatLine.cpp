// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBChatLine.h"
#include "Components/RichTextBlock.h"
#include "Components/TextBlock.h"
#include "ToonStory.h"
#include "UI/TBUIText.h"

namespace
{
	// RichText が書式の始まりと読む記号を、読み込みで元に戻る形に置き換える。& は最初に置き換える。
	FString EscapeChatMarkup(const FString& Text)
	{
		return Text.Replace(TEXT("&"), TEXT("&amp;"))
		    .Replace(TEXT("<"), TEXT("&lt;"))
		    .Replace(TEXT(">"), TEXT("&gt;"))
		    .Replace(TEXT("\""), TEXT("&quot;"));
	}
}

FString UTBChatLine::LineMarkup(const FString& Name, const FString& Message)
{
	const FString Body = EscapeChatMarkup(Message);
	if (Name.IsEmpty()) return Body;
	const FString Separator = EscapeChatMarkup(TBText::String(TEXT("Root.Chat.NameSeparator")));
	return FString::Printf(TEXT("<Name>%s</>%s%s"), *EscapeChatMarkup(Name), *Separator, *Body);
}

void UTBChatLine::SetLine(const FString& Name, const FString& Message)
{
	if (LineText)
	{
		LineText->SetText(FText::FromString(LineMarkup(Name, Message)));
	}
	else if (MessageText)
	{
		MessageText->SetText(FText::FromString(Message));
	}
	else
	{
		UE_LOG(LogToonStory, Error, TEXT("%s に LineText も MessageText も無いので、チャットの行を出せない"), *GetClass()->GetName());
	}
}
