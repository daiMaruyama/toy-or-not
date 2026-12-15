// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GenericPlatform/GenericWindow.h"
#include "InputCoreTypes.h"
#include "TBOptionsMenu.generated.h"

namespace TB
{
	struct FKeyPrompt;
}

class APlayerController;
class UButton;
class UScrollBox;
class UTBGameUserSettings;
class UTBKeyRow;
class UTBOptionLabel;
class UTBOptionRow;
class UTBPaperButton;
class UTextBlock;
class UVerticalBox;

/** オプション画面（音・画面・操作・言語）。タイトル・ロビー・試合中のメニューから、同じ画面を開く。
    値の範囲と初期値は UTBConfigData、プレイヤーが選んだ値は UTBGameUserSettings にある */
UCLASS()
class TOONSTORY_API UTBOptionsMenu : public UUserWidget
{
	GENERATED_BODY()
public:
	// 設定画面の WBP（WBP_OptionsMenu）から作る。WBP が無いときは、エラーを記録して nullptr を返す。
	// 画面には出さない（テストが使う）。普段は Open を使う。
	static UTBOptionsMenu* Create(APlayerController* Player);
	// 画面の手前に開く。閉じたら OnClosed を呼ぶ（開いた側がフォーカスを戻す）。
	static UTBOptionsMenu* Open(APlayerController* Player, TFunction<void()> OnClosed = nullptr);
	// 閉じるボタンと Esc。
	UFUNCTION()
	void Close();
	// 試合が終わったときなど、音を鳴らさずに閉じる。
	void Dismiss();

	// ページを作る側（TBOptionsPages）が使う。PageIndex は TBOptionsPage の値。
	UTBOptionRow* AddRow(int32 PageIndex, const FText& Label, bool bBar);
	void AddNote(int32 PageIndex, const FText& Text);
	// キー設定の見出しと行。行は割り当てを毎回引き直す。
	UTBOptionLabel* AddHeading(int32 PageIndex, const FText& Text);
	UTBKeyRow* AddKeyRow(int32 PageIndex, const FText& Label, FName MappingName);
	const TArray<TObjectPtr<UTBKeyRow>>& GetKeyRows() const
	{
		return KeyRows;
	}
	// 解像度と画面モードは、変えたあと確認がなければ元に戻す。
	void ChangeVideoMode(TFunctionRef<void(UTBGameUserSettings&)> Change);
	// タブの切り替え。行は引き直される。
	void ShowPage(int32 Index);

	// キーの付け替え。「変える」で待ちに入り、次のキー（マウスのボタンも）を受け取る。テストからも使う。
	bool UsesGamepadControls() const { return bGamepadControls; }
	int32 ControlDeviceIndex() const { return ControlsOverride.IsSet() ? (ControlsOverride.GetValue() ? 2 : 1) : 0; }
	void SelectGamepadControls(TOptional<bool> Gamepad);
	void BeginKeyCapture(FName MappingName);
	void ReceiveCapturedKey(const FKey& Key);
	void ConfirmKeySwap();
	// 行を既定のキーに戻す。かぶるときは入れ替えを聞く（確認の板はキー待ちと同じ）。
	void BeginKeyReset(FName MappingName);
	// キー割り当ての保存。nullptr 以外ならそれを呼ぶ（テストが本人の保存ファイルを書き換えないための差し替え）。
	static TFunction<void()> KeySaveOverride;
	bool IsCapturing() const
	{
		return KeyCapture != EKeyCapture::None;
	}
	bool IsAwaitingSwap() const
	{
		return KeyCapture == EKeyCapture::AskSwap;
	}
	FString GetKeyPromptText() const;
	FString GetKeyErrorText() const;
	// テストからキーイベントを流す。実際のキー入力と同じ経路を通る。
	FReply SendKeyDownForTest(const FKeyEvent& KeyEvent)
	{
		return NativeOnPreviewKeyDown(FGeometry(), KeyEvent);
	}
	FReply SendKeyUpForTest(const FKeyEvent& KeyEvent)
	{
		return NativeOnKeyUp(FGeometry(), KeyEvent);
	}
	int32 GetPage() const
	{
		return Page;
	}
	// 待ちや確認の間、後ろのページ・タブ・リセット・閉じるは押せない。
	bool IsBackgroundEnabled() const;

protected:
	virtual void NativeOnInitialized() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& Geometry, const FKeyEvent& KeyEvent) override;
	virtual FReply NativeOnPreviewMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& MouseEvent) override;
	virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

private:
	enum class EKeyCapture : uint8
	{
		None,
		Waiting,  // 次のキーを待っている
		AskSwap,  // かぶった相手と入れ替えるかを聞いている
		Notice,   // 事情をお知らせしている
	};
	// WBP の部品をつかみ、文字と操作を結び、ページに行を足す。行の WBP が 1 つでも無いと、エラーを記録して false を返す。
	bool Build(UTBGameUserSettings& Settings);
	// Build が最後まで通ったか。通らなかった設定画面は Create が返さない。
	bool bBuilt = false;
	void RefreshLocalizedText();
	void RefreshRows();
	void RefreshSpeakerRows();
	float SpeakerRefreshElapsed = 0.f;
	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<UTBOptionRow>> SpeakerRows;
	UPROPERTY(Transient)
	TObjectPtr<UTBOptionLabel> SpeakerHeading;
	void ApplyKeyPrompt(const TB::FKeyPrompt& Prompt, const FKey& Key);
	void CancelKeyCapture(bool bBack = true);
	// お知らせを閉じて、キーを待つ状態に戻る。
	void ReturnToWaiting();
	void SaveKeys() const;
	void SetBackgroundEnabled(bool bEnabled);
	void SetKeyOverlay(EKeyCapture State, const FString& Text, const FString& Error = FString());
	UFUNCTION()
	void SwapKey();
	UFUNCTION()
	void CancelKey();
	void PlayClick(bool bBack = false) const;
	bool IsConfirming() const;
	// 変える前の解像度と画面モードに戻す。
	void RestoreVideoMode(UTBGameUserSettings& Settings) const;
	UFUNCTION()
	void ShowAudio();
	UFUNCTION()
	void ShowDisplay();
	UFUNCTION()
	void ShowControls();
	UFUNCTION()
	void ShowLanguage();
	UFUNCTION()
	void SelectJapanese();
	UFUNCTION()
	void SelectEnglish();
	void SelectLanguage(const TCHAR* Code);
	UFUNCTION()
	void ResetPage();
	UFUNCTION()
	void KeepVideoMode();
	UFUNCTION()
	void RevertVideoMode();
	TFunction<void()> Closed;
	FDelegateHandle LanguageChangedHandle;
	int32 Page = 0;
	double ConfirmUntil = 0;
	EKeyCapture KeyCapture = EKeyCapture::None;
	// 編集する機器はこの画面だけで固定できる。操作ガイドは引き続き入力に追従する。
	TOptional<bool> ControlsOverride;
	bool bGamepadControls = false;
	bool bPadAttached = false;
	FString CaptureHint() const;
	FName CaptureRow;
	FKey PendingKey;
	// 状態を変えたキー。そのキーを押したままのリピートと、離したときのKeyUpは、ここで止める。
	FKey HeldTriggerKey;
	// 「戻す」の確認中。お知らせを閉じたら待ちには戻らず、そのまま終える。
	bool bResetting = false;
	// ウィンドウの大きさが変わると、エンジンはそれを「確認済み」にしてしまう。戻す先は自分で覚えておく。
	FIntPoint PreviousResolution = FIntPoint::ZeroValue;
	EWindowMode::Type PreviousWindowMode = EWindowMode::Windowed;
	// 以下の BindWidget は WBP_OptionsMenu に置く部品。名前を合わせる。見た目と配置は WBP が持つ。
	// タブ・リセット・閉じる・言語・確認・キー付け替えのボタン（WBP_PaperButton 系）。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsTab0;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsTab1;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsTab2;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsTab3;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsReset;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> SettingsClose;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> LanguageJapanese;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> LanguageEnglish;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> ConfirmKeep;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> ConfirmRevert;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> KeySwap;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> KeyCancel;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTBPaperButton> KeyClose;
	// 行を入れる箱と、それを包むスクロール（操作ページはキーの行が多い）。ページの順は TBOptionsPage。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> PageAudio;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> PageDisplay;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> PageControls;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UVerticalBox> PageLanguage;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UScrollBox> ScrollAudio;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UScrollBox> ScrollDisplay;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UScrollBox> ScrollControls;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UScrollBox> ScrollLanguage;
	// 文字を入れる見出しと本文。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> TitleLabel;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> PageHeading;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> LanguageHeading;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> ConfirmHeading;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> ConfirmText;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> KeyHeading;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> KeyPromptText;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UTextBlock> KeyErrorText;
	// 確認の板、キー付け替えの板。
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> ConfirmOverlay;
	UPROPERTY(Transient, meta = (BindWidget)) TObjectPtr<UWidget> KeyOverlay;

	// 上の部品から取り出した、操作に使う配列とボタン。
	UPROPERTY(Transient)
	TArray<TObjectPtr<UVerticalBox>> Pages;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UWidget>> PageRoots;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UButton>> Tabs;
	UPROPERTY(Transient)
	TObjectPtr<UButton> JapaneseButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> EnglishButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> KeepButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> ResetButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> CloseButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> KeySwapButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> KeyCancelButton;
	UPROPERTY(Transient)
	TObjectPtr<UButton> KeyCloseButton;
	UPROPERTY(Transient)
	TObjectPtr<UScrollBox> ControlsScroll;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTBKeyRow>> KeyRows;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UTBOptionRow>> Rows;
	// 行・見出し・注記の WBP。Build の最初で読み込む。
	UPROPERTY(Transient)
	TSubclassOf<UTBOptionRow> SliderRowClass;
	UPROPERTY(Transient)
	TSubclassOf<UTBOptionRow> ChoiceRowClass;
	UPROPERTY(Transient)
	TSubclassOf<UTBKeyRow> KeyRowClass;
	UPROPERTY(Transient)
	TSubclassOf<UTBOptionLabel> HeadingClass;
	UPROPERTY(Transient)
	TSubclassOf<UTBOptionLabel> NoteClass;
};
