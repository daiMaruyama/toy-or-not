// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Core/TBSteamAchievements.h"
#include "Data/TBAchievementData.h"
#include "Data/TBDataSettings.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "Misc/ConfigCacheIni.h"
#include "OnlineSubsystem.h"

#if WITH_TB_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

struct FTBSteamStatsListener
{
	explicit FTBSteamStatsListener(UTBSteamAchievements* InOwner, AppId_t InAppId) : Owner(InOwner), AppId(InAppId)
	{
		Stored.Register(this, &FTBSteamStatsListener::OnStored);
	}

	void OnStored(UserStatsStored_t* Result)
	{
		if (!Result || CGameID(Result->m_nGameID).AppID() != AppId) return;
		const bool bSuccess = Result->m_eResult == k_EResultOK;
		AsyncTask(ENamedThreads::GameThread, [Subsystem = Owner, bSuccess]
		{
			if (auto* Valid = Subsystem.Get()) Valid->OnStored(bSuccess);
		});
	}

	TWeakObjectPtr<UTBSteamAchievements> Owner;
	const AppId_t AppId;
	CCallbackManual<FTBSteamStatsListener, UserStatsStored_t> Stored;
};
#endif

void UTBSteamAchievements::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if WITH_TB_STEAM
	if (!GetDefault<UTBAchievementSettings>()->bEnableSteamWrites || !UTBDataSettings::GetAchievementData()) return;
	if (!GConfig->GetInt(TEXT("OnlineSubsystemSteam"), TEXT("SteamDevAppId"), ConfiguredAppId, GEngineIni) ||
	    ConfiguredAppId <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("SteamDevAppId が未設定または無効のため、Steam実績の書き込みを無効にしました。"));
		return;
	}
	TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTBSteamAchievements::Tick), 15.f);
#endif
}

void UTBSteamAchievements::Deinitialize()
{
	FTSTicker::RemoveTicker(TickHandle);
	Listener.Reset();
	Super::Deinitialize();
}

void UTBSteamAchievements::Enqueue(const FTBAchievementGrant& Grant)
{
#if WITH_TB_STEAM
	if (!TickHandle.IsValid() || !Grant.Id.IsValid() || Received.Contains(Grant.Id)) return;
	const auto* Data = UTBDataSettings::GetAchievementData();
	if (!Data) return;
	const auto* Online = IOnlineSubsystem::Get();
	if (!Online || Online->GetSubsystemName() != FName(TEXT("STEAM")) || !SteamUser()) return;
	const CSteamID User = SteamUser()->GetSteamID();
	if (!User.IsValid() || (AccountId && AccountId != User.ConvertToUint64())) return;
	AccountId = User.ConvertToUint64();
	Received.Add(Grant.Id);
	if (Grant.WinningTeam == ETBTeam::Human) ++Pending.HumanWins;
	if (Grant.WinningTeam == ETBTeam::Toy) ++Pending.ToyWins;
	for (const auto Achievement : Grant.Specials)
	{
		if (const FString* Name = Data->SpecialApiNames.Find(Achievement); Name && !Name->IsEmpty())
			Pending.Unlocks.AddUnique(*Name);
	}
#endif
}

bool UTBSteamAchievements::Tick(float DeltaSeconds)
{
#if WITH_TB_STEAM
	if (bInFlight) return true;
	const auto* Data = UTBDataSettings::GetAchievementData();
	if (!Data) return true;
	const auto* Online = IOnlineSubsystem::Get();
	if (!Online || Online->GetSubsystemName() != FName(TEXT("STEAM")) || !SteamUser() ||
	    SteamUser()->GetSteamID().ConvertToUint64() != AccountId || !SteamUser()->BLoggedOn() ||
	    !SteamUtils() || SteamUtils()->GetAppID() != static_cast<AppId_t>(ConfiguredAppId))
		return true;
	auto* Stats = SteamUserStats();
	if (!Stats) return true;
	if (!bHasBatch)
	{
		if (Pending.HumanWins == 0 && Pending.ToyWins == 0 && Pending.Unlocks.IsEmpty()) return true;
		HumanTarget = ToyTarget = INDEX_NONE;
		if (Pending.HumanWins || Pending.ToyWins)
		{
			int32 Human = 0, Toy = 0;
			if (Data->HumanWinsStat.IsEmpty() || Data->ToyWinsStat.IsEmpty() ||
			    !Stats->GetStat(TCHAR_TO_UTF8(*Data->HumanWinsStat), &Human) ||
			    !Stats->GetStat(TCHAR_TO_UTF8(*Data->ToyWinsStat), &Toy)) return true;
			HumanTarget = static_cast<int32>(FMath::Min<int64>(MAX_int32, int64(Human) + Pending.HumanWins));
			ToyTarget = static_cast<int32>(FMath::Min<int64>(MAX_int32, int64(Toy) + Pending.ToyWins));
		}
		Sending = MoveTemp(Pending);
		Pending = {};
		bHasBatch = true;
		if (HumanTarget != INDEX_NONE)
		{
			for (const auto& Rule : Data->WinMilestones)
			{
				const int64 Total = Rule.Team == ETBTeam::Human ? HumanTarget :
				    Rule.Team == ETBTeam::Toy ? ToyTarget : int64(HumanTarget) + ToyTarget;
				if (Rule.Wins > 0 && Total >= Rule.Wins && !Rule.SteamApiName.IsEmpty())
					Sending.Unlocks.AddUnique(Rule.SteamApiName);
			}
		}
	}
	// Steamのメモリ内の記録を更新する前に、送信する実績がすべて利用できるか確かめる。
	for (const FString& Name : Sending.Unlocks)
	{
		bool bUnlocked = false;
		if (!Stats->GetAchievement(TCHAR_TO_UTF8(*Name), &bUnlocked)) return true;
	}
	const auto ApplyTarget = [Stats](const FString& Name, int32 Target)
	{
		int32 Current = 0;
		return Stats->GetStat(TCHAR_TO_UTF8(*Name), &Current) &&
		    (Current >= Target || Stats->SetStat(TCHAR_TO_UTF8(*Name), Target));
	};
	if (HumanTarget != INDEX_NONE && (!ApplyTarget(Data->HumanWinsStat, HumanTarget) ||
	    !ApplyTarget(Data->ToyWinsStat, ToyTarget))) return true;
	for (const FString& Name : Sending.Unlocks)
	{
		if (!Stats->SetAchievement(TCHAR_TO_UTF8(*Name))) return true;
	}
	if (!Listener) Listener = MakeShared<FTBSteamStatsListener>(this, static_cast<AppId_t>(ConfiguredAppId));
	bInFlight = Stats->StoreStats();
#endif
	return true;
}

void UTBSteamAchievements::OnStored(bool bSuccess)
{
	if (!bInFlight) return;
	bInFlight = false;
	if (bSuccess)
	{
		bHasBatch = false;
		Sending = {};
	}
}
