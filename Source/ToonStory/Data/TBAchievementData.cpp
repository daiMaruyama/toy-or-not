// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Data/TBAchievementData.h"

UTBAchievementData::UTBAchievementData()
{
	const auto AddMilestones = [this](ETBTeam Team, const TCHAR* Prefix)
	{
		for (const int32 Wins : {1, 10, 50, 100})
		{
			auto& Rule = WinMilestones.AddDefaulted_GetRef();
			Rule.Team = Team;
			Rule.Wins = Wins;
			Rule.SteamApiName = FString::Printf(TEXT("%s_%d"), Prefix, Wins);
		}
	};
	AddMilestones(ETBTeam::None, TEXT("ACH_WIN"));
	AddMilestones(ETBTeam::Human, TEXT("ACH_HUMAN_WIN"));
	AddMilestones(ETBTeam::Toy, TEXT("ACH_TOY_WIN"));
	SpecialApiNames = {
		{ETBAchievement::NoFreezeWin, TEXT("ACH_WIN_WITHOUT_FREEZE")},
		{ETBAchievement::NoBatteryHumanWin, TEXT("ACH_HUMAN_WIN_NO_BATTERY")},
		{ETBAchievement::BoxEscape, TEXT("ACH_ESCAPE_TOY_BOX")},
		{ETBAchievement::MomArrived, TEXT("ACH_MOM_ARRIVED")},
		{ETBAchievement::DriverEscape, TEXT("ACH_ESCAPE_AS_DRIVER")},
		{ETBAchievement::Taunted, TEXT("ACH_TOY_TAUNT")},
		{ETBAchievement::Taunt100Win, TEXT("ACH_WIN_WITH_100_TAUNTS")},
		{ETBAchievement::NoPersonalBatteryWin, TEXT("ACH_TOY_WIN_NO_PERSONAL_BATTERY")},
		{ETBAchievement::AllUnlockBatteriesWin, TEXT("ACH_WIN_ALL_UNLOCK_BATTERIES")},
		{ETBAchievement::Rescued, TEXT("ACH_RESCUE_TOY")},
		{ETBAchievement::LastToyRescue, TEXT("ACH_LAST_TOY_RESCUE")},
		{ETBAchievement::HumanWonAfterEscapePhase, TEXT("ACH_HUMAN_WIN_AFTER_ESCAPE_PHASE")},
		{ETBAchievement::MirrorFreeze, TEXT("ACH_MIRROR_FREEZE")},
	};
}
