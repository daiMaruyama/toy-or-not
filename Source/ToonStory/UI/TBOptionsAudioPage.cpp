// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Core/TBGameUserSettings.h"
#include "Audio/TBAudioSubsystem.h"
#include "Input/TBKeyLabels.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/PlayerController.h"
#include "TBOptionRow.h"
#include "TBOptionLabel.h"
#include "TBOptionsMenu.h"
#include "TBOptionsPages.h"

// 足音は効果音に含める（足音だけを上げると索敵が有利になるため）。
void TBOptionsPages::BuildAudio(UTBOptionsMenu& Menu, UTBGameUserSettings& Settings)
{
	auto* S = &Settings;
	auto* M = &Menu;
	const TCHAR* VolumeNames[] = {TEXT("Options.MasterVolume"), TEXT("Options.MusicVolume"), TEXT("Options.EffectsVolume"), TEXT("Options.VoiceVolume")};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(VolumeNames); ++Index)
	{
		const auto Kind = ETBVolume(Index);
		auto* Row = Menu.AddRow(TBOptionsPage::Audio, TBText::Get(VolumeNames[Index]), true);
		Row->Value = [S, Kind] { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S->GetVolume(Kind) * 100)); };
		Row->Fill = [S, Kind] { return S->GetVolume(Kind); };
		// 動かしている途中も音量を変えて聞かせる。保存は手を離したときだけ。
		const float VolumeStep = TB::ConfigData().Audio.Step;
		BindSlider(*Row, 0.f, 1.f, VolumeStep,
		           [S, Kind, VolumeStep](float Volume) { S->SetVolume(Kind, TBSettings::Snap(Volume, 0.f, VolumeStep)); },
		           [M, S] { S->PreviewVolumes(M->GetOwningPlayer() ? M->GetOwningPlayer()->GetGameInstance() : nullptr); },
		           [M, S] { S->CommitVolumes(M->GetOwningPlayer() ? M->GetOwningPlayer()->GetGameInstance() : nullptr); });
	}

	auto* Mode = Menu.AddRow(TBOptionsPage::Audio, TBText::Get(TEXT("Options.MicMode")), false);
	auto TalkLabel = [M] { return TB::ExpandKeyTokens(M->GetOwningPlayer(), TBText::String(TEXT("Options.HoldToTalk"))); };
	Mode->Choices = [TalkLabel] { return TArray<FString>{TBText::String(TEXT("Options.OpenMic")), TalkLabel()}; };
	Mode->Value = [S, TalkLabel] { return S->UsesPushToTalk() ? TalkLabel() : TBText::String(TEXT("Options.OpenMic")); };
	Mode->Select = [S](int32 Index) { S->SetPushToTalk(Index == 1); S->SaveSettings(); };

	auto* Mute = Menu.AddRow(TBOptionsPage::Audio, TBText::Get(TEXT("Options.MuteMic")), false);
	Mute->Choices = ToggleChoices;
	Mute->Value = [S] { return OnOff(S->IsMicMuted()); };
	Mute->Select = [S](int32 Index) { S->SetMicMuted(Index == 1); S->SaveSettings(); };
}

void UTBOptionsMenu::RefreshSpeakerRows()
{
	auto* PC = GetOwningPlayer();
	auto* S = UTBGameUserSettings::Get();
	const auto* State = GetWorld() ? GetWorld()->GetGameState() : nullptr;
	TConstArrayView<TObjectPtr<APlayerState>> Players;
	if (PC && State && S) Players = State->PlayerArray;
	TSet<FString> Present;
	for (const APlayerState* Player : Players)
	{
		if (!Player || Player == PC->PlayerState || Player->IsABot() || Player->IsOnlyASpectator()) continue;
		const FString Id = S->VoicePlayerKey(Player);
		if (Id.IsEmpty()) continue;
		Present.Add(Id);
		if (const auto* Existing = SpeakerRows.Find(Id))
		{
			(*Existing)->SetLabel(FText::FromString(Player->GetPlayerName()));
			continue;
		}
		if (!SpeakerHeading) SpeakerHeading = AddHeading(TBOptionsPage::Audio, TBText::Get(TEXT("Options.SpeakerVolumes")));
		auto* Row = AddRow(TBOptionsPage::Audio, FText::FromString(Player->GetPlayerName()), true);
		SpeakerRows.Add(Id, Row);
		Row->Value = [S, Id] { return FString::Printf(TEXT("%d%%"), FMath::RoundToInt(S->GetSpeakerVolume(Id) * 100)); };
		Row->Fill = [S, Id] { return S->GetSpeakerVolume(Id); };
		const float Step = TB::ConfigData().Audio.Step;
		TBOptionsPages::BindSlider(*Row, 0.f, 1.f, Step,
		    [this, S, Id, Step](float V)
		    {
			    const float Gain = FMath::Clamp(TBSettings::Snap(V, 0.f, Step), 0.f, 1.f);
			    if (FMath::IsNearlyEqual(S->GetSpeakerVolume(Id), Gain)) return;
			    S->SetSpeakerVolume(Id, Gain);
			    if (auto* Audio = UGameInstance::GetSubsystem<UTBAudioSubsystem>(GetGameInstance()))
				    Audio->RefreshSpeakerVolume(Id);
		    }, nullptr, [S] { S->SaveSettings(); });
		Row->Refresh();
	}
	for (auto It = SpeakerRows.CreateIterator(); It; ++It)
	{
		if (Present.Contains(It.Key())) continue;
		Rows.RemoveSingle(It.Value());
		It.Value()->RemoveFromParent();
		It.RemoveCurrent();
	}
	if (SpeakerRows.IsEmpty() && SpeakerHeading)
	{
		SpeakerHeading->RemoveFromParent();
		SpeakerHeading = nullptr;
	}
}
