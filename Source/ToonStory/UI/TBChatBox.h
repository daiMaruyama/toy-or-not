// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "TBChatBox.generated.h"

struct FTBChatLine;
class APlayerController;
class UButton;
class UEditableText;
class UGameInstance;
class USizeBox;
class UScrollBox;
class UTBChatLine;
class UTBChatLog;
class UTextBlock;
class UVerticalBox;

/** 左隅のチャット。閉じている間は新しい発言だけを出して薄れさせ、開くと履歴と入力欄を出す。
    見た目と配置は WBP_ChatBox が持つ。C++ は文字・入力・行の追加と、薄れる時間の管理だけを扱う。 */
UCLASS()
class TOONSTORY_API UTBChatBox : public UUserWidget
{
	GENERATED_BODY()
public:
	// WBP_ChatBox から作る。WBP が無いときは、エラーを記録して nullptr を返す。
	static UTBChatBox* Create(APlayerController* Owner);
	static UTBChatBox* Create(UGameInstance* Owner);

	bool IsOpen() const
	{
		return bOpen;
	}
	// 開くと入力欄にフォーカスを移す。閉じても書きかけの文は残す。
	void SetOpen(bool bInOpen);
	// 結果画面では真ん中の板を避けて下へ寄せる。
	void SetResultsLayout(bool bInResults);
	// 履歴との同期と、行ごとの透明度の更新。Nowを渡せるのはテストのため。
	void RefreshLines(const UTBChatLog& Log, double Now);

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;

private:
	UFUNCTION()
	void TextChanged(const FText& Text);
	UFUNCTION()
	void TextCommitted(const FText& Text, ETextCommit::Type Method);
	UFUNCTION()
	void SendClicked();
	UFUNCTION()
	void OpenClicked();
	void ApplyTexts();
	void UpdatePadHint();
	bool EditWithPad(const FKeyEvent& Event);
	FString PadChoice() const;
	int32 PadRow = 0;
	int32 PadColumn = 0;
	bool bPadHint = false;
	UPROPERTY(Transient)
	TObjectPtr<UTBChatLine> PadHint;
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (DisplayName = "定型文（日本語）"))
	TArray<FString> QuickJa = {TEXT("よろしく！"), TEXT("準備OK！"), TEXT("ちょっと待って"), TEXT("ありがとう！"), TEXT("もう一回！"), TEXT("お疲れさま！")};
	UPROPERTY(EditDefaultsOnly, Category = "Chat", meta = (DisplayName = "定型文（英語）"))
	TArray<FString> QuickEn = {TEXT("Hi!"), TEXT("Ready!"), TEXT("One moment"), TEXT("Thanks!"), TEXT("One more?"), TEXT("Good game!")};
	void Sync(const UTBChatLog& Log);
	void AddLine(const FTBChatLine& Line);
	void RequestScrollToEnd();
	void UpdatePanelLayout();
	// 一番下へ寄せる指示を、あと何フレーム出すか。
	int32 ScrollRetryFrames = 0;
	bool bOpen = false;
	bool bResults = false;
	bool bLayoutApplied = false;
	bool bLinesReady = false;
	uint32 BuiltRevision = MAX_uint32;
	uint32 BuiltLanguageRevision = MAX_uint32;
	// LineWidgetsと同じ並び。行の通し番号と、最後に入れた透明度（-1はまだ入れていない）。
	TArray<uint64> LineIds;
	TArray<float> LineOpacity;

	// 行の WBP（発言、お知らせ）。WBP_ChatBox のクラス既定値で指定する。
	UPROPERTY(EditDefaultsOnly, Category = "Chat")
	TSubclassOf<UTBChatLine> LineClass;
	UPROPERTY(EditDefaultsOnly, Category = "Chat")
	TSubclassOf<UTBChatLine> NoticeClass;
	// 板の高さと、画面の下からの余白。値は WBP_ChatBox のクラス既定値が持つ（C++ は状態に合わせて選ぶだけ）。
	UPROPERTY(EditDefaultsOnly, Category = "Chat Layout")
	float ClosedHeight = 0.f;
	UPROPERTY(EditDefaultsOnly, Category = "Chat Layout")
	float OpenHeight = 0.f;
	UPROPERTY(EditDefaultsOnly, Category = "Chat Layout")
	float LobbyBottomMargin = 0.f;
	UPROPERTY(EditDefaultsOnly, Category = "Chat Layout")
	float ResultsBottomMargin = 0.f;

	// 以下の BindWidget は WBP_ChatBox に置く部品。名前を合わせる。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<USizeBox> PanelSize;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<USizeBox> BottomMargin;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> Panel;
	// 履歴の板と入力の板。Face は背景の層で、結果画面で閉じているときは隠す。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> LogBack;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> LogFace;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> InputBack;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> InputFace;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> InputPlate;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UScrollBox> Scroll;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> LineBox;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UEditableText> Input;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UButton> SendChatButton;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> SendCaption;
	// 入り口。閉じているときに出る（結果画面では出さない）。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UButton> OpenChatButton;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> OpenCaption;
	// 履歴と同じ並び。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTBChatLine>> LineWidgets;
};
