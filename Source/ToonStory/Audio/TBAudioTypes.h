#pragma once
#include "CoreMinimal.h"
#include "TBAudioTypes.generated.h"

UENUM(BlueprintType)
enum class ETBMusicState : uint8
{
	None, Title, Lobby, Match, Results, Story
};

UENUM(BlueprintType)
enum class ETBSoundEvent : uint8
{
	UIClick, Ready, MatchStart, Victory, Defeat, Pickup, Capture, Store,
	RescueComplete, Frozen, Thawed, Footstep, Jump, Land, RescueLoop, StoreLoop,
	// Append new events to preserve existing serialized enum values.
	HumanFootstep, UIHover, UIBack, UIError, UIChange, Unready, LobbyJoin, LobbyLeave,
	TeamNotice, CaptureHard, CarryLift, CarryDrop, HumanLand, StoreCancel, RescueCancel,
	TVButton, TVChannel, TVPowerOn, TVPowerOff, TVGlitch, TimeTick, JingleAlternate,
	BatteryLast, BoxedTransition, CollectLoop, TVStatic, ToyTaunt, ChatMessage,
	ToyPush, PropDropLight, PropDropMedium, PropDropHeavy, GlassDropLight, GlassDropMedium, GlassDropHeavy,
	GazeAlert, LidBump, TidyRoom, EntrancePeek, EntranceDoor, BookShutter
};

UENUM(BlueprintType)
enum class ETBAudioCategory : uint8
{
	Music, Effects, Voice
};
