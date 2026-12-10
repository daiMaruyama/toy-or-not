// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "UI/TBHudStagePicker.h"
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
	void SetPickerShown(UWidget* Widget, bool bShown, ESlateVisibility Visible = ESlateVisibility::SelfHitTestInvisible)
	{
		const ESlateVisibility Wanted = bShown ? Visible : ESlateVisibility::Collapsed;
		if (Widget->GetVisibility() != Wanted) Widget->SetVisibility(Wanted);
	}

	void SetPickerEnabled(UTBTitleChoice* Button, bool bEnabled)
	{
		if (Button->GetButton()->GetIsEnabled() != bEnabled) Button->SetIsEnabled(bEnabled);
	}

	// 選んでいる方の部品だけ出す。
	void SetPickerChosen(UTBTitleChoice* Plain, UTBTitleChoice* Chosen, bool bChosen, bool bEnabled)
	{
		SetPickerShown(Plain, !bChosen, ESlateVisibility::Visible);
		SetPickerShown(Chosen, bChosen, ESlateVisibility::Visible);
		SetPickerEnabled(Plain, bEnabled);
		SetPickerEnabled(Chosen, bEnabled);
	}
}

UTBHudStagePicker* UTBHudStagePicker::Create(APlayerController* Owner)
{
	const TCHAR* Path = TEXT("/Game/UI/Designer/WBP_HudStagePicker.WBP_HudStagePicker_C");
	UClass* WidgetClass = Owner ? LoadClass<UTBHudStagePicker>(nullptr, Path, nullptr, LOAD_Quiet | LOAD_NoWarn) : nullptr;
	if (Owner && !WidgetClass)
	{
		UE_LOG(LogToonStory, Error, TEXT("%s が読めないので、ステージ設定を出さない"), Path);
	}
	return WidgetClass ? CreateWidget<UTBHudStagePicker>(Owner, WidgetClass) : nullptr;
}

void UTBHudStagePicker::NativeOnInitialized()
{
	Super::NativeOnInitialized();
	bLayoutReady = RulesLabel && TimeLabel && TimeValue && LessTimeButton && MoreTimeButton && BatteriesLabel && BatteriesValue &&
	    FewerItemsButton && MoreItemsButton && TeamLabel && HumanButton && HumanChosenButton && ToyButton && ToyChosenButton &&
	    EitherButton && EitherChosenButton && NPCLabel && NPCOffButton && NPCOnButton && NPCRows && NPCHumansLabel &&
	    NPCHumansValue && FewerNPCHumansButton && MoreNPCHumansButton && NPCToysLabel && NPCToysValue && FewerNPCToysButton &&
	    MoreNPCToysButton && NPCFullHint && ChooseStageLabel && PreviewDemo && PreviewHouse && PreviewRandom && RandomHint &&
	    StageNameText && PreviousStageButton && NextStageButton && PageText && NoticeText && CancelButton && SaveButton;
	if (!bLayoutReady)
	{
		UE_LOG(LogToonStory, Error, TEXT("WBP_HudStagePicker に、BindWidget の部品が足りないので、ステージ設定を出さない"));
		SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	// 言語に追従する文字（TBText::Get）は、作ったときに 1 回入れるだけでよい。
	RulesLabel->SetText(TBText::Get(TEXT("Lobby.Rules")));
	TimeLabel->SetText(TBText::Get(TEXT("Stage.Time")));
	BatteriesLabel->SetText(TBText::Get(TEXT("Stage.Batteries")));
	TeamLabel->SetText(TBText::Get(TEXT("Canvas.ChooseTeam")));
	for (UTBTitleChoice* Button : {HumanButton.Get(), HumanChosenButton.Get()}) Button->SetCaption(TBText::Get(TEXT("Stage.Human")));
	for (UTBTitleChoice* Button : {ToyButton.Get(), ToyChosenButton.Get()}) Button->SetCaption(TBText::Get(TEXT("Stage.Toy")));
	for (UTBTitleChoice* Button : {EitherButton.Get(), EitherChosenButton.Get()}) Button->SetCaption(TBText::Get(TEXT("Canvas.Either")));
	NPCLabel->SetText(TBText::Get(TEXT("Stage.NPCs")));
	NPCOffButton->SetCaption(TBText::Get(TEXT("Lobby.NPCOff")));
	NPCOnButton->SetCaption(TBText::Get(TEXT("Lobby.NPCOn")));
	NPCHumansLabel->SetText(TBText::Get(TEXT("Stage.Human")));
	NPCToysLabel->SetText(TBText::Get(TEXT("Stage.Toy")));
	NPCFullHint->SetText(TBText::Get(TEXT("Stage.NPCFullHint")));
	ChooseStageLabel->SetText(TBText::Get(TEXT("Stage.ChooseStage")));
	RandomHint->SetText(TBText::Get(TEXT("Stage.RandomHint")));
	CancelButton->SetCaption(TBText::Get(TEXT("Stage.Cancel")));
	LessTimeButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::LessTimeClicked);
	MoreTimeButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::MoreTimeClicked);
	FewerItemsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::FewerItemsClicked);
	MoreItemsButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::MoreItemsClicked);
	HumanButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::HumanClicked);
	HumanChosenButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::HumanClicked);
	ToyButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ToyClicked);
	ToyChosenButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::ToyClicked);
	EitherButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::EitherClicked);
	EitherChosenButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::EitherClicked);
	NPCOffButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::NPCToggleClicked);
	NPCOnButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::NPCToggleClicked);
	FewerNPCHumansButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::FewerNPCHumansClicked);
	MoreNPCHumansButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::MoreNPCHumansClicked);
	FewerNPCToysButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::FewerNPCToysClicked);
	MoreNPCToysButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::MoreNPCToysClicked);
	PreviousStageButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::PreviousStageClicked);
	NextStageButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::NextStageClicked);
	CancelButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::CancelClicked);
	SaveButton->GetButton()->OnClicked.AddDynamic(this, &ThisClass::SaveClicked);
	for (UTBTitleChoice* Button : {LessTimeButton.Get(), MoreTimeButton.Get(), FewerItemsButton.Get(), MoreItemsButton.Get(),
	         HumanButton.Get(), HumanChosenButton.Get(), ToyButton.Get(), ToyChosenButton.Get(), EitherButton.Get(),
	         EitherChosenButton.Get(), NPCOffButton.Get(), NPCOnButton.Get(), FewerNPCHumansButton.Get(),
	         MoreNPCHumansButton.Get(), FewerNPCToysButton.Get(), MoreNPCToysButton.Get(), PreviousStageButton.Get(),
	         NextStageButton.Get(), CancelButton.Get(), SaveButton.Get()})
		Button->GetButton()->OnHovered.AddDynamic(this, &ThisClass::ButtonHovered);
	SetVisibility(ESlateVisibility::Collapsed);
}

void UTBHudStagePicker::Show(ATBHUD* InOwner, const FTBHudStageView& View)
{
	if (!bLayoutReady) return;
	Owner = InOwner;
	// 押せないときは、ボタンごとカーソルに反応させない。
	SetPickerShown(this, true, View.bInteractive ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::HitTestInvisible);
	if (!bShownOnce || Shown.Time != View.Time) TimeValue->SetText(FText::FromString(View.Time));
	for (UTBTitleChoice* Button : {LessTimeButton.Get(), MoreTimeButton.Get(), FewerItemsButton.Get(), MoreItemsButton.Get(),
	         FewerNPCHumansButton.Get(), MoreNPCHumansButton.Get(), FewerNPCToysButton.Get(), MoreNPCToysButton.Get(),
	         PreviousStageButton.Get(), NextStageButton.Get()})
		SetPickerShown(Button, View.bHost, ESlateVisibility::Visible);
	SetPickerEnabled(LessTimeButton, View.bHost && View.bLessTime);
	SetPickerEnabled(MoreTimeButton, View.bHost && View.bMoreTime);
	if (!bShownOnce || Shown.Batteries != View.Batteries) BatteriesValue->SetText(FText::FromString(View.Batteries));
	SetPickerEnabled(FewerItemsButton, View.bHost && View.bFewerItems);
	SetPickerEnabled(MoreItemsButton, View.bHost && View.bMoreItems);
	SetPickerChosen(HumanButton, HumanChosenButton, View.Preferred == 1, View.bTeamEnabled);
	SetPickerChosen(ToyButton, ToyChosenButton, View.Preferred == 2, View.bTeamEnabled);
	SetPickerChosen(EitherButton, EitherChosenButton, View.Preferred == 0, View.bTeamEnabled);
	SetPickerShown(NPCOffButton, View.bHost && !View.bNPCOn, ESlateVisibility::Visible);
	SetPickerShown(NPCOnButton, View.bHost && View.bNPCOn, ESlateVisibility::Visible);
	SetPickerEnabled(NPCOffButton, View.bNPCToggleEnabled);
	SetPickerEnabled(NPCOnButton, View.bNPCToggleEnabled);
	if (!bShownOnce || Shown.bHost != View.bHost || Shown.bNPCOn != View.bNPCOn)
		NPCLabel->SetText(View.bHost ? TBText::Get(TEXT("Stage.NPCs")) : FText::Format(
		    TBText::Get(TEXT("Stage.NPCReadOnly")), TBText::Get(View.bNPCOn ? TEXT("Options.On") : TEXT("Options.Off"))));
	SetPickerShown(NPCRows, View.bNPCOn);
	if (!bShownOnce || Shown.NPCHumans != View.NPCHumans) NPCHumansValue->SetText(FText::AsNumber(View.NPCHumans));
	if (!bShownOnce || Shown.NPCToys != View.NPCToys) NPCToysValue->SetText(FText::AsNumber(View.NPCToys));
	SetPickerEnabled(FewerNPCHumansButton, View.bHost && View.NPCHumans > 0);
	SetPickerEnabled(MoreNPCHumansButton, View.bHost && View.bCanAddNPC);
	SetPickerEnabled(FewerNPCToysButton, View.bHost && View.NPCToys > 0);
	SetPickerEnabled(MoreNPCToysButton, View.bHost && View.bCanAddNPC);
	SetPickerShown(NPCFullHint, View.bHost && !View.bNPCOn && !View.bCanAddNPC);
	const bool bShowStagePreview = View.Stage != TBLobbySettings::HouseStageId && View.Stage != TBLobbySettings::RandomStageId;
	if (PreviewDemoImage && (!bShownOnce || Shown.Stage != View.Stage))
	{
		if (bShowStagePreview) PreviewDemoImage->SetBrushFromSoftTexture(TBLobbySettings::StagePreview(View.Stage));
		else PreviewDemoImage->SetBrushFromTexture(nullptr);
	}
	SetPickerShown(PreviewDemo, bShowStagePreview);
	SetPickerShown(PreviewHouse, View.Stage == TBLobbySettings::HouseStageId);
	SetPickerShown(PreviewRandom, View.Stage == TBLobbySettings::RandomStageId);
	if (!bShownOnce || Shown.StageName != View.StageName) StageNameText->SetText(FText::FromString(View.StageName));
	if (!bShownOnce || Shown.Page != View.Page) PageText->SetText(FText::FromString(View.Page));
	SetPickerEnabled(PreviousStageButton, View.bHost);
	SetPickerEnabled(NextStageButton, View.bHost);
	SetPickerShown(NoticeText, !View.Notice.IsEmpty());
	if (!bShownOnce || Shown.Notice != View.Notice) NoticeText->SetText(FText::FromString(View.Notice));
	SetPickerShown(CancelButton, View.bHost, ESlateVisibility::Visible);
	if (!bShownOnce || Shown.bHost != View.bHost)
		SaveButton->SetCaption(TBText::Get(View.bHost ? TEXT("Stage.SaveAction") : TEXT("Keys.Close")));
	Shown = View;
	bShownOnce = true;
}

void UTBHudStagePicker::Hide()
{
	SetPickerShown(this, false);
}

void UTBHudStagePicker::Notify(FName Id) const
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxClick(Id);
}

void UTBHudStagePicker::LessTimeClicked() { Notify(TEXT("DraftLessTime")); }
void UTBHudStagePicker::MoreTimeClicked() { Notify(TEXT("DraftMoreTime")); }
void UTBHudStagePicker::FewerItemsClicked() { Notify(TEXT("DraftFewerItems")); }
void UTBHudStagePicker::MoreItemsClicked() { Notify(TEXT("DraftMoreItems")); }
void UTBHudStagePicker::HumanClicked() { Notify(TEXT("Child")); }
void UTBHudStagePicker::ToyClicked() { Notify(TEXT("Toy")); }
void UTBHudStagePicker::EitherClicked() { Notify(TEXT("Either")); }
void UTBHudStagePicker::NPCToggleClicked() { Notify(TEXT("ToggleDraftNPCs")); }
void UTBHudStagePicker::FewerNPCHumansClicked() { Notify(TEXT("DraftFewerNPCHumans")); }
void UTBHudStagePicker::MoreNPCHumansClicked() { Notify(TEXT("DraftMoreNPCHumans")); }
void UTBHudStagePicker::FewerNPCToysClicked() { Notify(TEXT("DraftFewerNPCToys")); }
void UTBHudStagePicker::MoreNPCToysClicked() { Notify(TEXT("DraftMoreNPCToys")); }
void UTBHudStagePicker::PreviousStageClicked() { Notify(TEXT("DraftPreviousStage")); }
void UTBHudStagePicker::NextStageClicked() { Notify(TEXT("DraftNextStage")); }
void UTBHudStagePicker::CancelClicked() { Notify(TEXT("CancelStage")); }
void UTBHudStagePicker::SaveClicked() { Notify(Shown.bHost ? TEXT("SaveStage") : TEXT("CancelStage")); }

void UTBHudStagePicker::ButtonHovered()
{
	if (auto* HUD = Owner.Get()) HUD->NotifyHitBoxBeginCursorOver(TEXT("Stage"));
}
