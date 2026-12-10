// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"
#if WITH_DEV_AUTOMATION_TESTS
#include "GamePlay/TBRoundAchievements.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBAchievementRulesTest, "ToonStory.Achievements.RoundRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FTBAchievementRulesTest::RunTest(const FString&)
{
	using namespace TBAchievementRules;
	TestTrue(TEXT("All required batteries belong to the player at the threshold"),
	    IsUnlockBatteryPickup(false, 5, 5, 5));
	TestFalse(TEXT("A teammate contributed"), IsUnlockBatteryPickup(false, 5, 4, 5));
	TestFalse(TEXT("Cannot qualify before the threshold"), IsUnlockBatteryPickup(false, 4, 4, 5));
	TestFalse(TEXT("Later pickups cannot qualify even during ignition"), IsUnlockBatteryPickup(false, 6, 5, 5));
	TestFalse(TEXT("Cannot qualify after unlocking the vehicle"), IsUnlockBatteryPickup(true, 5, 5, 5));
	TestFalse(TEXT("Zero required batteries cannot qualify"), IsUnlockBatteryPickup(false, 0, 0, 0));

	const auto Human = WinSpecials(ETBTeam::Human, 0, 0, false, false, 100, false);
	TestEqual(TEXT("Human win without collected batteries gives only the human battery achievement"), Human.Num(), 1);
	TestTrue(TEXT("No batteries collected"), Human.Contains(ETBAchievement::NoBatteryHumanWin));
	const auto LateHuman = WinSpecials(ETBTeam::Human, 5, 0, true, false, 0, false);
	TestEqual(TEXT("Human win in the escape phase can contain only the escape-phase achievement"), LateHuman.Num(), 1);
	TestTrue(TEXT("Human won after escape phase began"), LateHuman.Contains(ETBAchievement::HumanWonAfterEscapePhase));

	const auto Toy = WinSpecials(ETBTeam::Toy, 5, 0, true, false, 99, false);
	TestEqual(TEXT("Toy can win without freezing or collecting batteries"), Toy.Num(), 2);
	TestTrue(TEXT("Toy never froze"), Toy.Contains(ETBAchievement::NoFreezeWin));
	TestTrue(TEXT("Toy collected no batteries"), Toy.Contains(ETBAchievement::NoPersonalBatteryWin));
	TestFalse(TEXT("99 taunts are insufficient"), Toy.Contains(ETBAchievement::Taunt100Win));
	const auto Collector = WinSpecials(ETBTeam::Toy, 6, 6, true, true, 100, true);
	TestEqual(TEXT("Collector who froze gets only taunt and battery achievements"), Collector.Num(), 2);
	TestTrue(TEXT("100 taunts qualify"), Collector.Contains(ETBAchievement::Taunt100Win));
	TestTrue(TEXT("Extra batteries do not undo the earlier qualification"),
	    Collector.Contains(ETBAchievement::AllUnlockBatteriesWin));
	TestTrue(TEXT("No winner team has no win achievements"),
	    WinSpecials(ETBTeam::None, 0, 0, false, false, 100, false).IsEmpty());
	return true;
}
#endif
