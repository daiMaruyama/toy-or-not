// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "TBEditorAssets.h"
#include "Editor.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "Engine/Level.h"
#include "Engine/LevelStreaming.h"
#include "Engine/SkeletalMesh.h"
#include "GamePlay/TBBoxEscapeCourse.h"
#include "LevelUtils.h"
#include "Misc/MessageDialog.h"
#include "ScopedTransaction.h"
#include "Streaming/LevelStreamingDelegates.h"
#include "Subsystems/AssetEditorSubsystem.h"
#include "ToolMenus.h"

#define LOCTEXT_NAMESPACE "TBEditorTools"

namespace
{
	const FName OwnerName(TEXT("ToonStoryEditorTools"));
	FDelegateHandle StartupHandle;
	FDelegateHandle BoxRoomLoadHandle;

	void RestoreBoxRoomLocalSpace(UWorld* World, const ULevelStreaming* Stream, ULevel* Level,
	    ELevelStreamingState Previous, ELevelStreamingState Current)
	{
		if (!World || World->WorldType != EWorldType::PIE || Current != ELevelStreamingState::LoadedNotVisible ||
		    (Previous != ELevelStreamingState::Unloaded && Previous != ELevelStreamingState::Loading) ||
		    !Level || !Level->bAlreadyMovedActors || !Level->GetPackage()->HasAnyPackageFlags(PKG_NewlyCreated)) return;

		const FName RoomPackage = GetDefault<ATBBoxEscapeCourse>()->FinalSupportLevelPackage;
		if (FName(*UWorld::RemovePIEPrefix(Level->GetPackage()->GetName())) != RoomPackage) return;
		const ULevelStreaming* Source = FLevelUtils::FindStreamingLevel(GEditor->GetEditorWorldContext().World(), RoomPackage);
		if (!Source || !Source->GetLoadedLevel() || Source->LevelTransform.Equals(Stream->LevelTransform)) return;

		// DuplicateWorldForPIE copies the editor placement and bAlreadyMovedActors.
		// Restore local coordinates before AddToWorld applies the destination's placement.
		const FTransform ToLocal = Source->LevelTransform.Inverse();
		FLevelUtils::FApplyLevelTransformParams Params(Level, ToLocal);
		Params.bSetRelativeTransformDirectly = true;
		Params.bDoPostEditMove = false;
		FLevelUtils::ApplyLevelTransform(Params);
		Level->bAlreadyMovedActors = false;
	}

	void OpenAsset(const TCHAR* Path)
	{
		if (GEditor)
		{
			if (auto* Asset = LoadObject<UObject>(nullptr, Path))
			{
				GEditor->GetEditorSubsystem<UAssetEditorSubsystem>()->OpenEditorForAsset(Asset);
			}
		}
	}

	void BuildSelectedGrips()
	{
		TArray<USkeletalMesh*> Meshes;
		TArray<FAssetData> Selected;
		FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser").Get().GetSelectedAssets(Selected);
		for (const FAssetData& Asset : Selected)
		{
			if (auto* Mesh = Cast<USkeletalMesh>(Asset.GetAsset()))
			{
				Meshes.AddUnique(Mesh);
			}
		}
		if (Meshes.IsEmpty())
		{
			FMessageDialog::Open(EAppMsgType::Ok,
			                     LOCTEXT("SelectMesh", "Content BrowserでおもちゃのSkeletal Meshを選択してください。"));
			return;
		}
		const FScopedTransaction Transaction(LOCTEXT("GripTransaction", "おもちゃの持ち位置を作成"));
		int32 Count = 0;
		for (auto* Mesh : Meshes)
		{
			if (TBEditorAssets::BuildGripSocket(Mesh))
			{
				++Count;
			}
		}
		FMessageDialog::Open(
		    EAppMsgType::Ok,
		    FText::Format(LOCTEXT("GripResult",
		                          "{0}/{1}個のメッシュの持ち位置を更新しました。TB_CarryCenterと左右のTB_CarryLeft / "
		                          "TB_CarryRightをSkeletal Mesh "
		                          "Editorで位置を微調整して保存できます。Ctrl+"
		                          "Zで元に戻せます。\n対象にはspineまたはpelvisボーンが必要です。"),
		                  FText::AsNumber(Count), FText::AsNumber(Meshes.Num())));
	}

	void RegisterMenus()
	{
		FToolMenuOwnerScoped Owner(OwnerName);
		auto& Section = UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("ToonStory");
		Section.AddSubMenu(
		    "ToonStory", LOCTEXT("Menu", "ToonStory"), LOCTEXT("MenuTip", "ゲームの編集"),
		    FNewToolMenuDelegate::CreateLambda(
		        [](UToolMenu* Menu)
		        {
			        auto& Stages = Menu->AddSection("Stages", LOCTEXT("Stages", "ステージ編集"));
			        Stages.AddMenuEntry(
			            "ExpandedDemo", LOCTEXT("ExpandedDemo", "増築版Demoを開く"),
			            LOCTEXT("ExpandedDemoTip", "こども部屋と隠れ場所をレベルエディタで編集します。"), FSlateIcon(),
			            FUIAction(
			                FExecuteAction::CreateLambda(
			                    [] { OpenAsset(TEXT("/Game/Maps/TB_ToyWorldDemoExpanded.TB_ToyWorldDemoExpanded")); }),
			                FCanExecuteAction::CreateLambda([] { return GEditor && !GEditor->PlayWorld; })));
			        auto& Tools = Menu->AddSection("Editing", LOCTEXT("Editing", "キャラクター編集"));
			        Tools.AddMenuEntry(
			            "CharacterSettings", LOCTEXT("Character", "キャラクター設定を開く"),
			            LOCTEXT("CharacterTip", "Class Defaultsで速度とおもちゃの種類を編集します。"), FSlateIcon(),
			            FUIAction(FExecuteAction::CreateLambda(
			                [] { OpenAsset(TEXT("/Game/Characters/Toys/BP_ToyCharacter.BP_ToyCharacter")); })));
			        Tools.AddMenuEntry(
			            "HumanPose", LOCTEXT("Pose", "人間の補正アニメーションを開く"), FText::GetEmpty(), FSlateIcon(),
			            FUIAction(FExecuteAction::CreateLambda(
			                []
			                { OpenAsset(TEXT("/Game/Characters/ChildAnimation/ABP_TBHumanPose.ABP_TBHumanPose")); })));
			        Tools.AddMenuEntry(
			            "BuildGrip", LOCTEXT("Grip", "選択したおもちゃの持ち位置を作成"),
			            LOCTEXT("GripTip", "選択したSkeletal "
			                               "Meshに胴体中央と両手の接触点を作成・更新します。既存の手動調整は置き換わり"
			                               "ます。保存は手動です。"),
			            FSlateIcon(),
			            FUIAction(FExecuteAction::CreateStatic(&BuildSelectedGrips),
			                      FCanExecuteAction::CreateLambda([] { return GEditor && !GEditor->PlayWorld; })));
		        }));
	}
} // namespace

class FToonStoryEditorModule : public IModuleInterface
{
public:
	void StartupModule() override
	{
		BoxRoomLoadHandle = FLevelStreamingDelegates::OnLevelStreamingStateChanged.AddStatic(&RestoreBoxRoomLocalSpace);
		StartupHandle =
		    UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateStatic(&RegisterMenus));
	}
	void ShutdownModule() override
	{
		FLevelStreamingDelegates::OnLevelStreamingStateChanged.Remove(BoxRoomLoadHandle);
		UToolMenus::UnRegisterStartupCallback(StartupHandle);
		UToolMenus::UnregisterOwner(OwnerName);
	}
};
IMPLEMENT_MODULE(FToonStoryEditorModule, ToonStoryEditor)
#undef LOCTEXT_NAMESPACE
