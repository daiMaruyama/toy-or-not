// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Audio/TBMicLevel.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "OnlineSubsystemUtils.h"
#include "VoiceInterfaceImpl.h"

namespace
{
	// 音量を返す音声エンジンはIOnlineVoiceから届かないので、派生クラス経由で取り出す。
	struct FVoiceEngineAccess : FOnlineVoiceImpl
	{
		static IVoiceEngine* Get(FOnlineVoiceImpl& Voice) { return (Voice.*&FVoiceEngineAccess::VoiceEngine).Get(); }
	};
}

TOptional<float> TB::LocalMicLevel(const APlayerController& Controller)
{
	const ULocalPlayer* Player = Controller.GetLocalPlayer();
	IOnlineSubsystem* Online = Player ? Online::GetSubsystem(Controller.GetWorld()) : nullptr;
	// 下のキャストが正しいのは、FOnlineVoiceImplを使うNullとSteamだけ。
	if (!Online || (Online->GetSubsystemName() != FName(TEXT("NULL")) && Online->GetSubsystemName() != FName(TEXT("STEAM")))) return {};
	const IOnlineVoicePtr Voice = Online->GetVoiceInterface();
	IVoiceEngine* Engine = Voice ? FVoiceEngineAccess::Get(static_cast<FOnlineVoiceImpl&>(*Voice)) : nullptr;
	if (!Engine) return {};
	// エンジンはWindows以外では-1（未対応）を返す。
	const float Amplitude = Engine->GetMicrophoneAmplitude(Player->GetControllerId());
	if (Amplitude < 0.f) return {};
	return FMath::Min(Amplitude, 1.f);
}

float TB::VoiceSendThreshold()
{
	static const IConsoleVariable* Silence = IConsoleManager::Get().FindConsoleVariable(TEXT("voice.SilenceDetectionThreshold"));
	static const IConsoleVariable* Gate = IConsoleManager::Get().FindConsoleVariable(TEXT("voice.MicNoiseGateThreshold"));
	return FMath::Max(Silence ? Silence->GetFloat() : 0.f, Gate ? Gate->GetFloat() : 0.f);
}
