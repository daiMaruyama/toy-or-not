// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Components/Button.h"
#include "Core/TBController.h"
#include "Core/TBGameHelpers.h"
#include "Core/TBGameState.h"
#include "Core/TBPlayerState.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "UI/TBHUD.h"
#include "UI/TBHudConfirm.h"
#include "UI/TBHudPlayers.h"

namespace
{
	// 参加者一覧（WBP）の動き。行は最大 8 つ。右側は種類ごとに、札（あなた・NPC）か「外す」ボタン。
	// 「外す」を押すと確認ダイアログに切り替わり、戻ると一覧が消える。
	class FHudPlayersCheck : public IAutomationLatentCommand
	{
	public:
		explicit FHudPlayersCheck(FAutomationTestBase* InTest) : Test(InTest) {}

		virtual bool Update() override
		{
			if (++Frames < 8) return false;
			Frames = 0;
			UWorld* World = nullptr;
			for (const auto& Context : GEngine->GetWorldContexts())
			{
				if (Context.WorldType == EWorldType::Game && Context.World()) World = Context.World();
			}
			auto* PC = World ? Cast<ATBController>(World->GetFirstPlayerController()) : nullptr;
			auto* HUD = PC ? Cast<ATBHUD>(PC->GetHUD()) : nullptr;
			const auto* State = World ? TB::GS(World) : nullptr;
			if (Step == 0 && (!HUD || !State || State->Phase != ETBPhase::Lobby || State->bTravelPending)) return false;
			if (!Test->TestNotNull(TEXT("HUD"), HUD) || !State) return Finish();
			auto Find = [&](UClass* Class) -> UUserWidget*
			{
				TArray<UUserWidget*> Found;
				UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Found, Class, true);
				return Found.IsEmpty() ? nullptr : Found[0];
			};
			auto* List = Cast<UTBHudPlayers>(Find(UTBHudPlayers::StaticClass()));
			auto* Dialog = Cast<UTBHudConfirm>(Find(UTBHudConfirm::StaticClass()));
			switch (Step)
			{
			case 0:
			{
				// 自分のほかに、人 5 人と NPC 4 人（合わせて 10 人。一覧は 8 行まで）。
				for (int32 Index = 0; Index < 9; ++Index)
				{
					auto* Member = World->SpawnActor<ATBPlayerState>();
					Member->SetPlayerName(FString::Printf(TEXT("Member %d"), Index));
					Member->SetIsABot(Index % 2 == 1);
					Member->SetPlayerId(200 + Index);
					Spawned.Add(Member);
				}
				HUD->NotifyHitBoxClick(TEXT("Players"));
				break;
			}
			case 1:
			{
				if (!Test->TestNotNull(TEXT("Players list widget"), List)) return Finish();
				Test->TestTrue(TEXT("The list is shown"), List->IsVisible());
				Test->TestEqual(TEXT("The list stops at 8 rows"), List->GetRowCount(), 8);
				int32 Removable = 0, ExpectedRemovable = 0, Rows = 0;
				for (APlayerState* Player : State->PlayerArray)
				{
					if (!Player || Rows++ >= 8) continue;
					if (Player != PC->PlayerState && !Player->IsABot()) ++ExpectedRemovable;
				}
				for (int32 Index = 0; Index < List->GetRowCount(); ++Index)
				{
					if (const auto* Row = List->GetRow(Index)) Removable += Row->IsRemoveShown() ? 1 : 0;
				}
				Test->TestEqual(TEXT("Only other people get the remove button"), Removable, ExpectedRemovable);
				Test->TestNotNull(TEXT("Back button"), List->GetBackButton());
				Test->TestTrue(TEXT("The confirmation is not shown yet"), !Dialog || !Dialog->IsVisible());
				// 最初に「外す」が出ている行を押す。
				for (int32 Index = 0; Index < List->GetRowCount(); ++Index)
				{
					const auto* Row = List->GetRow(Index);
					if (Row && Row->IsRemoveShown())
					{
						Row->GetRemoveButton()->OnClicked.Broadcast();
						break;
					}
				}
				break;
			}
			case 2:
				Test->TestTrue(TEXT("Pressing remove opens the confirmation"), Dialog && Dialog->IsVisible());
				Test->TestTrue(TEXT("The list gives way to the confirmation"), !List || !List->IsVisible());
				HUD->NotifyHitBoxClick(TEXT("CancelKick"));
				break;
			case 3:
				// ロビーでは、確認をやめると、一覧には戻らず、どちらも消える。
				Test->TestTrue(TEXT("Cancelling hides the confirmation"), !Dialog || !Dialog->IsVisible());
				Test->TestTrue(TEXT("The list is not shown in the lobby afterwards"), !List || !List->IsVisible());
				return Finish();
			}
			++Step;
			return false;
		}

	private:
		bool Finish()
		{
			for (const TWeakObjectPtr<AActor>& Member : Spawned)
			{
				if (AActor* Actor = Member.Get()) Actor->Destroy();
			}
			return true;
		}

		FAutomationTestBase* Test;
		TArray<TWeakObjectPtr<AActor>> Spawned;
		int32 Frames = 0;
		int32 Step = 0;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHudPlayersTest, "ToonStory.UI.HudPlayers",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBHudPlayersTest::RunTest(const FString& Parameters)
{
	ADD_LATENT_AUTOMATION_COMMAND(FHudPlayersCheck(this));
	return true;
}
#endif
