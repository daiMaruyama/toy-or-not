// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudLobby.h"
#include "ToonStory.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Core/TBLobbySettings.h"
#include "GameFramework/PlayerController.h"
#include "UI/TBHUD.h"
#include "UI/TBTitleChoice.h"
#include "UI/TBUIText.h"

namespace
{
	void SetLobbyShown(UWidget* Widget, bool bShown, ESlateVisibility Visible = ESlateVisibility::SelfHitTestInvisible)
	{
		const ESlateVisibility Wanted = bShown ? Visible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}

	void SetLobbyText(UTextBlock* Text, const FString& Value)
	{
		Text->SetText(FText::FromString(Value));
	}

	void SetLobbyEnabled(UTBTitleChoice* Button, bool bEnabled)
	{
		if (Button->GetButton()->GetIsEnabled() != bEnabled) Button->SetIsEnabled(bEnabled);
	}
}

UTBHudLobby* UTBHudLobby::Create(APlayerController* Owner)
{
	const TCHAR* Path = ClassPath;
	UClass* WidgetClass = Owner ? LoadClass<UTBHudLobby>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、ロビーを出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudLobby>(Owner, WidgetClass) : nullptr;
}

void UTBHudLobby::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = LobbyHeading && LobbyTitle && StageHeading && StageTitle && OptionsButton && PlayersButton && LeaveButton &&
	    LobbyBody && NamePlate && YouText && NameText && StageLabel && PreviewDemo && PreviewHouse && PreviewRandom &&
	    RandomHint && StageNameText && TimeLabel && TimeValue && BatteriesLabel && BatteriesValue && NPCLabel && NPCValue &&
	    SettingsButton && ReadyLabel && ReadyDotOn && ReadyDotOff && ReadyCount && ReadyButton && UnreadyButton &&
	    StartButton && ReadyKeyText && StartKeyCap && StartKeyText && NoticePanel && NoticeText;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudLobby に、BindWidget の部品が足りないので、ロビーを出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 言語に追従する文字（TBText::Get）は、作ったときに 1 回入れるだけでよい。
	LobbyTitle->SetText(TBText::Get(TEXT("Keys.Lobby")));
	StageTitle->SetText(TBText::Get(TEXT("Stage.Title")));
	OptionsButton->SetCaption(TBText::Get(TEXT("Stage.Options")));
	PlayersButton->SetCaption(TBText::Get(TEXT("Lobby.Players")));
	LeaveButton->SetCaption(TBText::Get(TEXT("Stage.Leave")));
	YouText->SetText(TBText::Get(TEXT("Root.Common.You")));
	StageLabel->SetText(TBText::Get(TEXT("Stage.Stage")));
	RandomHint->SetText(TBText::Get(TEXT("Stage.RandomHint")));
	TimeLabel->SetText(TBText::Get(TEXT("Stage.Time")));
	BatteriesLabel->SetText(TBText::Get(TEXT("Stage.Batteries")));
	NPCLabel->SetText(TBText::Get(TEXT("Lobby.NPC")));
	SettingsButton->SetCaption(TBText::Get(TEXT("Lobby.StageRules")));
	ReadyLabel->SetText(TBText::Get(TEXT("Keys.Action.Lobby_Ready")));
	ReadyButton->SetCaption(TBText::Get(TEXT("Canvas.Ready")));
	StartButton->SetCaption(TBText::Get(TEXT("Canvas.Start")));
	UnreadyButton->SetCaption(TBText::Get(TEXT("Canvas.Unready")));
	OptionsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::OptionsClicked);
	PlayersButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::PlayersClicked);
	LeaveButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::LeaveClicked);
	SettingsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::SettingsClicked);
	ReadyButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ReadyClicked);
	UnreadyButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ReadyClicked);
	StartButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::StartClicked);
	for (UTBTitleChoice* Button : {OptionsButton.Get(), PlayersButton.Get(), LeaveButton.Get(), SettingsButton.Get(),
	         ReadyButton.Get(), UnreadyButton.Get(), StartButton.Get()})
		Button->GetButton()->OnHovered.AddDynamic(this, &ThisClass::ButtonHovered);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudLobby::Show(ATBHUD* InOwner, const FTBHudLobbyView& View)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	// 押せないときは、ボタンごとカーソルに反応させない。
	SetLobbyShown(this, true, View.bInteractive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
	SetLobbyShown(LobbyHeading, !View.bStageOpen);
	SetLobbyShown(StageHeading, View.bStageOpen);
	SetLobbyEnabled(OptionsButton, View.bAvailable);
	SetLobbyEnabled(PlayersButton, View.bAvailable);
	SetLobbyEnabled(LeaveButton, View.bAvailable);
	SetLobbyShown(LobbyBody, !View.bStageOpen);
	if (View.bStageOpen) return;

	SetLobbyShown(NamePlate, !View.PlayerName.IsEmpty());
	if (!bShownOnce || Shown.PlayerName != View.PlayerName) SetLobbyText(NameText, View.PlayerName);
	const bool bShowStagePreview = View.Stage != TBLobbySettings::HouseStageId && View.Stage != TBLobbySettings::RandomStageId;
	if (PreviewDemoImage && (!bShownOnce || Shown.Stage != View.Stage))
	{
		if (bShowStagePreview) PreviewDemoImage->SetBrushFromSoftTexture(TBLobbySettings::StagePreview(View.Stage));
		else PreviewDemoImage->SetBrushFromTexture(nullptr);
	}
	SetLobbyShown(PreviewDemo, bShowStagePreview);
	SetLobbyShown(PreviewHouse, View.Stage == TBLobbySettings::HouseStageId);
	SetLobbyShown(PreviewRandom, View.Stage == TBLobbySettings::RandomStageId);
	if (!bShownOnce || Shown.StageName != View.StageName) SetLobbyText(StageNameText, View.StageName);
	if (!bShownOnce || Shown.Time != View.Time) SetLobbyText(TimeValue, View.Time);
	if (!bShownOnce || Shown.Batteries != View.Batteries) SetLobbyText(BatteriesValue, View.Batteries);
	if (!bShownOnce || Shown.NPCs != View.NPCs) SetLobbyText(NPCValue, View.NPCs);
	SetLobbyEnabled(SettingsButton, View.bAvailable);
	SetLobbyShown(ReadyDotOn, View.bLocalReady);
	SetLobbyShown(ReadyDotOff, !View.bLocalReady);
	if (!bShownOnce || Shown.Ready != View.Ready || Shown.Players != View.Players)
		ReadyCount->SetText(FText::Format(TBText::Get(TEXT("Stage.RoomPlayers")), View.Ready, View.Players));
	SetLobbyShown(ReadyButton, !View.bLocalReady, ESlateVisibility::Visible);
	SetLobbyShown(UnreadyButton, View.bLocalReady, ESlateVisibility::Visible);
	SetLobbyEnabled(ReadyButton, View.bAvailable && View.bHasLocal);
	SetLobbyEnabled(UnreadyButton, View.bAvailable && View.bHasLocal);
	SetLobbyShown(StartButton, View.bHost, ESlateVisibility::Visible);
	SetLobbyEnabled(StartButton, View.bCanStart);
	if (!bShownOnce || Shown.bGamepad != View.bGamepad || Shown.ReadyKey != View.ReadyKey)
		ReadyCap.Set(ReadyKeyText, View.ReadyKey, View.bGamepad);
	if (!bShownOnce || Shown.bGamepad != View.bGamepad || Shown.StartKey != View.StartKey)
		StartCap.Set(StartKeyText, View.StartKey, View.bGamepad);
	SetLobbyShown(StartKeyCap, View.bHost);
	StartKeyCap->SetRenderOpacity(View.bCanStart ? 1.f : .45f);
	SetLobbyShown(NoticePanel, !View.Notice.IsEmpty());
	if (!bShownOnce || Shown.Notice != View.Notice) SetLobbyText(NoticeText, View.Notice);
	Shown = View;
	bShownOnce = true;
}

void UTBHudLobby::Hide()
{
	SetLobbyShown(this, false);
}

void UTBHudLobby::Notify(FName Id) const
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(Id);
}

void UTBHudLobby::OptionsClicked() { Notify(TEXT("OpenOptions")); }
void UTBHudLobby::PlayersClicked() { Notify(TEXT("Players")); }
void UTBHudLobby::LeaveClicked() { Notify(TEXT("Leave")); }
void UTBHudLobby::SettingsClicked() { Notify(TEXT("OpenSettings")); }
void UTBHudLobby::ReadyClicked() { Notify(TEXT("Ready")); }
void UTBHudLobby::StartClicked() { Notify(TEXT("Start")); }

void UTBHudLobby::ButtonHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(TEXT("Lobby"));
}
