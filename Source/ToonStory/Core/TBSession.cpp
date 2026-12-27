// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBSession.h"
#include "Core/TBController.h"
#include "Core/TBChat.h"
#include "UObject/UObjectGlobals.h"
#include "Audio/TBAudioSubsystem.h"
#include "Core/TBGameState.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBLobbySettings.h"
#include "Core/TBGameMode.h"
#include "OnlineSubsystem.h"
#include "OnlineSubsystemUtils.h"
#include "Online/OnlineSessionNames.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/GameSession.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "Misc/PackageName.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "UI/TBUIText.h"
#include "UI/Loading/TBLoadingScreenSubsystem.h"

namespace
{
	constexpr double OfflineReturnTimeoutSeconds = 30.0;
	const FName GameKey(TEXT("TOYBOX_BUILD"));
	const FString BuildTag(TEXT("ToonStory_HostMigration_20261225"));
	const FName MigrationKey(TEXT("TB_RETURN"));
	const FName WithdrawalKey(TEXT("TB_DECLINE"));
	const FName LobbyKey(TEXT("LOBBY_OPEN"));

	bool IsOpenRoom(const FOnlineSessionSearchResult& Result)
	{
		const auto& Room = Result.Session;
		FString Tag;
		bool bOpen = false;
		return Result.IsValid() && Room.NumOpenPublicConnections > 0 &&
		    Room.SessionSettings.Get(GameKey, Tag) && Tag == BuildTag &&
		    Room.SessionSettings.Get(LobbyKey, bOpen) && bOpen;
	}
} // namespace
void UTBSession::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	EndFrameHandle = FCoreDelegates::OnEndFrame.AddUObject(this, &UTBSession::FinishTravelRecovery);
	MapLoadedHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &UTBSession::OfflineMapLoaded);
	if (GEngine)
	{
		NetworkFailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &UTBSession::NetworkFailed);
		TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &UTBSession::TravelFailed);
	}
}

void UTBSession::Deinitialize()
{
	Migration.Reset();
	StopOfflineReturnWatch();
	bOfflineReturnFailurePending = false;
	OfflineReturnFailureWorld.Reset();
	FCoreDelegates::OnEndFrame.Remove(EndFrameHandle);
	FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoadedHandle);
	GetGameInstance()->GetTimerManager().ClearTimer(CloseTimer);
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(CloseTimer);
		World->GetTimerManager().ClearTimer(LobbyUpdateTimer);
	}
	if (Sessions.IsValid())
	{
		ExpireWithdrawals(TNumericLimits<double>::Max());
		Sessions->ClearOnCreateSessionCompleteDelegate_Handle(CreateSessionHandle);
		Sessions->ClearOnFindSessionsCompleteDelegate_Handle(FindSessionsHandle);
		Sessions->ClearOnJoinSessionCompleteDelegate_Handle(JoinSessionHandle);
		Sessions->ClearOnDestroySessionCompleteDelegate_Handle(DestroySessionHandle);
		Sessions->ClearOnSessionUserInviteAcceptedDelegate_Handle(InviteAcceptedHandle);
		Sessions->ClearOnUpdateSessionCompleteDelegate_Handle(UpdateSessionHandle);
	}
	if (GEngine)
	{
		GEngine->OnNetworkFailure().Remove(NetworkFailureHandle);
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	Sessions.Reset();
	Super::Deinitialize();
}

void UTBSession::Message(const FString& Text, bool bError)
{
	Status = Text;
	if (bError)
		if (auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>()) Audio->PlaySoundEvent(ETBSoundEvent::UIError);
	UE_LOG(LogTemp, Log, TEXT("[ToyBoxSession] %s"), *Text);
	Changed.Broadcast();
}

// Worldに対応するオンライン機能を取得し、完了通知を一度だけ登録する。
bool UTBSession::Acquire()
{
	if (Sessions.IsValid())
	{
		return true;
	}
	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetWorld());
	// Steamの初期化失敗時にUEがNullへ戻っても、意図せずLANの部屋を作成・検索させない。
	FString Service;
	GConfig->GetString(TEXT("OnlineSubsystem"), TEXT("DefaultPlatformService"), Service, GEngineIni);
	if (Service.Equals(TEXT("Steam"), ESearchCase::IgnoreCase) &&
	    (!OnlineSubsystem || OnlineSubsystem->GetSubsystemName() != FName(TEXT("Steam"))))
	{
		Message(TEXT("No online session interface."), true);
		return false;
	}
	if (!OnlineSubsystem || !OnlineSubsystem->GetSessionInterface().IsValid())
	{
		Message(TEXT("No online session interface."), true);
		return false;
	}
	Sessions = OnlineSubsystem->GetSessionInterface();
	CreateSessionHandle = Sessions->AddOnCreateSessionCompleteDelegate_Handle(
	    FOnCreateSessionCompleteDelegate::CreateUObject(this, &UTBSession::Created));
	FindSessionsHandle = Sessions->AddOnFindSessionsCompleteDelegate_Handle(
	    FOnFindSessionsCompleteDelegate::CreateUObject(this, &UTBSession::Found));
	JoinSessionHandle = Sessions->AddOnJoinSessionCompleteDelegate_Handle(
	    FOnJoinSessionCompleteDelegate::CreateUObject(this, &UTBSession::Joined));
	DestroySessionHandle = Sessions->AddOnDestroySessionCompleteDelegate_Handle(
	    FOnDestroySessionCompleteDelegate::CreateUObject(this, &UTBSession::Destroyed));
	InviteAcceptedHandle = Sessions->AddOnSessionUserInviteAcceptedDelegate_Handle(
	    FOnSessionUserInviteAcceptedDelegate::CreateUObject(this, &UTBSession::Accepted));
	UpdateSessionHandle = Sessions->AddOnUpdateSessionCompleteDelegate_Handle(
	    FOnUpdateSessionCompleteDelegate::CreateUObject(this, &UTBSession::LobbyUpdated));
	return true;
}

void UTBSession::Activate()
{
	Acquire();
}

// 部屋作成を依頼する。作成成功後のマップ移動はCreatedで行う。
void UTBSession::Host()
{
	if (!IsBusy()) StartHost();
}

void UTBSession::StartHost()
{
	if (CurrentOperation != ESessionOperation::Idle || !Acquire())
	{
		return;
	}
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		Message(TEXT("Existing session: TBLeave before hosting again."), true);
		return;
	}
	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetWorld());
	const bool bIsLAN = OnlineSubsystem && OnlineSubsystem->GetSubsystemName() == FName(TEXT("NULL"));
	FOnlineSessionSettings Settings;
	const auto* GameMode = GetWorld()->GetAuthGameMode();
	if (!GameMode || !GameMode->GameSession || GameMode->GameSession->MaxPlayers < 2)
	{
		Message(TEXT("Hosting requires an offline/server world and MaxPlayers >= 2."), true);
		return;
	}
	Settings.NumPublicConnections = GameMode->GameSession->MaxPlayers;
	Settings.bIsLANMatch = bIsLAN;
	Settings.bIsDedicated = false;
	Settings.bShouldAdvertise = true;
	// Steamはメンバー変更時にもこの値でロビーを参加可能にする。試合前は開けておく。
	Settings.bAllowJoinInProgress = true;
	Settings.bAllowInvites = true;
	Settings.bUsesPresence = !bIsLAN;
	Settings.bAllowJoinViaPresence = !bIsLAN;
	Settings.bUseLobbiesIfAvailable = !bIsLAN;
	// LAN検索はUEの既定のBuildUniqueIdと照合する。ゲーム固有の互換性はBuildTagで判定する。
	Settings.Set(GameKey, BuildTag, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Settings.Set(LobbyKey, true, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	if (Migration) Settings.Set(MigrationKey, Migration->Ticket, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	CurrentOperation = ESessionOperation::Creating;
	ClearChat();
	Message(TEXT("Creating room..."));
	if (!Sessions->CreateSession(0, NAME_GameSession, Settings))
	{
		CurrentOperation = ESessionOperation::Idle;
		Message(TEXT("CreateSession could not start. Check Steam login/App ID."), true);
	}
}

// 部屋作成後は専用ロビーをリッスンサーバーとして開く。
void UTBSession::Created(FName Name, bool bSucceeded)
{
	if (WithdrawalNotices.Contains(Name))
	{
		if (!bSucceeded)
		{
			WithdrawalNotices.Remove(Name);
			UE_LOG(LogTemp, Warning, TEXT("[TBHostMigration] 辞退通知を公開できませんでした"));
		}
		return;
	}
	if (Name != NAME_GameSession || CurrentOperation != ESessionOperation::Creating)
	{
		return;
	}
	CurrentOperation = ESessionOperation::Idle;
	if (!bSucceeded)
	{
		Migration.Reset();
		Message(TEXT("Room creation failed."), true);
		return;
	}
	if (Migration) Migration->bTraveling = true;
	Message(TEXT("Room created. Opening listen server..."));
	const TCHAR* LobbyMap = TEXT("/Game/Maps/TB_Lobby");
	if (!FPackageName::DoesPackageExist(LobbyMap))
	{
		Message(TEXT("Lobby map is not installed. Opening test arena."));
		LobbyMap = TEXT("/Game/Maps/Arena");
	}
	auto OpenLobby = FSimpleDelegate::CreateWeakLambda(this, [this, Map = FName(LobbyMap)]()
	{
		if (CurrentOperation != ESessionOperation::Closing)
			UGameplayStatics::OpenLevel(GetGameInstance(), Map, true, TEXT("listen"));
	});
	if (!UTBLoadingScreenSubsystem::DeferForCurtain(GetWorld(), LobbyMap, OpenLobby)) OpenLobby.Execute();
}

// 同じビルド識別子の部屋を検索する。表示用文字列と参加用結果は分けて保持する。
void UTBSession::Find()
{
	if (!IsBusy()) StartSearch();
}

void UTBSession::StartSearch()
{
	if (CurrentOperation != ESessionOperation::Idle || !Acquire())
	{
		return;
	}
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		Message(TEXT("TBLeave before searching."), true);
		return;
	}
	IOnlineSubsystem* OnlineSubsystem = Online::GetSubsystem(GetWorld());
	const bool bIsLAN = OnlineSubsystem && OnlineSubsystem->GetSubsystemName() == FName(TEXT("NULL"));
	Search = MakeShared<FOnlineSessionSearch>();
	Search->bIsLanQuery = bIsLAN;
	Search->MaxSearchResults = 200;
	if (!bIsLAN)
	{
		Search->QuerySettings.Set(SEARCH_LOBBIES, true, EOnlineComparisonOp::Equals);
		if (Migration) Search->QuerySettings.Set(MigrationKey, Migration->Ticket, EOnlineComparisonOp::Equals);
	}
	Search->QuerySettings.Set(GameKey, BuildTag, EOnlineComparisonOp::Equals);
	Results.Reset();
	Rooms.Reset();
	CurrentOperation = ESessionOperation::Finding;
	if (!Migration) Message(TEXT("Searching rooms..."));
	if (!Sessions->FindSessions(0, Search.ToSharedRef()))
	{
		CurrentOperation = ESessionOperation::Idle;
		if (!Migration) Message(TEXT("FindSessions could not start."), true);
	}
}

// 再試行時にも現在のPhaseを参照し、古い「閉じる」要求が再戦ロビーを閉じないようにする。
void UTBSession::RefreshLobbyAvailability()
{
	if (!GetWorld() || !GetWorld()->GetAuthGameMode() || !Sessions.IsValid() ||
	    CurrentOperation != ESessionOperation::Idle || bLobbyUpdateInFlight)
	{
		return;
	}
	auto* Current = Sessions->GetSessionSettings(NAME_GameSession);
	const auto* State = TB::GS(GetWorld());
	if (!Current || !State)
	{
		return; // PIEの直接接続にはオンラインセッションがない。
	}
	FOnlineSessionSettings Settings = *Current;
	bUpdatingLobbyOpen = State->Phase == ETBPhase::Lobby && !State->bTravelPending;
	// LANでは試合中も生存確認に応答する。表示・参加はLobbyKeyとサーバーのPreLoginで拒否する。
	Settings.bShouldAdvertise = Settings.bIsLANMatch || bUpdatingLobbyOpen;
	Settings.bAllowJoinInProgress = Settings.bIsLANMatch || bUpdatingLobbyOpen;
	Settings.bAllowInvites = bUpdatingLobbyOpen;
	Settings.bAllowJoinViaPresence = bUpdatingLobbyOpen && Settings.bUsesPresence;
	Settings.bAllowJoinViaPresenceFriendsOnly = false;
	Settings.Set(LobbyKey, bUpdatingLobbyOpen, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	bLobbyUpdateInFlight = true;
	if (!Sessions->UpdateSession(NAME_GameSession, Settings, true))
	{
		LobbyUpdated(NAME_GameSession, false);
	}
}

void UTBSession::LobbyUpdated(FName Name, bool bSucceeded)
{
	if (Name != NAME_GameSession || !bLobbyUpdateInFlight)
	{
		return;
	}
	bLobbyUpdateInFlight = false;
	if (!GetWorld() || CurrentOperation != ESessionOperation::Idle)
	{
		return;
	}
	if (!bSucceeded)
	{
		Message(TEXT("Could not update room advertisement; retrying."));
		GetWorld()->GetTimerManager().SetTimer(LobbyUpdateTimer, this, &UTBSession::RefreshLobbyAvailability, 2.f,
		                                       false);
	}
	else
	{
		if (UWorld* World = GetWorld())
		{
			World->GetTimerManager().ClearTimer(LobbyUpdateTimer);
		}
		const auto* State = TB::GS(GetWorld());
		if (State && bUpdatingLobbyOpen != (State->Phase == ETBPhase::Lobby && !State->bTravelPending))
		{
			RefreshLobbyAvailability();
		}
	}
}

// 辞退は参加不可の短期通知として、通常のゲームとは別名で公開する。マップ移動や待ち受けは行わない。
void UTBSession::PublishWithdrawal(const FMigration& Plan)
{
	if (!Sessions.IsValid() || !Plan.Candidates.IsValidIndex(Plan.LocalIndex + 1) || Plan.LocalIndex < 0) return;
	const FString Code = Plan.Candidates[Plan.LocalIndex].Withdrawal.ToString(EGuidFormats::Digits);
	const FName Name(*FString::Printf(TEXT("TBDecline_%s"), *Code));
	FOnlineSessionSettings Settings;
	Settings.NumPublicConnections = 2;
	Settings.bIsLANMatch = Plan.SteamOwner.IsEmpty();
	Settings.bShouldAdvertise = true;
	Settings.bAllowJoinInProgress = true;
	Settings.bAllowInvites = false;
	Settings.bUsesPresence = !Settings.bIsLANMatch;
	Settings.bUseLobbiesIfAvailable = !Settings.bIsLANMatch;
	const auto Advertise = EOnlineDataAdvertisementType::ViaOnlineServiceAndPing;
	Settings.Set(GameKey, BuildTag, Advertise);
	Settings.Set(MigrationKey, Plan.Ticket, Advertise);
	Settings.Set(LobbyKey, false, Advertise);
	Settings.Set(WithdrawalKey, Code, Advertise);
	WithdrawalNotices.Add(Name, Plan.Deadline);
	if (!Sessions->CreateSession(0, Name, Settings) && WithdrawalNotices.Remove(Name))
		UE_LOG(LogTemp, Warning, TEXT("[TBHostMigration] 辞退通知を開始できませんでした"));
}

void UTBSession::ExpireWithdrawals(double Now)
{
	for (auto It = WithdrawalNotices.CreateIterator(); It; ++It)
	{
		if (Now < It.Value()) continue;
		const FName Name = It.Key();
		if (Sessions.IsValid() && Sessions->GetNamedSession(Name))
		{
			if (Sessions->GetSessionState(Name) == EOnlineSessionState::Creating) continue;
			if (!Sessions->DestroySession(Name))
			{
				It.Value() = Now + 2.0;
				continue;
			}
		}
		It.RemoveCurrent();
	}
}

// 通知が届く順番は端末ごとに異なる。自分より前の候補が全員辞退した場合だけ作成を引き受ける。
bool UTBSession::FMigration::ApplyWithdrawals(const TArray<FOnlineSessionSearchResult>& Results)
{
	if (bHost || !Candidates.IsValidIndex(LocalIndex) || Ticket.IsEmpty()) return false;
	for (const auto& Result : Results)
	{
		const auto& Room = Result.Session;
		const auto& Settings = Room.SessionSettings;
		FString Tag, ReturnTicket, Code;
		bool bOpen = true;
		if (!Result.IsValid() || Settings.bIsLANMatch != SteamOwner.IsEmpty() ||
		    !Settings.Get(GameKey, Tag) || Tag != BuildTag || !Settings.Get(LobbyKey, bOpen) || bOpen ||
		    !Settings.Get(MigrationKey, ReturnTicket) || ReturnTicket != Ticket || !Settings.Get(WithdrawalKey, Code)) continue;
		for (int32 Index = HostIndex; Index < LocalIndex; ++Index)
		{
			const auto& Candidate = Candidates[Index];
			if (!Candidate.Withdrawal.IsValid() || Code != Candidate.Withdrawal.ToString(EGuidFormats::Digits)) continue;
			if (!Settings.bIsLANMatch && (!Room.OwningUserId.IsValid() ||
			    Room.OwningUserId->ToString() != Candidate.SteamId)) continue;
			Withdrawn.Add(Index);
		}
	}
	const int32 Previous = HostIndex;
	while (HostIndex < LocalIndex && Withdrawn.Contains(HostIndex)) ++HostIndex;
	if (HostIndex == Previous) return false;
	bHost = HostIndex == LocalIndex;
	if (!SteamOwner.IsEmpty()) SteamOwner = Candidates[HostIndex].SteamId;
	UE_LOG(LogTemp, Log, TEXT("[TBHostMigration] 辞退を確認 次の候補=%d 自分が後継者=%d"), HostIndex, bHost);
	return true;
}

bool UTBSession::FMigration::Matches(const FOnlineSessionSearchResult& Result) const
{
	const auto& Room = Result.Session;
	FString ReturnTicket;
	return IsOpenRoom(Result) &&
	    Room.SessionSettings.Get(MigrationKey, ReturnTicket) && !Ticket.IsEmpty() && ReturnTicket == Ticket &&
	    (SteamOwner.IsEmpty() ? Room.SessionSettings.bIsLANMatch :
	        !Room.SessionSettings.bIsLANMatch && Room.OwningUserId.IsValid() && Room.OwningUserId->ToString() == SteamOwner);
}

void UTBSession::Found(bool bSucceeded)
{
	// Steamは取り消した検索の通知も届く。現在の検索自体が完了した場合だけ結果を受け取る。
	if (CurrentOperation != ESessionOperation::Finding ||
	    (Search && Search->SearchState == EOnlineAsyncTaskState::InProgress))
	{
		return;
	}
	if (Search) bSucceeded = Search->SearchState == EOnlineAsyncTaskState::Done;
	CurrentOperation = ESessionOperation::Idle;
	Results.Reset();
	Rooms.Reset();
	if (Migration)
	{
		FinishMigrationSearch(bSucceeded);
		return;
	}
	if (!bSucceeded || !Search.IsValid())
	{
		Message(TEXT("Search failed."), true);
		return;
	}
	for (const auto& SearchResult : Search->SearchResults)
	{
		if (!IsOpenRoom(SearchResult)) continue;
		Results.Add(SearchResult);
		Rooms.Add(GetRoomLabel(Results.Num() - 1).ToString());
	}
	// 画面にそのまま出る文なので日本語にする。
	Message(Results.IsEmpty() ? FString(TEXT("部屋が見つかりませんでした。"))
	                          : FString::Printf(TEXT("部屋が%d個見つかりました。"), Results.Num()));
}

FText UTBSession::GetRoomLabel(int32 Index) const
{
	if (!Results.IsValidIndex(Index)) return TBText::Get(TEXT("Rooms.Unavailable"));
	const auto& Result = Results[Index];
	const FText Ping = Result.PingInMs >= 0 && Result.PingInMs < MAX_QUERY_PING
	    ? FText::Format(TBText::Get(TEXT("Rooms.Ping")), Result.PingInMs)
	    : TBText::Get(TEXT("Rooms.UnknownPing"));
	// The host name is a literal argument; never parse or translate player-authored text.
	return FText::Format(TBText::Get(TEXT("Rooms.Summary")), FText::FromString(Result.Session.OwningUserName),
	    Result.Session.NumOpenPublicConnections, Result.Session.SessionSettings.NumPublicConnections, Ping);
}

FString UTBSession::GetCurrentRoomOwner() const
{
	const FNamedOnlineSession* Current = Sessions.IsValid() ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
	return Current ? Current->OwningUserName : FString();
}

void UTBSession::Join(int32 Index)
{
	if (IsBusy() || !Acquire())
	{
		return;
	}
	if (!Results.IsValidIndex(Index))
	{
		Message(TEXT("Invalid room index. TBFind first."), true);
		return;
	}
	BeginJoin(Results[Index]);
}

void UTBSession::BeginJoin(const FOnlineSessionSearchResult& SearchResult)
{
	if (CurrentOperation != ESessionOperation::Idle || !SearchResult.IsValid())
	{
		return;
	}
	FString Tag;
	if (!SearchResult.Session.SessionSettings.Get(GameKey, Tag) || Tag != BuildTag)
	{
		Message(TEXT("Room build mismatch. TBFind to refresh."), true);
		return;
	}
	if (!Sessions.IsValid()) return;
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		Message(TEXT("TBLeave before joining another room."), true);
		return;
	}
	bool bLobbyOpen = false;
	if (!SearchResult.Session.SessionSettings.Get(LobbyKey, bLobbyOpen) || !bLobbyOpen ||
	    SearchResult.Session.NumOpenPublicConnections <= 0)
	{
		Message(TEXT("Room is closed or full. TBFind to refresh."), true);
		return;
	}
	CurrentOperation = ESessionOperation::Joining;
	ClearChat();
	Message(TEXT("Joining room..."));
	if (!Sessions->JoinSession(0, NAME_GameSession, SearchResult) && CurrentOperation == ESessionOperation::Joining)
	{
		CurrentOperation = ESessionOperation::Idle;
		if (RetryMigrationJoin()) return;
		Message(TEXT("JoinSession could not start."), true);
	}
}

// セッション参加後、接続先を解決して実際のゲームサーバーへ移動する。
void UTBSession::Joined(FName Name, EOnJoinSessionCompleteResult::Type Result)
{
	if (Name != NAME_GameSession || CurrentOperation != ESessionOperation::Joining)
	{
		return;
	}
	CurrentOperation = ESessionOperation::Idle;
	if (Result != EOnJoinSessionCompleteResult::Success)
	{
		if (Result != EOnJoinSessionCompleteResult::SessionIsFull &&
		    Result != EOnJoinSessionCompleteResult::SessionDoesNotExist && RetryMigrationJoin()) return;
		DropFailedJoin(TEXT("Join failed."));
		return;
	}
	if (Migration && !Migration->VerifyOwner(Sessions->GetNamedSession(NAME_GameSession)))
	{
		DropFailedJoin(TBText::GetLanguage() == TEXT("en") ? TEXT("Could not verify the new host.")
		    : TEXT("引き継ぎ先のホストを確認できませんでした。"));
		return;
	}
	FString URL;
	APlayerController* PlayerController = GetGameInstance()->GetFirstLocalPlayerController();
	if (!PlayerController || !Sessions->GetResolvedConnectString(NAME_GameSession, URL) || URL.IsEmpty())
	{
		if (RetryMigrationJoin()) return;
		DropFailedJoin(TEXT("Could not resolve connection."));
		return;
	}
	if (Migration) Migration->bTraveling = true;
	Message(TEXT("Connecting to host..."));
	auto Connect = FSimpleDelegate::CreateWeakLambda(this, [this, URL, Controller = TWeakObjectPtr<APlayerController>(PlayerController)]()
	{
		if (CurrentOperation != ESessionOperation::Closing && Controller.IsValid())
			Controller->ClientTravel(URL, TRAVEL_Absolute);
	});
	if (!UTBLoadingScreenSubsystem::DeferForCurtain(GetWorld(), URL, Connect)) Connect.Execute();
}

// 入れなかったときに残ったセッションを、タイトルに留まったまま片付ける。残すと作る・探す・入るが全部断られる。
void UTBSession::DropFailedJoin(const FString& Text)
{
	Migration.Reset();
	const bool bRemains = Sessions->GetNamedSession(NAME_GameSession) != nullptr;
	if (bRemains) CurrentOperation = ESessionOperation::Dropping;
	Message(Text, true);
	if (bRemains && !Sessions->DestroySession(NAME_GameSession))
	{
		CurrentOperation = ESessionOperation::Idle;
		Changed.Broadcast();
	}
}

void UTBSession::Accepted(bool bSucceeded, int32 LocalUser, TSharedPtr<const FUniqueNetId> Id,
                          const FOnlineSessionSearchResult& SearchResult)
{
	if (!bSucceeded || LocalUser != 0 || Migration)
	{
		return;
	}
	FString Tag;
	if (!SearchResult.Session.SessionSettings.Get(GameKey, Tag) || Tag != BuildTag)
	{
		Message(TEXT("Invite build mismatch."), true);
		return;
	}
	if (Acquire()) BeginJoin(SearchResult);
}

// 処理中の非同期操作は取り消さず、完了を待ってから退出してもらう。
void UTBSession::Leave()
{
	if (Migration)
	{
		CancelMigration();
		return;
	}
	StartLeaving();
}

void UTBSession::StartLeaving()
{
	// 作成・参加の完了を待ち、退出後にセッションが残るのを防ぐ。
	if (CurrentOperation == ESessionOperation::Closing)
	{
		return;
	}
	if (CurrentOperation != ESessionOperation::Idle)
	{
		Message(TEXT("Online operation still pending. Wait for its completion before leaving."), true);
		return;
	}
	if (!Acquire())
	{
		ReturnOffline();
		return;
	}
	CurrentOperation = ESessionOperation::Closing;
	// Steamの所有者交代が確認できるまで、元のロビーには参加したままタイトルへ戻る。
	if (Migration && !Migration->PreviousSteamOwner.IsEmpty())
	{
		ReturnOffline();
		return;
	}
	// ゲームインスタンスのタイマーは通信終了やマップ移動の影響を受けない。
	GetGameInstance()->GetTimerManager().SetTimer(CloseTimer, this, &UTBSession::ReturnOffline, 5.f, false);
	if (GetWorld() && GetWorld()->GetNetMode() == NM_ListenServer)
	{
		for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			if (auto* PC = Cast<ATBController>(It->Get()); PC && !PC->IsLocalController()) PC->ClientRoomClosed();
		}
	}
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(LobbyUpdateTimer);
	}
	Message(TEXT("Leaving room..."));
	if (Sessions->GetNamedSession(NAME_GameSession))
	{
		if (!Sessions->DestroySession(NAME_GameSession))
		{
			ReturnOffline();
		}
	}
	else
	{
		ReturnOffline();
	}
}

void UTBSession::Destroyed(FName Name, bool bSucceeded)
{
	if (Name == NAME_GameSession && CurrentOperation == ESessionOperation::Dropping)
	{
		CurrentOperation = ESessionOperation::Idle;
		Changed.Broadcast();
		return;
	}
	if (Name != NAME_GameSession || CurrentOperation != ESessionOperation::Closing)
	{
		return;
	}
	ReturnOffline();
}

void UTBSession::ReturnOffline()
{
	if (bReturningOffline) return;
	bReturningOffline = true;
	CurrentOperation = ESessionOperation::Closing;
	bLobbyUpdateInFlight = false;
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(LobbyUpdateTimer);
	Results.Reset();
	Rooms.Reset();
	Search.Reset();
	// Core ticker and wall time do not depend on the old world's timer/driver surviving travel.
	OfflineReturnDeadline = FPlatformTime::Seconds() + OfflineReturnTimeoutSeconds;
	OfflineReturnWatch = FTSTicker::GetCoreTicker().AddTicker(
	    FTickerDelegate::CreateUObject(this, &UTBSession::TickOfflineReturn));
	if (auto* Audio = GetGameInstance()->GetSubsystem<UTBAudioSubsystem>()) Audio->QueueTravelSound(ETBSoundEvent::LobbyLeave);
	// Do not browse from a net-driver/session callback. Give the close RPC time to flush.
	GetGameInstance()->GetTimerManager().SetTimer(CloseTimer, FTimerDelegate::CreateWeakLambda(this, [this]()
	{
		auto OpenTitle = FSimpleDelegate::CreateWeakLambda(this, [this]()
		{
			if (bReturningOffline) UGameplayStatics::OpenLevel(GetGameInstance(), FName(TEXT("/Game/Maps/Title")), true);
		});
		if (!UTBLoadingScreenSubsystem::DeferForCurtain(GetWorld(), TEXT("/Game/Maps/Title"), OpenTitle)) OpenTitle.Execute();
	}), .25f, false);
}

void UTBSession::StopOfflineReturnWatch()
{
	FTSTicker::GetCoreTicker().RemoveTicker(OfflineReturnWatch);
	OfflineReturnWatch.Reset();
	OfflineReturnDeadline = 0;
}

bool UTBSession::TickOfflineReturn(float DeltaSeconds)
{
	if (!bReturningOffline) return false;
	if (FPlatformTime::Seconds() >= OfflineReturnDeadline)
	{
		FailOfflineReturn(FString::Printf(TEXT("タイトルの読み込みが%.0f秒以内に完了しませんでした。"), OfflineReturnTimeoutSeconds));
		return false;
	}
	return true;
}

void UTBSession::FailOfflineReturn(const FString& Reason, UWorld* FailedWorld)
{
	if (!bReturningOffline) return;
	Migration.Reset();
	StopOfflineReturnWatch();
	GetGameInstance()->GetTimerManager().ClearTimer(CloseTimer);
	bReturningOffline = false;
	CurrentOperation = ESessionOperation::Idle;
	bOfflineReturnFailurePending = true;
	OfflineReturnFailureWorld = FailedWorld ? FailedWorld : GetWorld();
	const FString Failure = TEXT("タイトルへ戻れませんでした。部屋を出る操作を再試行してください。\n") + Reason;
	Message(Failure, true);
	if (UWorld* World = OfflineReturnFailureWorld.Get(); World && !World->bIsTearingDown)
	{
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			if (auto* PC = Cast<ATBController>(It->Get())) PC->ClientNotice(Failure);
	}
	// Never OpenLevel here: failure delegates can run inside Browse/LoadMap.
}

void UTBSession::OfflineMapLoaded(UWorld* World)
{
	if (!World || World->GetGameInstance() != GetGameInstance() || !bReturningOffline ||
	    !World->GetMapName().EndsWith(TEXT("Title"))) return;
	StopOfflineReturnWatch();
	GetGameInstance()->GetTimerManager().ClearTimer(CloseTimer);
	bReturningOffline = false;
	CurrentOperation = ESessionOperation::Idle;
	if (Migration)
	{
		if (Migration->Deadline == 0)
		{
			const double Now = FPlatformTime::Seconds();
			Migration->Deadline = Now + 45.0;
			Migration->OwnerCheckDeadline = Now + 10.0;
			Migration->HostNotBefore = Now + 6.0;
		}
		const bool bEnglish = TBText::GetLanguage() == TEXT("en");
		if (Migration->bHost)
			Message(bEnglish ? TEXT("Checking the room. Cancel to pass hosting.")
			    : TEXT("部屋の状態を確認しています。キャンセルでホストを辞退できます。"));
		else
			Message(bEnglish ? TEXT("Disconnected. Checking the room...") : TEXT("接続が切れました。部屋の状態を確認しています…"));
	}
	else Message(bKicked ? TEXT("ホストによって部屋から退出しました。") : bRoomClosed ? TEXT("ホストが退出したため、部屋が解散しました。") : !DisconnectReason.IsEmpty() ? DisconnectReason :
	    TEXT("Offline. Last match ended; TBHost / TBFind for a new lobby."));
	bRoomClosed = false;
	bKicked = false;
	DisconnectReason.Reset();
}

void UTBSession::Kicked()
{
 if (bOfflineReturnFailurePending) return;
 bKicked = true;
 RoomClosed();
}

void UTBSession::RoomClosed()
{
	if (bOfflineReturnFailurePending || bReturningOffline || CurrentOperation == ESessionOperation::Closing) return;
	bRoomClosed = true;
	if (bKicked || Migration) Migration.Reset();
	else CaptureMigration();
	CurrentOperation = ESessionOperation::Idle;
	StartLeaving();
}

void UTBSession::NetworkFailed(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
	// 入室前の拒否・タイムアウトはWorldなしでも届く。接続待ちのドライバーから参加元を特定する。
	const bool bDisconnected = Type == ENetworkFailure::ConnectionLost || Type == ENetworkFailure::ConnectionTimeout;
	const auto* Pending = Driver && GEngine && (Type == ENetworkFailure::PendingConnectionFailure || bDisconnected)
	    ? GEngine->GetWorldContextFromPendingNetGameNetDriver(Driver) : nullptr;
	if (Pending)
	{
		if (Pending->OwningGameInstance != GetGameInstance() || (World && World != Pending->World())) return;
		World = Pending->World();
	}
	if (!World || World != GetWorld()) return;
	if (bOfflineReturnFailurePending) return;
	// 入室待ちのタイトルと接続済みクライアントだけを退出させ、参加者が切断してもホストの部屋は残す。
	const bool bJoining = Pending && World->GetNetMode() == NM_Standalone;
	if (bDisconnected && !bJoining && World->GetNetMode() != NM_Client) return;
	UE_LOG(LogTemp, Warning, TEXT("[ToyBoxSession] Connection ended: %s"), *Error);
	if (bReturningOffline || CurrentOperation == ESessionOperation::Closing) return;
	const bool bRoomUnavailable = Error == TEXT("Server full.") || Error == TEXT("Lobby is full.") ||
	    Error == TEXT("Match already started. Join the next lobby.");
	DisconnectReason = bRoomUnavailable ? TEXT("Room is closed or full. TBFind to refresh.") :
	    TEXT("接続が切れました。通信状況を確認してください。\n");
	if (!bRoomUnavailable && !(bJoining && bDisconnected)) DisconnectReason += Error;
	const bool bRetryable = bDisconnected || Type == ENetworkFailure::PendingConnectionFailure;
	if (Migration && Migration->bTraveling && bRetryable && !bRoomUnavailable && RetryMigrationJoin())
	{
		CurrentOperation = ESessionOperation::Idle;
		StartLeaving();
		return;
	}
	if (bDisconnected && !Pending && !bRoomUnavailable && !Migration) CaptureMigration();
	else Migration.Reset();
	CurrentOperation = ESessionOperation::Idle;
	StartLeaving();
}

void UTBSession::TravelFailed(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
	if (!World || World->GetGameInstance() != GetGameInstance()) return;
	if (bOfflineReturnFailurePending) return;
	if (bReturningOffline)
	{
		FailOfflineReturn(Error, World);
		return;
	}
	if (CurrentOperation == ESessionOperation::Closing) return;
	UE_LOG(LogTemp, Warning, TEXT("[ToyBoxSession] Travel failed: %s"), *Error);
	Migration.Reset();
	const FString Reason = TEXT("マップの読み込みに失敗しました。\n") + Error;
	CurrentOperation = ESessionOperation::Idle;
	const auto* State = World->GetGameState<ATBGameState>();
	const bool ReturningToLobby = State && State->bTravelPending &&
	    (State->Phase == ETBPhase::Results || State->Phase == ETBPhase::Aborted);
	TBLobbySettings::CancelTravel(World);
	if (auto* Mode = World->GetAuthGameMode<ATBGameMode>(); Mode && !World->bIsTearingDown)
	{
		if (ReturningToLobby) Mode->LobbyReturnFailed(TEXT("ロビーマップの読み込みに失敗しました。"));
		TravelRecoveryWorld = World;
		Message(Reason, true);
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		{
			if (auto* PC = Cast<ATBController>(It->Get())) PC->ClientNotice(Reason);
		}
		return;
	}
	DisconnectReason = Reason;
	Leave();
}

void UTBSession::FinishTravelRecovery()
{
	if (!WithdrawalNotices.IsEmpty()) ExpireWithdrawals(FPlatformTime::Seconds());
	if (Migration && Migration->Deadline > 0 && CurrentOperation != ESessionOperation::Closing) TickMigration();
	if (bOfflineReturnFailurePending)
	{
		bOfflineReturnFailurePending = false;
		UWorld* FailedWorld = OfflineReturnFailureWorld.Get();
		OfflineReturnFailureWorld.Reset();
		// The engine's failure listener can queue a disconnect after our listener returns.
		// Remove only that fallback, at end of frame, retaining the UI for an explicit retry.
		if (FailedWorld && !FailedWorld->bIsTearingDown && FailedWorld->GetGameInstance() == GetGameInstance())
		{
			if (GEngine)
				if (auto* Context = GEngine->GetWorldContextFromWorld(FailedWorld))
					if (Context->TravelURL == TEXT("?closed")) Context->TravelURL.Reset();
			if (FailedWorld->NextURL == TEXT("?closed")) FailedWorld->NextURL.Reset();
		}
	}
	UWorld* World = TravelRecoveryWorld.Get();
	TravelRecoveryWorld.Reset();
	if (!World || World != GetWorld() || World->bIsTearingDown || bReturningOffline ||
	    CurrentOperation == ESessionOperation::Closing || !World->GetAuthGameMode<ATBGameMode>()) return;
	// Failure listeners run before or after the engine listener. Wait until end of frame,
	// after it queues ?closed but before next frame can browse away and destroy the host.
	if (auto* Context = GEngine->GetWorldContextFromWorld(World))
	{
		if (Context->TravelURL == TEXT("?closed")) Context->TravelURL.Reset();
		if (World->GetNetMode() == NM_ListenServer) Context->LastURL.AddOption(TEXT("listen"));
	}
	World->NextURL.Reset();
}

void UTBSession::ClearChat()
{
	if (auto* Log = GetGameInstance()->GetSubsystem<UTBChatLog>()) Log->Clear();
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBOnlineModeTest, "ToonStory.Session.OnlineMode",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBOnlineModeTest::RunTest(const FString&)
{
	const TCHAR* Args = FCommandLine::Get();
	FString Service;
	GConfig->GetString(TEXT("OnlineSubsystem"), TEXT("DefaultPlatformService"), Service, GEngineIni);
	if (FParse::Param(Args, TEXT("LANMode")) || FParse::Param(Args, TEXT("nosteam"))) Service = TEXT("Null");
	else if (FParse::Param(Args, TEXT("SteamMode"))) Service = TEXT("Steam");
	const bool bSteam = Service.Equals(TEXT("Steam"), ESearchCase::IgnoreCase);
	auto* OSS = IOnlineSubsystem::Get();
	if (!TestNotNull(TEXT("Active online subsystem"), OSS)) return false;
	TestEqual(TEXT("Actual service matches launch mode"), OSS->GetSubsystemName(), FName(*Service));
	const FName ExpectedDriver(bSteam ? TEXT("/Script/SteamSockets.SteamSocketsNetDriver")
	                                 : TEXT("/Script/OnlineSubsystemUtils.IpNetDriver"));
	int32 GameDrivers = 0;
	bool bHasReplay = false;
	for (const auto& Driver : GEngine->NetDriverDefinitions)
	{
		if (Driver.DefName == NAME_DemoNetDriver) bHasReplay = true;
		if (Driver.DefName != NAME_GameNetDriver) continue;
		++GameDrivers;
		TestEqual(TEXT("Primary driver"), Driver.DriverClassName, ExpectedDriver);
		TestEqual(TEXT("Fallback driver"), Driver.DriverClassNameFallback, ExpectedDriver);
	}
	TestEqual(TEXT("Exactly one game driver"), GameDrivers, 1);
	TestTrue(TEXT("Replay driver preserved"), bHasReplay);
	return true;
}

namespace
{
class FBuildTestSessionInfo : public FOnlineSessionInfo
{
	FUniqueNetIdStringRef Id = FUniqueNetIdString::Create(TEXT("BuildCompatibility"), FName(TEXT("NULL")));
public:
	virtual const uint8* GetBytes() const override { return Id->GetBytes(); }
	virtual int32 GetSize() const override { return Id->GetSize(); }
	virtual bool IsValid() const override { return true; }
	virtual FString ToString() const override { return Id->ToString(); }
	virtual FString ToDebugString() const override { return Id->ToDebugString(); }
	virtual const FUniqueNetId& GetSessionId() const override { return *Id; }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHostMigrationTest, "ToonStory.Session.HostMigration",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBHostMigrationTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UTBSession> Session(NewObject<UTBSession>(Instance.Get()));
	auto& Plan = Session->Migration.Emplace();
	Plan.Ticket = FGuid::NewGuid().ToString(EGuidFormats::Digits);
	TestTrue(TEXT("移行中の手動操作を止める"), Session->IsBusy());
	FOnlineSessionSearchResult Result;
	auto& Room = Result.Session;
	Room.SessionInfo = MakeShared<FBuildTestSessionInfo>();
	Room.OwningUserId = FUniqueNetIdString::Create(TEXT("Successor"), FName(TEXT("NULL")));
	Room.NumOpenPublicConnections = 1;
	auto& Settings = Room.SessionSettings;
	Settings.bIsLANMatch = true;
	const auto Advertise = EOnlineDataAdvertisementType::ViaOnlineServiceAndPing;
	Settings.Set(GameKey, BuildTag, Advertise);
	Settings.Set(LobbyKey, true, Advertise);
	TestFalse(TEXT("通常の部屋は対象外"), Plan.Matches(Result));
	Settings.Set(MigrationKey, FString(TEXT("OtherRoom")), Advertise);
	TestFalse(TEXT("他の引き継ぎ先は対象外"), Plan.Matches(Result));
	Settings.Set(MigrationKey, Plan.Ticket, Advertise);
	TestTrue(TEXT("同じLANの引き継ぎ先"), Plan.Matches(Result));
	Room.NumOpenPublicConnections = 0;
	TestFalse(TEXT("満室は対象外"), Plan.Matches(Result));
	Room.NumOpenPublicConnections = 1;
	Settings.Set(LobbyKey, false, Advertise);
	TestFalse(TEXT("試合中は対象外"), Plan.Matches(Result));
	Settings.Set(LobbyKey, true, Advertise);
	Settings.bIsLANMatch = false;
	TestFalse(TEXT("LANとSteamを混ぜない"), Plan.Matches(Result));
	Plan.SteamOwner = TEXT("Other");
	TestFalse(TEXT("Steamの所有者が違う"), Plan.Matches(Result));
	Plan.SteamOwner = Room.OwningUserId->ToString();
	TestTrue(TEXT("識別子とSteamの所有者が一致"), Plan.Matches(Result));
	Settings.Set(GameKey, FString(TEXT("ToonStory_SteamAchievements_20261210")), Advertise);
	TestFalse(TEXT("旧版は対象外"), Plan.Matches(Result));
	Session->TickMigration();
	TestFalse(TEXT("期限切れで操作可能に戻る"), Session->IsBusy());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBMigrationRecoveryTest, "ToonStory.Session.MigrationRecovery",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBMigrationRecoveryTest::RunTest(const FString&)
{
	using EOperation = UTBSession::ESessionOperation;
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UTBSession> Session(NewObject<UTBSession>(Instance.Get()));
	Session->Search = MakeShared<FOnlineSessionSearch>();
	auto& Search = *Session->Search;
	Session->CurrentOperation = EOperation::Finding;
	Search.SearchState = EOnlineAsyncTaskState::InProgress;
	Session->Found(true);
	Session->Found(false);
	TestTrue(TEXT("古い完了通知は現在の検索を止めない"), Session->IsBusy());
	Search.SearchState = EOnlineAsyncTaskState::Done;
	Session->Found(true);
	TestFalse(TEXT("現在の検索の完了時に操作を戻す"), Session->IsBusy());

	auto& Room = Search.SearchResults.AddDefaulted_GetRef().Session;
	Room.SessionInfo = MakeShared<FBuildTestSessionInfo>();
	Room.OwningUserId = FUniqueNetIdString::Create(TEXT("Original"), FName(TEXT("NULL")));
	Room.SessionSettings.bIsLANMatch = true;
	Room.SessionSettings.Set(LobbyKey, false, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	auto& Host = Session->Migration.Emplace();
	Host.bHost = true;
	Host.PreviousRoom = Room.GetSessionIdStr();
	Session->FinishMigrationSearch(true);
	TestFalse(TEXT("試合中の元ホストが応答すれば昇格しない"), Session->IsBusy());

	auto& Participant = Session->Migration.Emplace();
	Participant.PreviousRoom = TEXT("OtherRoom");
	Session->FinishMigrationSearch(true);
	Session->FinishMigrationSearch(true);
	if (!TestTrue(TEXT("別の部屋だけなら一般参加者は引き継ぎ先を待つ"), Session->Migration.IsSet())) return false;
	TestTrue(TEXT("一般参加者は昇格判定をしない"), Participant.MissingLANSearches == 0 && !Participant.bHost);
	Participant.PreviousRoom = Room.GetSessionIdStr();
	Session->FinishMigrationSearch(true);
	TestFalse(TEXT("試合中でも元の部屋が応答すれば一般参加者の操作を戻す"), Session->IsBusy());
	Room.SessionSettings.Set(LobbyKey, true, EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
	Session->Migration.Emplace().PreviousRoom = Room.GetSessionIdStr();
	Session->FinishMigrationSearch(true);
	TestFalse(TEXT("元のロビーを確認した一般参加者は期限を待たずに検索できる"), Session->IsBusy());

	auto& Candidate = Session->Migration.Emplace();
	Candidate.bHost = true;
	Candidate.PreviousRoom = Room.GetSessionIdStr();
	Search.SearchResults.Reset();
	Session->FinishMigrationSearch(false);
	Session->FinishMigrationSearch(true);
	TestFalse(TEXT("失敗と一度の応答漏れでは昇格しない"), Candidate.PreviousRoom.IsEmpty());
	Session->FinishMigrationSearch(true);
	TestTrue(TEXT("二度の検索で元の部屋がなければ作成に進む"), Candidate.PreviousRoom.IsEmpty());

	Candidate.PreviousRoom = TEXT("SteamLobby");
	Candidate.PreviousSteamOwner = TEXT("Original");
	Candidate.OwnerCheckDeadline = 10;
	TestFalse(TEXT("Steam所有者が不明な間は作成しない"), Session->CheckSteamDeparture(1, FString()));
	TestFalse(TEXT("元のSteam所有者が残っていれば作成しない"), Session->CheckSteamDeparture(3, TEXT("Original")));
	TestTrue(TEXT("Steam所有者が交代すれば作成に進む"), Session->CheckSteamDeparture(5, TEXT("Next")));
	TestTrue(TEXT("確認後は旧ロビーを解放できる"), Candidate.PreviousSteamOwner.IsEmpty() && Candidate.PreviousRoom.IsEmpty());

	auto& Guest = Session->Migration.Emplace();
	const double Deadline = FPlatformTime::Seconds() + 45.0;
	Guest.Deadline = Deadline;
	Guest.Ticket = TEXT("ReturnTicket");
	Session->CurrentOperation = EOperation::Joining;
	Session->Joined(NAME_GameSession, EOnJoinSessionCompleteResult::CouldNotRetrieveAddress);
	if (!TestTrue(TEXT("一時的な参加失敗で引き継ぎを維持する"), Session->Migration.IsSet())) return false;
	TestTrue(TEXT("次の検索まで待機する"), Guest.NextAttempt > FPlatformTime::Seconds());
	TestEqual(TEXT("当初の期限は延長しない"), Guest.Deadline, Deadline);
	TestEqual(TEXT("同じ引き継ぎ先だけを探す"), Guest.Ticket, FString(TEXT("ReturnTicket")));
	Guest.Deadline = 0;
	TestFalse(TEXT("期限切れ後は再試行しない"), Session->RetryMigrationJoin());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBMigrationCancelTest, "ToonStory.Session.MigrationCancel",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBMigrationCancelTest::RunTest(const FString&)
{
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UTBSession> Session(NewObject<UTBSession>(Instance.Get()));
	auto& Plan = Session->Migration.Emplace();
	Plan.Ticket = TEXT("ReturnTicket");
	Plan.LocalIndex = 2;
	Plan.SteamOwner = TEXT("First");
	Plan.Deadline = FPlatformTime::Seconds() + 45.0;
	for (const TCHAR* Owner : {TEXT("First"), TEXT("Second"), TEXT("Third")})
	{
		auto& Entry = Plan.Candidates.AddDefaulted_GetRef();
		Entry.SteamId = Owner;
		Entry.Withdrawal = FGuid::NewGuid();
	}
	FOnlineSessionSearchResult Notice;
	auto& Room = Notice.Session;
	Room.SessionInfo = MakeShared<FBuildTestSessionInfo>();
	auto& Settings = Room.SessionSettings;
	const auto Advertise = EOnlineDataAdvertisementType::ViaOnlineServiceAndPing;
	Settings.Set(GameKey, BuildTag, Advertise);
	Settings.Set(LobbyKey, false, Advertise);
	Settings.Set(MigrationKey, Plan.Ticket, Advertise);
	auto SetCandidate = [&](int32 Index)
	{
		const auto& Candidate = Plan.Candidates[Index];
		Room.OwningUserId = FUniqueNetIdString::Create(Candidate.SteamId, FName(TEXT("STEAM")));
		Settings.Set(WithdrawalKey, Candidate.Withdrawal.ToString(EGuidFormats::Digits), Advertise);
	};
	SetCandidate(1);
	TestFalse(TEXT("辞退通知は参加対象外"), Plan.Matches(Notice));
	TestFalse(TEXT("2番目の辞退だけでは先頭を飛ばさない"), Plan.ApplyWithdrawals({Notice}));
	SetCandidate(0);
	Room.OwningUserId = FUniqueNetIdString::Create(TEXT("Other"), FName(TEXT("STEAM")));
	TestFalse(TEXT("別人の辞退通知は拒否する"), Plan.ApplyWithdrawals({Notice}));
	SetCandidate(0);
	Settings.Set(MigrationKey, FString(TEXT("OldTicket")), Advertise);
	TestFalse(TEXT("前回の辞退通知は受け付けない"), Plan.ApplyWithdrawals({Notice}));
	Settings.Set(MigrationKey, Plan.Ticket, Advertise);
	TestTrue(TEXT("先頭の辞退で辞退済みの2番目も飛ばす"), Plan.ApplyWithdrawals({Notice}));
	TestTrue(TEXT("3番目の自分が後継者になる"), Plan.bHost && Plan.SteamOwner == TEXT("Third"));
	TestFalse(TEXT("同じ通知で二重に昇格しない"), Plan.ApplyWithdrawals({Notice}));
	Plan.bTraveling = true;
	TestFalse(TEXT("移動開始後はキャンセルしない"), Session->CanCancelMigration());
	Plan.bTraveling = false;
	Session->CurrentOperation = UTBSession::ESessionOperation::Finding;
	TestTrue(TEXT("検索中は辞退できる"), Session->CanCancelMigration());
	Session->Leave();
	Session->Found(true);
	TestFalse(TEXT("最後の候補が辞退した後は遅い検索通知でも復帰しない"), Session->IsBusy());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSessionBuildCompatibilityTest,"ToonStory.Session.BuildCompatibility",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBSessionBuildCompatibilityTest::RunTest(const FString&)
{
	// 実際の検索結果・招待・参加入口を通す。オンライン接続や既存セッションは変更しない。
	TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>());
	TStrongObjectPtr<UTBSession> Session(NewObject<UTBSession>(Instance.Get()));
	auto MakeResult=[](const FString& Tag)
	{
		FOnlineSessionSearchResult Result;
		Result.Session.SessionInfo=MakeShared<FBuildTestSessionInfo>();
		Result.Session.OwningUserId=FUniqueNetIdString::Create(TEXT("BuildHost"),FName(TEXT("NULL")));
		Result.Session.NumOpenPublicConnections=1;
		Result.Session.SessionSettings.NumPublicConnections=2;
		Result.Session.SessionSettings.Set(GameKey,Tag,EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		Result.Session.SessionSettings.Set(LobbyKey,true,EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
		return Result;
	};
	const FString OldTag(TEXT("ToonStory_SteamAchievements_20261210"));
	TestNotEqual(TEXT("Network schema change separates old build"),BuildTag,OldTag);
	const auto Current=MakeResult(BuildTag);
	const auto BeforeMotionSensor=MakeResult(TEXT("ToonStory_EscapeVehicle_20261107"));
	const auto Old=MakeResult(OldTag);
	const auto ItemsOnly=MakeResult(TEXT("ToonStory_RandomItemSpawns_20261031"));
	const auto MomOnly=MakeResult(TEXT("ToonStory_MomEvent_20261101"));
	const auto BeforeLobbyEmotes=MakeResult(TEXT("ToonStory_RandomItems_MomEvent_20261101"));
	const auto BeforeRemoteFeedback=MakeResult(TEXT("ToonStory_LobbyEmotes_20261102"));
	const auto BeforeWalkie=MakeResult(TEXT("ToonStory_RemoteFeedback_20261102"));
	const auto BeforeDecoy=MakeResult(TEXT("ToonStory_WalkieTalkie_20261102"));
	const auto BeforeHumanRoster=MakeResult(TEXT("ToonStory_DecoyToy_20261103"));
	const auto BeforeGlassAudio=MakeResult(TEXT("ToonStory_HumanRoster_ToyPush_Decoy_20261104"));
	const auto BeforeTabletop=MakeResult(TEXT("ToonStory_GlassAudio_ItemVisuals_20261104"));
	const auto MainDecoyGround=MakeResult(TEXT("ToonStory_DecoyToyGround_20261104"));
	const auto BeforeLobbyReturnRetry=MakeResult(TEXT("ToonStory_Tabletop_GroundedDecoy_20261104"));
	const auto BeforeAchievements=MakeResult(TEXT("ToonStory_MotionSensorLight_20261122"));
	const auto BeforeIntegratedAchievements=MakeResult(TEXT("ToonStory_SteamAchievements_20261207"));
	auto Missing=Current;
	Missing.Session.SessionSettings.Remove(GameKey);
	Session->Search=MakeShared<FOnlineSessionSearch>();
	Session->Search->SearchState = EOnlineAsyncTaskState::Done;
	Session->Search->SearchResults={Old,ItemsOnly,MomOnly,BeforeLobbyEmotes,BeforeRemoteFeedback,BeforeWalkie,BeforeDecoy,BeforeHumanRoster,BeforeGlassAudio,BeforeTabletop,MainDecoyGround,BeforeLobbyReturnRetry,BeforeAchievements,BeforeMotionSensor,BeforeIntegratedAchievements,Missing,Current};
	Session->CurrentOperation=UTBSession::ESessionOperation::Finding;
	Session->Found(true);
	TestEqual(TEXT("Search exposes only matching build"),Session->Rooms.Num(),1);
	FString SelectedTag;
	if (Session->Results.Num()==1) Session->Results[0].Session.SessionSettings.Get(GameKey,SelectedTag);
	TestEqual(TEXT("Search retained the current build"),SelectedTag,BuildTag);
	for (const auto& Incompatible:{Old,ItemsOnly,MomOnly,BeforeLobbyEmotes,BeforeRemoteFeedback,BeforeWalkie,BeforeDecoy,BeforeHumanRoster,BeforeGlassAudio,BeforeTabletop,MainDecoyGround,BeforeLobbyReturnRetry,BeforeAchievements,BeforeMotionSensor,BeforeIntegratedAchievements,Missing})
	{
		Session->Status.Reset();
		Session->BeginJoin(Incompatible);
		TestTrue(TEXT("Join rechecks build before connecting"),Session->Status.Contains(TEXT("Room build mismatch")));
		TestFalse(TEXT("Rejected join stays idle"),Session->IsBusy());
		Session->Accepted(true,0,{},Incompatible);
		TestTrue(TEXT("Invitation rejects old or missing build"),Session->Status.Contains(TEXT("Invite build mismatch")));
		TestFalse(TEXT("Rejected invitation stays idle"),Session->IsBusy());
	}
	Session->Status=TEXT("No online connection in this test");
	Session->BeginJoin(Current);
	TestEqual(TEXT("Same-build join passes version guard"),Session->Status,FString(TEXT("No online connection in this test")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBSessionJoinCleanupTest, "ToonStory.Session.JoinCleanup",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBSessionJoinCleanupTest::RunTest(const FString&)
{
	// 入れなかったときに残ったセッションは、タイトルに留まったまま片付き、また作る・探す・入るができる。
	UWorld* World = nullptr;
	for (const auto& Context : GEngine->GetWorldContexts())
	{
		if (Context.WorldType == EWorldType::Game && Context.World()) World = Context.World();
	}
	if (!TestNotNull(TEXT("Game world"), World)) return false;
	auto* Session = World->GetGameInstance()->GetSubsystem<UTBSession>();
	if (!TestNotNull(TEXT("Session"), Session) || !TestTrue(TEXT("Online sessions"), Session->Acquire())) return false;
	if (Session->Sessions->GetNamedSession(NAME_GameSession) || Session->IsBusy())
	{
		AddInfo(TEXT("A real session is in use; skipped."));
		return true;
	}
	for (const bool bResolveFails : {false, true})
	{
		FOnlineSessionSettings Settings;
		Settings.bIsLANMatch = true;
		Settings.NumPublicConnections = 2;
		Session->Sessions->CreateSession(0, NAME_GameSession, Settings);
		if (!TestNotNull(TEXT("A local session remains"), Session->Sessions->GetNamedSession(NAME_GameSession))) return false;
		Session->CurrentOperation = UTBSession::ESessionOperation::Joining;
		if (bResolveFails)
		{
			Session->DropFailedJoin(TEXT("Could not resolve connection."));
		}
		else
		{
			Session->Joined(NAME_GameSession, EOnJoinSessionCompleteResult::UnknownError);
		}
		TestNull(TEXT("The leftover session is cleaned up"), Session->Sessions->GetNamedSession(NAME_GameSession));
		TestFalse(TEXT("Back to idle so rooms can be made or found"), Session->IsBusy());
	}
	return true;
}
#endif
