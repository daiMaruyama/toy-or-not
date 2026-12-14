// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;

/** IMCのPlayer Mappable Key Settingsの名前。文字列を散らさず、ここから使う。 */
namespace TB::Keys
{
	inline const FName MoveForward(TEXT("Common_Move_Forward"));
	inline const FName MoveBack(TEXT("Common_Move_Back"));
	inline const FName MoveLeft(TEXT("Common_Move_Left"));
	inline const FName MoveRight(TEXT("Common_Move_Right"));
	inline const FName Jump(TEXT("Common_Jump"));
	inline const FName PushToTalk(TEXT("Common_PushToTalk"));
	inline const FName EmoteWave(TEXT("Common_EmoteWave"));
	inline const FName EmoteCheer(TEXT("Common_EmoteCheer"));
	inline const FName EmoteDance(TEXT("Common_EmoteDance"));
	inline const FName EmoteSurprise(TEXT("Common_EmoteSurprise"));
	inline const FName EmoteHairDisappear(TEXT("Common_EmoteHairDisappear"));
	inline const FName GuideToggle(TEXT("Common_GuideToggle"));
	inline const FName HumanCrouch(TEXT("Human_Crouch"));
	inline const FName HumanInteract(TEXT("Human_Interact"));
	inline const FName HumanDrop(TEXT("Human_Drop"));
	inline const FName HumanGaze(TEXT("Human_Gaze"));
	inline const FName ToyFall(TEXT("Toy_Fall"));
	inline const FName ToySprint(TEXT("Toy_Sprint"));
	inline const FName ToyInteract(TEXT("Toy_Interact"));
inline const FName ToyPush(TEXT("Toy_Push"));
	inline const FName ToyTaunt(TEXT("Toy_Taunt"));
	inline const FName LobbyReady(TEXT("Lobby_Ready"));
	inline const FName LobbyStart(TEXT("Lobby_Start"));
	inline const FName ResultsNext(TEXT("Results_Next"));

	/** 上の名前の全部 */
	TOONSTORY_API const TArray<FName>& All();
}

/**
 * サーバーが送る通知。キー名は{Mappable名}の印で入れ、受け取ったクライアントがExpandKeyTokensで自分の割り当てに置き換える。
 * 印はPrintf系でだけ使う（FString::FormatやFText::Formatは{}を引数として先に読む）。
 */
namespace TB::Notices
{
	inline constexpr const TCHAR* ReadyRequired = TEXT("Every player must press {Lobby_Ready} to be ready.");
	inline constexpr const TCHAR* WrongToy = TEXT("このおもちゃは違うみたい。");

	/** 上の全部 */
	inline TArray<const TCHAR*> All()
	{
		return {ReadyRequired, WrongToy};
	}
}

namespace TB
{
	/** キー設定の表の1行。表示名は画面に出す日本語。 */
	struct FKeyRowInfo
	{
		FName Name;
		FString Label;
	};

	/** キー設定の見出しと、その下の行。 */
	struct FKeySection
	{
		FString Heading;
		TArray<FKeyRowInfo> Rows;
	};

	/** 画面の並び。共通、にんげん、おもちゃ、ロビー、リザルト。TB::Keys::Allの各名がちょうど1回ずつ出る。 */
	TOONSTORY_API const TArray<FKeySection>& KeySections();

	/** }の手前で一番近い{から始まる名前を、そのクライアントのキー名に置き換える。TB::Keys::Allにない名前は残してWarningを出す。 */
	TOONSTORY_API FString ExpandKeyTokens(const APlayerController* PC, const FString& Text);
	/** 画面用の短いキー名。Invalidは「未割り当て」。 */
	TOONSTORY_API FString FormatKey(const FKey& Key);
	/** 機器ごとの割り当て。付け替えで、同じスロットと機器IDをMapPlayerKeyに渡す。 */
	struct FKeyboardKey
	{
		FKey Key;
		FKey DefaultKey;
		int32 Slot = 0; // EPlayerMappableKeySlotの値
		FName DeviceId;
	};
	/** Steam 版で仮想 Xbox パッドの元のボタン表記を取得する。 */
	void EnableSteamLabels(bool bEnable);
	/** 接続直後はパッド、以降は実際に使った機器でガイドを切り替える。 */
	TOONSTORY_API bool GamepadConnected();
	TOONSTORY_API bool UsingGamepad();
	TOONSTORY_API void NoteInputDevice(bool bPad, FInputDeviceId Device);
	/** 既定のキーで機器を判別し、有効な最初の枠を取得する。 */
	TOONSTORY_API bool FindDeviceKey(const APlayerController* PC, FName MappingName, FKeyboardKey& Out, bool bGamepad);
	TOONSTORY_API bool FindKeyboardKey(const APlayerController* PC, FName MappingName, FKeyboardKey& Out);
	/** 最後に使った機器のキー名。引けないときはIMCの既定のキーを返し、どこにも無いときだけ「?」。 */
	TOONSTORY_API FString KeyLabel(const APlayerController* PC, FName MappingName);
	/** 移動の4つをまとめた表示。4つとも1文字ならWASDのようにつなげ、そうでなければ/で区切る。全部引けなければ「?」。 */
	TOONSTORY_API FString MoveKeysLabel(const APlayerController* PC);
}
