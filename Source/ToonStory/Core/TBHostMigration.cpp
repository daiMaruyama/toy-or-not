// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBSession.h"
#include "Core/TBController.h"
#include "Core/TBGameMode.h"
#include "Core/TBGameState.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBPlayerState.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "UI/TBUIText.h"

#if WITH_TB_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END
#endif

namespace
{
	FString CurrentSteamOwner(const FString& LobbyId)
	{
#if WITH_TB_STEAM
		auto* Matchmaking = SteamMatchmaking();
		const CSteamID Lobby(FCString::Strtoui64(*LobbyId, nullptr, 10));
		if (!Matchmaking || !Lobby.IsLobby()) return {};
		const auto Owner = Matchmaking->GetLobbyOwner(Lobby);
		if (Owner.IsValid()) return LexToString(Owner.ConvertToUint64());
#endif
		return {};
	}
}

// 検索結果には旧所有者の情報が残り得る。参加後、ゲームへ接続する前に実際の所有者を照合する。
bool UTBSession::FMigration::VerifyOwner(const FNamedOnlineSession* Room) const
{
	if (!Room) return false;
	if (SteamOwner.IsEmpty()) return Room->SessionSettings.bIsLANMatch;
	return !Room->SessionSettings.bIsLANMatch && CurrentSteamOwner(Room->GetSessionIdStr()) == SteamOwner;
}

// Steamのロビー所有権が移ってもリッスンサーバーは残らない。LANと同様に新しい部屋で集合する。
void UTBSession::CaptureMigration()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() != NM_Client || !Sessions.IsValid() || IsBusy()) return;
	const auto* Room = Sessions->GetNamedSession(NAME_GameSession);
	const auto* State = World->GetGameState<ATBGameState>();
	const auto* PC = GetGameInstance()->GetFirstLocalPlayerController();
	const auto* Local = PC ? PC->GetPlayerState<ATBPlayerState>() : nullptr;
	const auto* Next = State ? State->GetSuccessor() : nullptr;
	if (!Room || !Local || !IsValid(Next) || !State->GetMigrationTicket().IsValid()) return;

	const bool bLAN = Room->SessionSettings.bIsLANMatch;
	if (!bLAN && (!Next->GetUniqueId().IsValid() || !Room->OwningUserId.IsValid())) return;
	auto& Plan = Migration.Emplace();
	Plan.bHost = Local == Next;
	Plan.Ticket = State->GetMigrationTicket().ToString(EGuidFormats::Digits);
	if (!bLAN) Plan.SteamOwner = Next->GetUniqueId().ToString();
	// 自分だけの通信断なら、後継者以外も新しい部屋を待ち続けずに操作を戻す。
	if (!bRoomClosed)
	{
		Plan.PreviousRoom = Room->GetSessionIdStr();
		if (!bLAN) Plan.PreviousSteamOwner = Room->OwningUserId->ToString();
	}
	Plan.Rules = State->Settings;
	Plan.Stage = State->SelectedStage;
	Plan.Preference = Local->Preference;
	UE_LOG(LogTemp, Log, TEXT("[TBHostMigration] 引き継ぎ情報を保存 後継者=%d ステージ=%d"), Plan.bHost, Plan.Stage);
}

// Steamは旧ロビーを抜けると所有者を確認できない。交代の反映を待ち、不明なままなら昇格しない。
bool UTBSession::CheckSteamDeparture(double Now, const FString& Owner)
{
	if (!Owner.IsEmpty() && Owner != Migration->PreviousSteamOwner)
	{
		Migration->PreviousRoom.Reset();
		Migration->PreviousSteamOwner.Reset();
		return true;
	}
	if (Now >= Migration->OwnerCheckDeadline)
	{
		DropFailedJoin(TBText::GetLanguage() == TEXT("en") ? TEXT("Host departure unconfirmed. Please rejoin manually.")
		    : TEXT("ホストの退出を確認できませんでした。もう一度部屋を探してください。"));
	}
	return false;
}

// 参加失敗後も同じ部屋の識別子と最初の期限を維持する。残ったセッションは次の検索前に破棄する。
bool UTBSession::RetryMigrationJoin()
{
	const double Now = FPlatformTime::Seconds();
	if (!Migration || Migration->bHost || Now >= Migration->Deadline) return false;
	Migration->bTraveling = false;
	Migration->NextAttempt = Now + 2.0;
	Message(TBText::GetLanguage() == TEXT("en") ? TEXT("Retrying connection to the new host...")
	    : TEXT("新しいホストへの接続を再試行しています…"));
	return true;
}

// 退出とタイトルのロードを終えた後、マップをまたいで生きるセッションから進める。
void UTBSession::TickMigration()
{
	const double Now = FPlatformTime::Seconds();
	if (Migration->bTraveling && CurrentOperation == ESessionOperation::Idle)
	{
		RestoreMigratedLobby();
		if (!Migration) return;
	}
	if (Now >= Migration->Deadline)
	{
		Migration.Reset();
		const auto Operation = CurrentOperation;
		CurrentOperation = ESessionOperation::Idle;
		if (Operation == ESessionOperation::Finding && Sessions.IsValid()) Sessions->CancelFindSessions();
		const FString Failure = TBText::GetLanguage() == TEXT("en") ? TEXT("Could not restore the room. Please search again.")
		    : TEXT("部屋を引き継げませんでした。もう一度部屋を探してください。");
		if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
		{
			DisconnectReason = Failure;
			StartLeaving();
		}
		else Message(Failure, true);
		return;
	}
	if (Migration->bTraveling || CurrentOperation != ESessionOperation::Idle || Now < Migration->NextAttempt) return;
	Migration->NextAttempt = Now + 2.0;
	if (!Sessions.IsValid() || !GetWorld() || GetWorld()->GetNetMode() != NM_Standalone) return;
	if (!Migration->PreviousSteamOwner.IsEmpty() &&
	    !CheckSteamDeparture(Now, CurrentSteamOwner(Migration->PreviousRoom))) return;
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		if (Sessions->GetSessionState(NAME_GameSession) != EOnlineSessionState::Destroying)
			Sessions->DestroySession(NAME_GameSession);
		return;
	}
	if (Migration->bHost && Migration->PreviousRoom.IsEmpty()) StartHost();
	else StartSearch();
}

void UTBSession::FinishMigrationSearch(bool bSucceeded)
{
	if (!bSucceeded || !Search.IsValid()) return;
	if (!Migration->PreviousRoom.IsEmpty())
	{
		for (const auto& Result : Search->SearchResults)
		{
			if (!Result.IsValid() || Result.Session.GetSessionIdStr() != Migration->PreviousRoom) continue;
			Migration.Reset();
			Message(TBText::GetLanguage() == TEXT("en") ? TEXT("The original host is still connected. Please wait for the lobby.")
			    : TEXT("元のホストは接続中です。ロビーで再び参加できます。"));
			return;
		}
	}
	if (Migration->bHost)
	{
		// 一度の応答漏れで昇格しない。失敗した検索は回数に含めない。
		if (++Migration->MissingLANSearches >= 2) Migration->PreviousRoom.Reset();
		Migration->NextAttempt = 0;
		return;
	}
	for (const auto& Result : Search->SearchResults)
	{
		if (!Migration->Matches(Result)) continue;
		BeginJoin(Result);
		return;
	}
}

void UTBSession::RestoreMigratedLobby()
{
	auto* World = GetWorld();
	if (!World || World->GetNetMode() != (Migration->bHost ? NM_ListenServer : NM_Client) ||
	    !TBLobbySettings::IsLobby(World)) return;
	auto* PC = Cast<ATBController>(GetGameInstance()->GetFirstLocalPlayerController());
	auto* State = World->GetGameState<ATBGameState>();
	if (!PC || !PC->GetPlayerState<ATBPlayerState>() || !State || State->Phase != ETBPhase::Lobby) return;
	if (Migration->bHost)
	{
		auto* Mode = World->GetAuthGameMode<ATBGameMode>();
		if (!Mode) return;
		TBLobbySettings::SelectStage(PC, Migration->Stage);
		Mode->SetRules(PC, Migration->Rules);
	}
	// 新しいPlayerStateではReadyを戻さず、各自の希望だけを通常の検証経路へ渡す。
	PC->ServerPreference(Migration->Preference);
	UE_LOG(LogTemp, Log, TEXT("[TBHostMigration] ロビーを復元 後継者=%d ステージ=%d"), Migration->bHost, Migration->Stage);
	Migration.Reset();
	Message(TBText::GetLanguage() == TEXT("en") ? TEXT("Room restored.") : TEXT("新しいホストの部屋に集合しました。"));
}
