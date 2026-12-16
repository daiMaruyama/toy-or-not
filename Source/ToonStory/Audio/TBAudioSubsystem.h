// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Tickable.h"
#include "Audio/TBAudioSettings.h"
#include "TBAudioSubsystem.generated.h"

class UAudioComponent;
class USceneComponent;
struct FTBAudioSubsystemTestAccess;

/** Local audio only. GameInstance owns preferences; playback belongs to the current world. */
UCLASS()
class TOONSTORY_API UTBAudioSubsystem : public UGameInstanceSubsystem, public FTickableGameObject
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual bool IsTickable() const override { return bInitialized && !IsTemplate(); }
	virtual TStatId GetStatId() const override { RETURN_QUICK_DECLARE_CYCLE_STAT(UTBAudioSubsystem, STATGROUP_Tickables); }
	virtual UWorld* GetTickableGameObjectWorld() const override { return GetWorld(); }
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void PlaySoundEvent(ETBSoundEvent Event, FVector Location = FVector::ZeroVector, USceneComponent* AttachTo = nullptr);
	// 演出の進行に合わせて効果音を途中から再生する。開始位置は音源上の秒数。
	UAudioComponent* PlayTimedCue(ETBSoundEvent Event, float StartSeconds, float PlaybackRate = 1.f);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	UAudioComponent* StartLoop(ETBSoundEvent Event, USceneComponent* AttachTo);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void StopLoop(UAudioComponent* Audio);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void ReloadAudioSettings();
	// Survives map cleanup; used for room closure notices after returning to Title.
	void QueueTravelSound(ETBSoundEvent Event);
	uint32 GetSettingsRevision() const { return SettingsRevision; }
	enum class ELobbyCountSound : uint8 { None, Join, Leave };
	// ロビーの人数が変わったとき、鳴らす音を決める。ロビーに最初に入った1回は鳴らし、
	// そのワールドで最初に人数を数えてからSettleSeconds以内の増減は鳴らさない（基準の更新だけ）。
	static ELobbyCountSound LobbyCountSound(int32 Count, int32 LastCount, bool bFirstTick, double SecondsSinceFirstCount, float SettleSeconds);
	void TrackVoice(UAudioComponent* Audio, const FString& SpeakerKey = {});
	void UntrackVoice(UAudioComponent* Audio);
	void RefreshSpeakerVolume(const FString& SpeakerKey);
	// Local listener modifiers, keyed by source so stopping one device leaves the others active.
	void SetToyActionMask(AActor* Source, float Multiplier);
	void RemoveToyActionMask(AActor* Source);
	float GetToyActionMask() const;
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	ETBMusicState GetMusicState() const { return MusicState; }
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	float GetCategoryVolume(ETBAudioCategory Category) const;
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void SetMasterVolume(float Value);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void SetMusicVolume(float Value);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void SetEffectsVolume(float Value);
	UFUNCTION(BlueprintCallable, Category = "Toon Story|Audio")
	void SetVoiceVolume(float Value);
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	float GetMasterVolume() const { return MasterVolume; }
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	float GetMusicVolume() const { return MusicVolume; }
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	float GetEffectsVolume() const { return EffectsVolume; }
	UFUNCTION(BlueprintPure, Category = "Toon Story|Audio")
	float GetVoiceVolume() const { return VoiceVolume; }

private:
	friend struct FTBAudioSubsystemTestAccess;
	struct FPlayingSound
	{
		TWeakObjectPtr<UAudioComponent> Component;
		ETBAudioCategory Category = ETBAudioCategory::Effects;
		ETBSoundEvent Event = ETBSoundEvent::UIClick;
		float BaseVolume = 1.f;
		bool bLoop = false;
		bool bToyActionSound = false;
	};
	struct FVoicePlayback
	{
		TWeakObjectPtr<UAudioComponent> Component;
		float BaseVolume;
	};
	TMultiMap<FString, FVoicePlayback> ActiveVoices;
	float VoiceGain(const FString& SpeakerKey) const;
	TArray<FPlayingSound> PlayingSounds;
	TMap<TWeakObjectPtr<AActor>, float> ToyActionMasks;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UAudioComponent>> OwnedComponents;
	UPROPERTY(Transient)
	TMap<ETBMusicState, FTBAudioClip> MusicClips;
	UPROPERTY(Transient)
	TMap<ETBSoundEvent, FTBAudioClip> SoundClips;
	// Keep loaded soft references alive; load once per registration, never on every footstep.
	UPROPERTY(Transient)
	TArray<TObjectPtr<UObject>> LoadedAssets;
	TWeakObjectPtr<UWorld> PlaybackWorld;
	TWeakObjectPtr<UAudioComponent> MusicComponent;
	FDelegateHandle CleanupHandle;
	ETBMusicState MusicState = ETBMusicState::None;
	// MusicComponent が鳴らしている曲。移動のあとは MusicState が None に戻っても、こちらは前の曲のまま。
	ETBMusicState MusicTrack = ETBMusicState::None;
	float MasterVolume = 1.f, MusicVolume = 1.f, EffectsVolume = 1.f, VoiceVolume = 1.f;
	float MusicFadeSeconds = .5f;
	float LobbyCountSettleSeconds = 1.5f;
	// このワールドで最初に人数を数えた時刻。負なら数えていない。ワールドが変わったら消す。
	double LobbyCountedAt = -1;
	float HumanFootstepToyVolumeMultiplier = 1.75f;
	float HumanFootstepToyPitchMultiplier = .75f;
	uint32 SettingsRevision = 0;
	bool bInitialized = false, bSawPlaying = false, bResultCuePlayed = false;
	// このワールドで最初のロビーの人数（1以上）を処理するまでtrue。結果の曲を残すとMusicStateがResultsのままなので、MusicStateには頼らない。
	bool bFirstLobbyTick = true;
	TOptional<ETBSoundEvent> TravelSound;
	TWeakObjectPtr<UWorld> TravelFromWorld;
	int32 LastLobbyCount = -1, LastRemainingSecond = -1;
	double LastErrorTime = -1000;
	double ResultMusicAt = 0;
	void ChangeMusic(ETBMusicState Next);
	UAudioComponent* MusicToCarry() const;
	void StopOwnedAudio(UAudioComponent* KeepMusic = nullptr);
	void ReleaseVoiceTracking();
	void OnWorldCleanup(UWorld* World, bool bSessionEnded, bool bCleanupResources);
	void ApplyVolumes();
	void ApplyVoiceVolumes();
	void EnsurePlaybackWorld(UWorld* World);
	UAudioComponent* CreateAudio(const FTBAudioClip& Clip, ETBAudioCategory Category,
	                            ETBSoundEvent Event, FVector Location, USceneComponent* AttachTo, bool bLoop);
};
