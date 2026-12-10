// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBHudPlayerRow.generated.h"

class ATBHUD;
class UButton;
class UTBTitleChoice;
class UTextBlock;

/** 参加者一覧の 1 行。見た目と配置は WBP（WBP_HudPlayerRow）が持つ。
    右側は、札（あなた・NPC）か「外す」ボタンのどちらかを出す。C++ は文字を入れて、どちらを出すかを切り替えるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudPlayerRow : public UUserWidget
{
	GENERATED_BODY()
public:
	enum class EKind : uint8
	{
		You,       // 札「あなた」
		NPC,       // 札「NPC」
		Removable, // 「外す」ボタン
		Plain,     // 右側は何も出さない
	};
	void Set(ATBHUD* InOwner, const FString& Name, EKind Kind, int32 PlayerId);
	UButton* GetRemoveButton() const;
	bool IsRemoveShown() const;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void RemoveClicked();
	UFUNCTION()
	void RemoveHovered();
	bool bLayoutReady = false;
	FName RemoveId;
	TWeakObjectPtr<ATBHUD> Owner;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> NameText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UWidget> TagLayer;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TagText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> RemoveButton;
};
