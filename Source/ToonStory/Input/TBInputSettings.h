// Copyright (c) 2026 Mamodou. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "TBInputSettings.generated.h"

class UInputAction;
class UInputMappingContext;
class ULocalPlayer;

/** 入力の参照だけを持つ。IMCは空なら何も付けない */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "Toon Story Input"))
class TOONSTORY_API UTBInputSettings : public UDeveloperSettings
{
	GENERATED_BODY()
public:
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
	/** 操作ガイドを全部広げる（押している間）。アセット（IA_GuideExpand）はこれから作る。未設定の間は H キーを直接見る。 */
	UPROPERTY(Config, EditAnywhere, Category = "入力", meta = (DisplayName = "ガイドを広げる"))
	TSoftObjectPtr<UInputAction> GuideExpandAction;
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

	/** IMCの並び。共通、人間、人形、ロビー、リザルト。キー設定の見出しも同じ順 */
	TArray<const TSoftObjectPtr<UInputMappingContext>*> ContextSlots() const
	{
		return {&CommonContext, &HumanContext, &ToyContext, &LobbyContext, &ResultsContext};
	}

	/** 設定のIMCを読み込んで返す（未設定は除く） */
	TArray<const UInputMappingContext*> GetAllContexts() const;

	/** 設定のIMCをUserSettingsに登録する。登録したIMCは強参照で持たれ、IAもIMCから持たれる。何度呼んでも安全。 */
	static void RegisterContexts(const ULocalPlayer* LocalPlayer);
};
