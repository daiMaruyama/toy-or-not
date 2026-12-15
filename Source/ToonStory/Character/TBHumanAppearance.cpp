// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBHumanAppearance.h"
#include "TBCharacter.h"
#include "TBHumanPose.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Core/TBLobbyArrivalGate.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"

UClass* FTBHumanAppearance::ResolveLook(ATBCharacter& Body, const TSoftClassPtr<AActor>& Wanted)
{
	auto* Gate = Body.GetGameInstance() ? Body.GetGameInstance()->GetSubsystem<UTBLobbyArrivalGate>() : nullptr;
	if (Gate && Gate->IsHeld())
	{
		// 止められている間は素材だけ非同期で読み、付けるのは許されてから。
		if (!Wanted.IsNull() && !Wanted.Get() && LookLoadPath != Wanted.ToSoftObjectPath())
		{
			LookLoadPath = Wanted.ToSoftObjectPath();
			LookLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(LookLoadPath);
		}
		if (!ArrivalGateHandle.IsValid())
			ArrivalGateHandle = Gate->OnReleased.AddWeakLambda(&Body, [this, Character = &Body]()
			{
				ArrivalGateHandle.Reset();
				Character->ApplyState();
			});
		return Body.HumanVisual->GetChildActorClass();
	}
	UClass* Look = Wanted.LoadSynchronous();
	LookLoad.Reset();
	LookLoadPath.Reset();
	return Look;
}

void FTBHumanAppearance::ReplaceModel(ATBCharacter& Body, UClass* Look, bool bHasChildMesh)
{
	Body.HumanVisual->SetChildActorClass(Look);
	if (AActor* Assembly = Body.HumanVisual->GetChildActor())
		ConfigureAssembly(Body, Assembly, bHasChildMesh);
}

void FTBHumanAppearance::UpdateVisibility(ATBCharacter& Body, bool bToy, bool bHasChildMesh)
{
	if (auto* Assembly = Body.HumanVisual->GetChildActor())
		for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Assembly))
			Part->SetOwnerNoSee(Body.IsHuman() && !Body.IsCelebrating());
	const bool bUseFallbackHumanMesh = !bToy && bHasChildMesh && !Body.HumanVisual->GetChildActor();
	if (!bToy && bHasChildMesh) Body.GetMesh()->SetVisibility(bUseFallbackHumanMesh);
	Body.GetMesh()->SetCastHiddenShadow(bUseFallbackHumanMesh);
}

void FTBHumanAppearance::ConfigureAssembly(ATBCharacter& Body, AActor* Assembly, bool bHasChildMesh)
{
	Assembly->SetOwner(&Body);
	Assembly->SetActorEnableCollision(false);
	TInlineComponentArray<UPrimitiveComponent*> Parts(Assembly);
	for (auto* Part : Parts)
	{
		// MetaHuman's Hair component inherits the face-only bounds by default.
		// Use its own groom bounds so hair outside the face is not culled at view edges.
		if (Part->GetFName() == TEXT("Hair"))
		{
			// OwnerNoSee hides this groom in first person. Keep its shadow resources
			// updated so secondary views (mirrors/TV) still render the scalp hair.
			Part->SetCastHiddenShadow(true);
			Part->bUseAttachParentBound = false;
			Part->SetBoundsScale(1.2f);
			Part->UpdateBounds();
		}
		auto* Skinned = Cast<USkeletalMeshComponent>(Part);
		// The player's camera hides their outfit with OwnerNoSee. Its visible meshes
		// still cast the walking silhouette on the floor in first person.
		if (Skinned && Skinned->CastShadow && Skinned->IsVisible() && !Skinned->bHiddenInGame)
			Skinned->SetCastHiddenShadow(true);
		if (Skinned && Skinned->GetFName() == TEXT("Face"))
		{
			// The entrance camera sees the back of the head. Groom bindings still
			// need current face bones when the face itself is occluded or offscreen.
			Skinned->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Skinned->bEnableUpdateRateOptimizations = false;
		}
		if (Skinned && Skinned->GetSkeletalMeshAsset() && bHasChildMesh && Skinned->GetName().Equals(TEXT("Body"), ESearchCase::IgnoreCase))
		{
			// Clothing follows this hidden/occluded body. Its bones must update even
			// when only the garment (or a TV capture) is visible.
			Skinned->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
			Skinned->AddTickPrerequisiteComponent(Body.GetMesh());
			Skinned->SetAnimInstanceClass(UTBHumanBodyPose::StaticClass());
			// Body meshes are modular and may omit the head. Size the entire assembly by its skeleton.
			const auto& Ref = Skinned->GetSkeletalMeshAsset()->GetRefSkeleton();
			auto RestPosition = [&Ref](int32 Bone)
			{
				FTransform Rest = FTransform::Identity;
				for (; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone))
					Rest *= Ref.GetRefBonePose()[Bone];
				return Rest.GetLocation();
			};
			const int32 Head = Ref.FindBoneIndex(TEXT("head")), Foot = Ref.FindBoneIndex(TEXT("foot_l"));
			if (Head != INDEX_NONE && Foot != INDEX_NONE)
			{
				Body.HumanVisual->SetRelativeScale3D(FVector::OneVector);
				const FVector Span = Skinned->GetComponentTransform().TransformVector(RestPosition(Head) - RestPosition(Foot));
				if (Span.Z > 1.) Body.HumanVisual->SetRelativeScale3D(FVector(106. / Span.Z));
			}
		}
	}
}
