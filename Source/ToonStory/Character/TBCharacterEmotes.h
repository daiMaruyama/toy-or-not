// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class ATBCharacter;
class UPrimitiveComponent;
enum class ETBEmoteKind : uint8;
struct FTBEmoteSample;

// エモートの開始条件、キャンセル、同期された再生時刻と見た目を管理する。
class FTBCharacterEmotes
{
public:
	explicit FTBCharacterEmotes(ATBCharacter& InOwner) : Owner(InOwner) {}

	static double EmoteDuration(ETBEmoteKind Kind);
	bool SupportsEmotes() const;
	bool EmoteGameplayEligible() const;
	bool EmoteEligible() const;
	bool CanRequestEmote() const;
	bool SupportsEmoteKind(ETBEmoteKind Kind) const;
	bool TryEmote(ETBEmoteKind Kind);
	void CancelEmote(bool bInterrupted = true);
	void UpdateEmote();
	void OnRep_Emote();
	bool GetEmoteSample(FTBEmoteSample& Out) const;
	void RestoreEmoteHair();
	void UpdateHairEmote();

private:
	int32 EmoteVisualIndex() const;
	ATBCharacter& Owner;
	uint32 ObservedEmoteRevision = 0;
	mutable uint32 BlockedEmoteRevision = 0;
	mutable uint32 PresentedEmoteRevision = 0;
	bool bEmoteRejected = false;
	uint64 LastEmoteCancelFrame = MAX_uint64;
	struct FEmoteHairState
	{
		bool bHiddenInGame;
		bool bCastHiddenShadow;
	};
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FEmoteHairState> EmoteHairVisibility;
	friend class FTBEmoteTest;
};
