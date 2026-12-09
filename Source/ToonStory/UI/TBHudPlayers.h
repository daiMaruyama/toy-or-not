// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UI/TBHudPlayerRow.h"
#include "TBHudPlayers.generated.h"

class ATBHUD;
class APlayerController;
class UButton;
class UTBTitleChoice;
class UTextBlock;
class UVerticalBox;

struct FTBHudPlayerEntry
{
	FString Name;
	UTBHudPlayerRow::EKind Kind = UTBHudPlayerRow::EKind::Plain;
	int32 PlayerId = 0;
	bool operator==(const FTBHudPlayerEntry& Other) const
	{
		return Name == Other.Name && Kind == Other.Kind && PlayerId == Other.PlayerId;
	}
};

/** HUD の参加者一覧。見た目と配置は WBP（WBP_HudPlayers）が持つ。枠の高さは、行の数に合わせて WBP の並びが伸びる。
    C++ は、行を作って文字を入れ、戻るボタンの押下とカーソルを HUD に伝えるだけ。 */
UCLASS()
class TOONSTORY_API UTBHudPlayers : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_HudPlayers から作る。WBP が読めないときは、エラーを記録して nullptr を返す。
	static UTBHudPlayers* Create(APlayerController* Owner);
	// 一覧を出す。毎フレーム呼ばれるので、参加者が変わったときだけ行を作り直す。
	void Show(ATBHUD* InOwner, const TArray<FTBHudPlayerEntry>& Entries);
	void Hide();
	UButton* GetBackButton() const;
	int32 GetRowCount() const;
	UTBHudPlayerRow* GetRow(int32 Index) const;

protected:
	virtual void NativeOnInitialized() override;

private:
	UFUNCTION()
	void BackClicked();
	UFUNCTION()
	void BackHovered();
	bool bLayoutReady = false;
	TWeakObjectPtr<ATBHUD> Owner;
	TArray<FTBHudPlayerEntry> ShownEntries;
	UPROPERTY(Transient)
	TSubclassOf<UTBHudPlayerRow> RowClass;

	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UVerticalBox> RowList;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTextBlock> TitleText;
	UPROPERTY(Transient, meta = (BindWidget))
	TObjectPtr<UTBTitleChoice> BackButton;
};
