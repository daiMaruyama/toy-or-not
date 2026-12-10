// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Core/TBSteamAchievements.h"
#include "Data/TBAchievementData.h"
#include "Async/Async.h"
#include "Containers/Ticker.h"
#include "OnlineSubsystem.h"

#if WITH_TB_STEAM
THIRD_PARTY_INCLUDES_START
#include "steam/steam_api.h"
THIRD_PARTY_INCLUDES_END

struct FTBSteamStatsListener
{
	explicit FTBSteamStatsListener(UTBSteamAchievements* InOwner) : Owner(InOwner)
	{
		Stored.Register(this, &FTBSteamStatsListener::OnStored);
	}

	void OnStored(UserStatsStored_t* Result)
	{
		const auto* Settings = GetDefault<UTBAchievementSettings>();
		if (!Result || CGameID(Result->m_nGameID).AppID() != static_cast<AppId_t>(Settings->SteamAppId)) return;
		const bool bSuccess = Result->m_eResult == k_EResultOK;
		AsyncTask(ENamedThreads::GameThread, [Subsystem = Owner, bSuccess]
		{
			if (auto* Valid = Subsystem.Get()) Valid->OnStored(bSuccess);
		});
	}

	TWeakObjectPtr<UTBSteamAchievements> Owner;
	CCallbackManual<FTBSteamStatsListener, UserStatsStored_t> Stored;
};
#endif

void UTBSteamAchievements::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
#if WITH_TB_STEAM
	const auto* Settings = GetDefault<UTBAchievementSettings>();
	if (Settings->bEnableSteamWrites)
	{
		Data = Settings->Data.LoadSynchronous();
		if (!Data)
		{
			if (!Settings->Data.IsNull())
			{
				UE_LOG(LogTemp, Warning, TEXT("Steam achievement DataAsset could not be loaded."));
				return;
			}
			Data = NewObject<UTBAchievementData>(this);
		}
		TickHandle = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateUObject(this, &UTBSteamAchievements::Tick), 15.f);
	}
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
	if (!Data || !Grant.Id.IsValid() || Received.Contains(Grant.Id)) return;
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
	if (bInFlight || !Data) return true;
	const auto* Online = IOnlineSubsystem::Get();
	const auto* Settings = GetDefault<UTBAchievementSettings>();
	if (!Online || Online->GetSubsystemName() != FName(TEXT("STEAM")) || !SteamUser() ||
	    SteamUser()->GetSteamID().ConvertToUint64() != AccountId || !SteamUser()->BLoggedOn() ||
	    !SteamUtils() || SteamUtils()->GetAppID() != static_cast<AppId_t>(Settings->SteamAppId))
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
	// Validate the whole batch before touching Steam's in-memory state.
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
	if (!Listener) Listener = MakeShared<FTBSteamStatsListener>(this);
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
