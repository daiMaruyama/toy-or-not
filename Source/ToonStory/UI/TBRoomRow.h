// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBRoomRow.generated.h"

class UCheckBox;
class UTextBlock;

/** 部屋の一覧の 1 行。見た目と余白は WBP（WBP_RoomRow）が持ち、C++ は文字を入れて、選ばれた状態を出し入れするだけ。 */
UCLASS()
class TOONSTORY_API UTBRoomRow : public UUserWidget
{
	GENERATED_BODY()
public:
	void SetLabel(const FText& Text);
	// 押されたときの結びつけと、選ばれた状態の出し入れは、この CheckBox に対して行う。
	UCheckBox* GetCheckBox() const
	{
		return Check;
	}

private:
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UCheckBox> Check;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> Caption;
};
