// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "NativeGameplayTags.h"
#include "TBGuideRow.generated.h"

class APlayerController;

/** 操作ガイドの「濃くする条件」に使う状態の札。エディタの表では TB.Guide.State 以下から選べる。 */
namespace TB::Guide::Tags
{
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Carrying);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CanInteract);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(BoxHasToy);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Host);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(PushToTalk);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CanSwitchView);
	TOONSTORY_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(CarryingItem);
}

UENUM(BlueprintType)
enum class ETBGuideGroup : uint8
{
	// 操作の一覧の行
	Main,
	// エモートの札の中身
	Emote
};

/** 今の場面。ガイドを出さない場面（観戦など）は None。 */
UENUM(BlueprintType)
enum class ETBGuideScene : uint8
{
	None,
	Lobby,
	Human,
	Toy,
	Box,
	Results
};

/** 表の Action と Text を、エディタで一覧から選ぶための候補。 */
UCLASS()
class TOONSTORY_API UTBGuideOptions : public UObject
{
	GENERATED_BODY()
public:
	/** None（固定キーか、キー無し）と TB::Keys の操作 */
	UFUNCTION()
	static TArray<FName> GetActions();
	/** ja.csv にある文言のキー */
	UFUNCTION()
	static TArray<FName> GetTexts();
};

/**
 * 操作ガイドの表（/Game/UI/Guide/DT_HudGuide）の1行。表はエディタで直接編集し、1行足せばガイドに出る。
 * Action と Text は一覧から選ぶ。新しい文言は先に ja.csv と en.csv へ足す。
 * 間違いは、保存したときの検証とテスト（ToonStory.UI.Guide.Table）が行の名前つきで知らせる。
 */
USTRUCT(BlueprintType)
struct TOONSTORY_API FTBGuideRow : public FTableRowBase
{
	GENERATED_BODY()

	/** 操作（例 Human_Interact）。キー名は今の割り当てから出す。None なら下の固定キー。移動は Common_Move_Forward を選ぶと WASD のように4つをまとめて出す。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "/Script/ToonStory.TBGuideOptions.GetActions"))
	FName Action;
	/** Action が空のときだけ使う、割り当てを変えられないキー（例 Esc）。これも空なら札を出さず文言だけ。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	FString FixedKey;
	/** ja.csv / en.csv のキー（例 Keys.Action.Human_Gaze）。言語を切り替えると、その場で変わる。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (GetOptions = "/Script/ToonStory.TBGuideOptions.GetTexts"))
	FName Text;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	ETBGuideGroup Group = ETBGuideGroup::Main;

	/** 出す場面。複数に印を付けてよい。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bLobby = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bHuman = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bToy = false;
	/** 箱の中（箱に入れられたおもちゃ） */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bBox = false;
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bResults = false;

	/** 濃くする条件。この札があるときだけ濃く、無いときは薄く出す。空ならいつも濃い。条件は1つだけ（かつ・またはは無い）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, meta = (Categories = "TB.Guide.State"))
	FGameplayTag Condition;
	/** 条件の札が無いとき、薄くせずに出さない。条件が空なら無視。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bHideUnlessCondition = false;
	/** 長押しの操作。「長押し」の小さな文字を添える。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	bool bHold = false;
	/** 小さい順に上から並べる */
	UPROPERTY(EditAnywhere, BlueprintReadWrite)
	int32 Order = 0;

	bool AppliesTo(ETBGuideScene Scene) const;
};

/** 画面に出す1行。キーと文言は今の割り当てと言語で解決済み。 */
struct TOONSTORY_API FTBGuideLine
{
	// 空なら札を出さない。
	FString Key;
	FString Text;
	bool bHold = false;
	bool bDim = false;
	FName Action;

	bool operator==(const FTBGuideLine& Other) const
	{
		return Key == Other.Key && Text == Other.Text && bHold == Other.bHold && bDim == Other.bDim;
	}
};

/** ガイドの WBP に渡す、今の場面と状態。 */
struct TOONSTORY_API FTBGuideContext
{
	ETBGuideScene Scene = ETBGuideScene::None;
	// おもちゃの自由時間には、ロビーと同じエモートの行を使う。
	bool bToyCelebration = false;
	// 今の状態の札。行の「濃くする条件」はここにあるかどうかで決まる。
	FGameplayTagContainer States;
	// ガイドを消している（切り替えのキーの札だけ出す）。
	bool bHidden = false;
	// 声を送っている最中（ATBController の送信の結果）。
	bool bTalking = false;
	// オープンマイク（V を押さなくても常に送る）。
	bool bOpenMic = false;
	bool bMicMuted = false;
	// 自分のマイクの音量（0〜1）。取れないときは未設定。
	TOptional<float> VoiceLevel;
};

struct TOONSTORY_API FTBGuideView
{
	TArray<FTBGuideLine> Lines;
	TArray<FTBGuideLine> Emotes;
	bool bGamepad = false;
	bool bHidden = false;
	// 消す・出すを切り替えるキー。今の割り当てから出す。
	FString ToggleKey;
	// 声の行に出す、話すキー。今の割り当てから出す。
	FString TalkKey;
	bool bTalking = false;
	bool bOpenMic = false;
	bool bMicMuted = false;
	TOptional<float> VoiceLevel;

	// 音量は毎フレーム変わるので比べない（行の入れ直しは要らない）。
	bool operator==(const FTBGuideView& Other) const
	{
		return Lines == Other.Lines && Emotes == Other.Emotes && bHidden == Other.bHidden && ToggleKey == Other.ToggleKey && TalkKey == Other.TalkKey &&
		       bGamepad == Other.bGamepad && bTalking == Other.bTalking && bOpenMic == Other.bOpenMic && bMicMuted == Other.bMicMuted;
	}
};

namespace TB::Guide
{
	/** 表から、今の場面・状態の行を選んで並べる。PC が null でもよい（キーは IMC の既定、文言は今の言語）。 */
	TOONSTORY_API FTBGuideView Build(const UDataTable* Table, const APlayerController* PC, const FTBGuideContext& Context);
	/** 表の間違いを「行の名前: 内容」で返す。問題が無ければ空。 */
	TOONSTORY_API TArray<FString> Validate(const UDataTable& Table);
}
