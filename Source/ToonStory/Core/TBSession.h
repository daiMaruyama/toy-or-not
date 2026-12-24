// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "OnlineSessionSettings.h"
#include "Engine/EngineBaseTypes.h"
#include "TimerManager.h"
#include "Containers/Ticker.h"
#include "Data/TBTypes.h"
#include "Core/TBGameState.h"
#include "TBSession.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FTBSessionChanged);
class UNetDriver;

/** 部屋の作成・検索・参加・退出を管理する。非同期操作は同時に1つだけ実行する。 */
UCLASS()
class TOONSTORY_API UTBSession : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	UFUNCTION(BlueprintCallable)
	void Activate();
	UFUNCTION(BlueprintCallable)
	void Host();
	UFUNCTION(BlueprintCallable)
	void Find();
	UFUNCTION(BlueprintCallable)
	void Join(int32 Index);
	UFUNCTION(BlueprintCallable)
	void Leave();
	bool CanCancelMigration() const;
	void CancelMigration();
	void RoomClosed();
	void Kicked();
	// 現在のPhaseに合わせ、検索・招待からの参加を開閉する（サーバー専用）。
	void RefreshLobbyAvailability();
	UFUNCTION(BlueprintPure)
	bool IsBusy() const
	{
		return CurrentOperation != ESessionOperation::Idle || Migration.IsSet();
	}
	UPROPERTY(BlueprintReadOnly)
	FString Status = TEXT("Create a room or find friends to begin.");
	UPROPERTY(BlueprintReadOnly)
	TArray<FString> Rooms;
	// Rebuild display copy from the same filtered result index used by Join, in the current language.
	UFUNCTION(BlueprintPure)
	FText GetRoomLabel(int32 Index) const;
	FString GetCurrentRoomOwner() const;
	UPROPERTY(BlueprintAssignable)
	FTBSessionChanged Changed;

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FTBOfflineReturnTest;
	friend class FTBSessionBuildCompatibilityTest;
	friend class FTBHostMigrationTest;
	friend class FTBMigrationRecoveryTest;
	friend class FTBMigrationCancelTest;
	friend class FTBTitleMigrationCancelTest;
	friend class FTBSessionJoinCleanupTest;
	friend class FTBUILocalizationRoomsTest;
#endif
	enum class ESessionOperation : uint8
	{
		Idle,
		Creating,
		Finding,
		Joining,
		Closing,
		// 入れなかったセッションを、タイトルに留まったまま片付けている
		Dropping
	};
	ESessionOperation CurrentOperation = ESessionOperation::Idle;
	struct FMigration
	{
		FString Ticket;
		FString SteamOwner;
		FString PreviousRoom;
		FString PreviousSteamOwner;
		TArray<FTBHostCandidate> Candidates;
		TSet<int32> Withdrawn;
		int32 LocalIndex = INDEX_NONE;
		int32 HostIndex = 0;
		double HostNotBefore = 0;
		bool ApplyWithdrawals(const TArray<FOnlineSessionSearchResult>& Results);
		int32 MissingLANSearches = 0;
		FTBSettings Rules;
		int32 Stage = 0;
		ETBTeam Preference = ETBTeam::None;
		bool bHost = false;
		bool bTraveling = false;
		double Deadline = 0;
		double NextAttempt = 0;
		double OwnerCheckDeadline = 0;
		bool Matches(const FOnlineSessionSearchResult& Result) const;
		bool VerifyOwner(const FNamedOnlineSession* Room) const;
	};
	TOptional<FMigration> Migration;
	TMap<FName, double> WithdrawalNotices;
	void PublishWithdrawal(const FMigration& Plan);
	void ExpireWithdrawals(double Now);
	void CaptureMigration();
	bool CheckSteamDeparture(double Now, const FString& Owner);
	bool RetryMigrationJoin();
	void TickMigration();
	void FinishMigrationSearch(bool bSucceeded);
	void RestoreMigratedLobby();
	void StartHost();
	void StartSearch();
	void StartLeaving();
	IOnlineSessionPtr Sessions;
	TSharedPtr<FOnlineSessionSearch> Search;
	TArray<FOnlineSessionSearchResult> Results;
	// 登録した完了通知を、終了時に解除するための識別子。
	FDelegateHandle CreateSessionHandle, FindSessionsHandle, JoinSessionHandle, DestroySessionHandle,
	    InviteAcceptedHandle, NetworkFailureHandle, TravelFailureHandle, UpdateSessionHandle;
	FTimerHandle CloseTimer;
	FDelegateHandle MapLoadedHandle;
	bool bReturningOffline = false;
	FTSTicker::FDelegateHandle OfflineReturnWatch;
	double OfflineReturnDeadline = 0;
	bool bOfflineReturnFailurePending = false;
	TWeakObjectPtr<UWorld> OfflineReturnFailureWorld;
	bool TickOfflineReturn(float DeltaSeconds);
	void StopOfflineReturnWatch();
	void FailOfflineReturn(const FString& Reason, UWorld* FailedWorld = nullptr);
	void OfflineMapLoaded(UWorld* World);
	bool bRoomClosed = false;
	bool bKicked = false;
	FString DisconnectReason;
	TWeakObjectPtr<UWorld> TravelRecoveryWorld;
	FDelegateHandle EndFrameHandle;
	void FinishTravelRecovery();
	FTimerHandle LobbyUpdateTimer;
	bool bLobbyUpdateInFlight = false;
	bool bUpdatingLobbyOpen = false;
	void LobbyUpdated(FName Name, bool bSucceeded);
	bool Acquire();
	// チャットの履歴は部屋ごと。作る・入るときに前の部屋の分を消す。
	void ClearChat();
	void Message(const FString& Text, bool bError = false);
	void Created(FName Name, bool bSucceeded);
	void Found(bool bSucceeded);
	void Joined(FName Name, EOnJoinSessionCompleteResult::Type Result);
	void Destroyed(FName Name, bool bSucceeded);
	void DropFailedJoin(const FString& Text);
	void Accepted(bool bSucceeded, int32 LocalUser, TSharedPtr<const FUniqueNetId> Id,
	              const FOnlineSessionSearchResult& Result);
	void BeginJoin(const FOnlineSessionSearchResult& Result);
	void NetworkFailed(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
	void TravelFailed(UWorld* World, ETravelFailure::Type Type, const FString& Error);
	void ReturnOffline();
};
