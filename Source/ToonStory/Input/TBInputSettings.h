// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputModifiers.h"
#include "UObject/StrongObjectPtr.h"
#include "TBInputSettings.generated.h"

class UInputAction;
class UInputMappingContext;
class ULocalPlayer;

/** 移動・視点の入力が合流する前に、機器ごとの個人設定を反映する。 */
UCLASS()
class UTBDeviceModifier : public UInputModifier
{
	GENERATED_BODY()
public:
	static void Install(UInputMappingContext& Context);
private:
	UPROPERTY(Instanced)
	TObjectPtr<UInputModifierDeadZone> Zone;
	UPROPERTY()
	bool bLook = false;
	virtual FInputActionValue ModifyRaw_Implementation(const UEnhancedPlayerInput* Input, FInputActionValue Value, float Delta) override;
};

/** 入力の参照とパッドの初期設定。IMC は空なら何も付けない。 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Toon Story Input"))
class TOONSTORY_API UTBInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
#if WITH_EDITOR
	virtual void PostEditChangeProperty(FPropertyChangedEvent& Event) override;
#endif
	virtual FName GetCategoryName() const override
	{
		return TEXT("Game");
	}
	/** パッケージ版に含めるため、アセットはDirectoriesToAlwaysCookのフォルダに置く */
	// マウス感度0.07はIMC_CommonのScaleにだけ置く。iniのAxisConfigは1にしてある
	// （エンジンがAxisConfigをModifierとして自動で足すため、残すと二重に掛かる）。
	// スティックのDead Zone 0.25は、パッドにはAxisConfigが掛からないのでIMC側に置いている。
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "共通"))
	TSoftObjectPtr<UInputMappingContext> CommonContext;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "人間"))
	TSoftObjectPtr<UInputMappingContext> HumanContext;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "人形"))
	TSoftObjectPtr<UInputMappingContext> ToyContext;
	/** ロビーの間だけ付ける。準備完了と開始のキーがある */
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ロビー"))
	TSoftObjectPtr<UInputMappingContext> LobbyContext;
	/** リザルト中、負けて観戦している人だけに付ける。次のプレイヤーへのキーがある */
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "リザルト"))
	TSoftObjectPtr<UInputMappingContext> ResultsContext;
	/** キャラが結ぶInput Action。IMCのマッピングと同じアセットを指す */
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "視点"))
	TSoftObjectPtr<UInputAction> LookAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "移動"))
	TSoftObjectPtr<UInputAction> MoveAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ジャンプ"))
	TSoftObjectPtr<UInputAction> JumpAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "プッシュ・トゥ・トーク"))
	TSoftObjectPtr<UInputAction> PushToTalkAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "しゃがむ"))
	TSoftObjectPtr<UInputAction> CrouchAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ダッシュ"))
	TSoftObjectPtr<UInputAction> SprintAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "凝視"))
	TSoftObjectPtr<UInputAction> GazeAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "インタラクト"))
	TSoftObjectPtr<UInputAction> InteractAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "置く"))
	TSoftObjectPtr<UInputAction> DropAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "挑発"))
	TSoftObjectPtr<UInputAction> TauntAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "押す"))
	TSoftObjectPtr<UInputAction> PushAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "準備完了"))
	TSoftObjectPtr<UInputAction> ReadyAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "開始"))
	TSoftObjectPtr<UInputAction> StartAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "メニュー"))
	TSoftObjectPtr<UInputAction> MenuAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "次のプレイヤー"))
	TSoftObjectPtr<UInputAction> ResultNextAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ガイドの表示切り替え"))
	TSoftObjectPtr<UInputAction> GuideToggleAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "手ふり"))
	TSoftObjectPtr<UInputAction> EmoteWaveAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "よろこび"))
	TSoftObjectPtr<UInputAction> EmoteCheerAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ダンス"))
	TSoftObjectPtr<UInputAction> EmoteDanceAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "びっくり"))
	TSoftObjectPtr<UInputAction> EmoteSurpriseAction;
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "髪かくし"))
	TSoftObjectPtr<UInputAction> EmoteHairDisappearAction;

	/** IMC のボタンを実行時に補う。キーは Player Mappable 名。 */
	UPROPERTY(Config, EditAnywhere, Category = "ゲームパッド")
	TMap<FName, FKey> GamepadDefaults;

	UPROPERTY(Config, EditAnywhere, Category = "ゲームパッド", meta = (ClampMin = "0.1"))
	float EmoteHoldSeconds = 0.4f;

	const UInputMappingContext* ResolveContext(const TSoftObjectPtr<UInputMappingContext>& Soft) const;

	/** IMCの並び。共通、人間、人形、ロビー、リザルト。キー設定の見出しも同じ順 */
	TArray<const TSoftObjectPtr<UInputMappingContext>*> ContextSlots() const
	{
		return {&CommonContext, &HumanContext, &ToyContext, &LobbyContext, &ResultsContext};
	}

	/** 設定のIMCを読み込んで返す（未設定は除く） */
	TArray<const UInputMappingContext*> GetAllContexts() const;

	/** 設定のIMCをUserSettingsに登録する。登録したIMCは強参照で持たれ、IAもIMCから持たれる。何度呼んでも安全。 */
	static void RegisterContexts(const ULocalPlayer* LocalPlayer);
private:
	// 設定の既定オブジェクトはパッケージ版の GC 対象外。実行用 IMC だけを強参照で保持する。
	mutable TMap<FSoftObjectPath, TStrongObjectPtr<UInputMappingContext>> RuntimeContexts;
};
