// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"

class APlayerController;

namespace TB
{
	enum class ERemapResult : uint8
	{
		OK,
		Conflict,  // 同じ範囲の別の行が、すでにそのキーを使っている（または、変えたあとにかぶりが残る）
		Unusable,  // 割り当てに使えないキー
		NoPartner, // 入れ替えようとしたが、かぶる相手がいない
		Error,     // UserSettingsが無い、行がIMCにちょうど1つ入っていない、キーボードの枠が無い、書き込みの失敗
	};

	struct FRemapResult
	{
		ERemapResult Result = ERemapResult::OK;
		TArray<FName> Conflicting; // Conflictのとき、かぶった相手のMappable名を全部
		FName SwappedWith;         // SwapRemapがOKのとき、入れ替えた相手
	};

	/** 指定機器のボタンのうち、予約済みの操作や軸を除く。 */
	TOONSTORY_API bool IsUsableKey(const FKey& Key, bool bGamepad = false);
	/** 同時に有効になるコンテキストで同じボタンが使われていないか調べる。 */
	TOONSTORY_API FRemapResult CheckRemap(const APlayerController* PC, FName MappingName, const FKey& NewKey, bool bGamepad = false);
	/** 割り当て変更・入れ替え・初期化は選択した機器の枠に適用し、保存は呼び出し元で行う。 */
	TOONSTORY_API FRemapResult Remap(const APlayerController* PC, FName MappingName, const FKey& NewKey, bool bGamepad = false);
	TOONSTORY_API FRemapResult SwapRemap(const APlayerController* PC, FName MappingName, const FKey& NewKey, bool bGamepad = false);
	TOONSTORY_API FRemapResult ResetToDefault(const APlayerController* PC, FName MappingName, bool bGamepad = false);
	TOONSTORY_API FRemapResult ResetAll(const APlayerController* PC, bool bGamepad = false);
}
