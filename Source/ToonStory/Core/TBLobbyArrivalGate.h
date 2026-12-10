// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "TBLobbyArrivalGate.generated.h"

/** 部屋に入った直後の重い処理（ほかの人の見た目を付ける、マイクを起動する）を始めてよいか。幕が閉じきるまでロード画面が止めておく。 */
UCLASS()
class TOONSTORY_API UTBLobbyArrivalGate : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	bool IsHeld() const { return bHeld; }
	void Hold() { bHeld = true; }
	void Release()
	{
		if (!bHeld) return;
		bHeld = false;
		// 一度きりの合図なので、一覧を手元に写して空にしてから呼ぶ。
		// 呼ばれた側が呼ばれている最中に自分を外すと、その処理の中身が消えて落ちるため。
		const FSimpleMulticastDelegate Listeners = OnReleased;
		OnReleased.Clear();
		Listeners.Broadcast();
	}
	/** Release で一度だけ呼ばれ、そのあと空になる。受け取った側で外さなくてよい。 */
	FSimpleMulticastDelegate OnReleased;

private:
	bool bHeld = false;
};
