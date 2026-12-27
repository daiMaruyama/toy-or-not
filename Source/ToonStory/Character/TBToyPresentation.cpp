// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "TBToyPresentation.h"
#include "TBCharacter.h"
#include "TBToyCharacter.h"
#include "TBToyCarVisual.h"
#include "GamePlay/TBDummyToy.h"
#include "Data/TBRuleData.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Engine/SkeletalMesh.h"
#include "Misc/PackageName.h"
#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimNode_LinkedInputPose.h"
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"

namespace
{
	constexpr auto PlushPackage = TEXT("/Game/Characters/ToyCollectionRealistic/TeddyBear/Honey/SK_TeddyBear");

	bool IsPlushBear(const USkeletalMesh* Mesh)
	{
		static const FName Package(PlushPackage);
		return Mesh && Mesh->GetOutermost()->GetFName() == Package;
	}

	void ApplyPlushBear(const TInlineComponentArray<USkeletalMeshComponent*>& Parts)
	{
		// プレイ用の個体だけを着せ替える。入場演出の元モデルと毛並みの各層は BP に残す。
		for (auto* Body : Parts)
		{
			auto* Original = Body->GetSkeletalMeshAsset();
			if (!Original || Original->GetFName() != TEXT("SK_TeddyBear") ||
				Body->GetFName() != TEXT("ToyMesh")) continue;
			auto* Plush = LoadObject<USkeletalMesh>(nullptr, PlushPackage);
			if (!Plush || Plush == Original || Plush->GetSkeleton() != Original->GetSkeleton()) return;
			Body->SetSkeletalMesh(Plush);
			Body->EmptyOverrideMaterials();
			for (auto* Layer : Parts)
			{
				if (Layer->GetSkeletalMeshAsset() != Original) continue;
				Layer->SetVisibility(false);
				Layer->SetLeaderPoseComponent(Body);
			}
			return;
		}
	}

	FString ToyAnimationDirectory(const USkeletalMesh* Mesh)
	{
		// クマの着せ替えは入場用モデルと同じ骨格・歩行・視線補正を共有する。
		if (IsPlushBear(Mesh) && Mesh->GetSkeleton())
		{
			return FPackageName::GetLongPackagePath(Mesh->GetSkeleton()->GetPathName());
		}
		return FPackageName::GetLongPackagePath(Mesh->GetPathName());
	}

	FName EmoteBone(const FReferenceSkeleton& Ref, std::initializer_list<const TCHAR*> Names)
	{
		for (const TCHAR* Name : Names)
		{
			const int32 Index = Ref.FindBoneIndex(Name);
			if (Index > 0 && Ref.GetParentIndex(Index) != INDEX_NONE) return Name;
		}
		return NAME_None;
	}
	FName EmoteTorso(const FReferenceSkeleton& Ref)
	{
		return EmoteBone(Ref, {TEXT("spine_03"), TEXT("spine"), TEXT("Spine02"), TEXT("Spine01"), TEXT("spine_01"), TEXT("body"), TEXT("chest")});
	}
	FName EmoteHead(const FReferenceSkeleton& Ref)
	{
		return EmoteBone(Ref, {TEXT("head"), TEXT("Head01"), TEXT("head_01"), TEXT("neck_01"), TEXT("neck")});
	}
	struct FCarEmoteRest
	{
		FTransform Transform;
		TWeakObjectPtr<ATBCharacter> Pawn;
	};
	TMap<TWeakObjectPtr<UStaticMeshComponent>, FCarEmoteRest> CarEmoteRest;

	void BuildFieldScoutEmote(const FTBEmoteSample& Sample, const FVector& Forward, const FVector& Right,
	                          const FVector& Up, FTBEmotePose& Out)
	{
		const double Beat = Sample.Progress * 2. * PI;
		auto Turn = [&](FName Bone, const FVector& Axis, double Degrees)
		{
			Out.Bones.Add({Bone, FQuat(Axis, FMath::DegreesToRadians(Degrees * Sample.Weight))});
		};
		// 腰とブーツは接地姿勢のまま。肘を少し前へ出し、上腕と前腕に挙上を分ける。
		auto Arm = [&](bool bRight, double Reach, double Lift, double Bend)
		{
			const double Side = bRight ? 1. : -1.;
			const FName Upper = bRight ? TEXT("upperarm_r") : TEXT("upperarm_l");
			Turn(Upper, Right, -Reach);
			Turn(Upper, Forward, Side * Lift);
			Turn(bRight ? TEXT("lowerarm_r") : TEXT("lowerarm_l"), Forward, Side * Bend);
		};
		switch (Sample.Kind)
		{
		case ETBEmoteKind::Wave:
		{
			const double Swing = FMath::Sin(3. * Beat);
			Turn(TEXT("head"), Forward, 4.);
			// 待機姿勢で丸めた指を伸ばし、腕を上げる前に手のひらを正面へ向ける。
			for (const TCHAR* Finger : {TEXT("index_02_r"), TEXT("middle_02_r"), TEXT("ring_02_r"), TEXT("pinky_02_r")})
				Turn(Finger, Forward, 24.);
			Turn(TEXT("hand_r"), Forward, 12.);
			Turn(TEXT("hand_r"), Right, 30.);
			Turn(TEXT("hand_r"), Up, 74.);
			Arm(true, 11., 62., 100. + 17. * Swing);
			Turn(TEXT("hand_r"), Forward, 9. + 6. * FMath::Sin(3. * Beat - .5));
			break;
		}
		case ETBEmoteKind::Cheer:
		{
			const double Pump = FMath::Sin(2. * Beat);
			Turn(TEXT("spine_03"), Right, -5.);
			Turn(TEXT("head"), Right, -4. * Pump);
			for (bool bRight : {false, true}) Arm(bRight, 9., 100. + 18. * Pump, 37. - 10. * Pump);
			break;
		}
		case ETBEmoteKind::Surprise:
		{
			const double Recoil = 1. - FMath::SmoothStep(.32, 1., double(Sample.Progress));
			Turn(TEXT("spine_03"), Right, -12. * Recoil);
			Turn(TEXT("head"), Right, 5. * Recoil);
			for (bool bRight : {false, true})
				Arm(bRight, 14. * Recoil, 53. * Recoil, (112. + 4. * FMath::Sin(6. * Beat)) * Recoil);
			break;
		}
		case ETBEmoteKind::Dance:
		case ETBEmoteKind::WildDance:
		{
			const bool Wild = Sample.Kind == ETBEmoteKind::WildDance;
			const double Swing = FMath::Sin(Beat * (Wild ? 8. : 3.));
			Turn(TEXT("spine_03"), Up, (Wild ? 18. : 10.) * Swing);
			Turn(TEXT("spine_03"), Forward, (Wild ? 11. : 6.) * Swing);
			Turn(TEXT("head"), Right, (Wild ? 9. : 5.) * FMath::Sin(Beat * (Wild ? 12. : 6.)));
			const double Lift = Wild ? 62. : 34.;
			const double Pump = (Wild ? 40. : 19.) * Swing;
			Arm(true, 18., Lift + Pump, 41. + Pump * .35);
			Arm(false, 18., Lift - Pump, 41. - Pump * .35);
			break;
		}
		default: break;
		}
	}
}

bool TBToyPresentation::SupportsEmoteMesh(const USkeletalMesh* Mesh)
{
	if (!Mesh) return false;
	const auto& Ref = Mesh->GetRefSkeleton();
	return !EmoteTorso(Ref).IsNone() || !EmoteHead(Ref).IsNone();
}

bool TBToyPresentation::SupportsEmoteClass(UClass* VisualClass)
{
	if (!IsValid(VisualClass) || !VisualClass->IsChildOf(AActor::StaticClass())) return false;
	if (VisualClass->IsChildOf(ATBToyCarVisual::StaticClass())) return true;
	// Blueprint component templates are available at runtime too; no spawning/animation on a dedicated server.
	TInlineComponentArray<USkeletalMeshComponent*> Parts(VisualClass->GetDefaultObject<AActor>());
	for (auto* Part : Parts) if (SupportsEmoteMesh(Part->GetSkeletalMeshAsset())) return true;
	for (UClass* Parent = VisualClass; Parent; Parent = Parent->GetSuperClass())
		if (auto* BP = Cast<UBlueprintGeneratedClass>(Parent); BP && BP->SimpleConstructionScript)
			for (USCS_Node* Node : BP->SimpleConstructionScript->GetAllNodes())
				if (auto* Part = Cast<USkeletalMeshComponent>(Node->GetActualComponentTemplate(CastChecked<UBlueprintGeneratedClass>(VisualClass))))
					if (SupportsEmoteMesh(Part->GetSkeletalMeshAsset())) return true;
	return false;
}

void TBToyPresentation::BuildEmotePose(const USkeletalMeshComponent* Mesh, const ATBCharacter* Pawn, FTBEmotePose& Out)
{
	Out.Bones.Reset();
	Out.MorphCurves.Reset();
	FTBEmoteSample Sample;
	if (!IsValid(Pawn) || !Pawn->GetEmoteSample(Sample)) return;
	BuildEmotePose(Mesh, Sample, Pawn->GetActorForwardVector(), Pawn->GetActorRightVector(), Out);
}

void TBToyPresentation::BuildEmotePose(const USkeletalMeshComponent* Mesh, const FTBEmoteSample& Sample, const FVector& WorldForward,
	                                       const FVector& WorldRight, FTBEmotePose& Out)
{
	Out.Bones.Reset();
	Out.MorphCurves.Reset();
	const auto* Asset = Mesh ? Mesh->GetSkeletalMeshAsset() : nullptr;
	if (!Asset || Sample.Weight <= 0 || Sample.Kind == ETBEmoteKind::HairDisappear) return;
	const auto& Ref = Asset->GetRefSkeleton();
	const FVector Forward = Mesh->GetComponentTransform().InverseTransformVectorNoScale(WorldForward).GetSafeNormal();
	const FVector Right = Mesh->GetComponentTransform().InverseTransformVectorNoScale(WorldRight).GetSafeNormal();
	const FVector Up = Mesh->GetComponentTransform().InverseTransformVectorNoScale(FVector::UpVector).GetSafeNormal();
	if (Forward.ContainsNaN() || Forward.IsNearlyZero() || Right.IsNearlyZero() || Up.IsNearlyZero()) return;
	const double Beat = Sample.Progress * 2 * PI;
	auto Add = [&](FName Name, FVector Axis, double Degrees, FVector BoneSpacePivot = FVector::ZeroVector)
	{
		if (!Name.IsNone()) Out.Bones.Add({Name, FQuat(Axis, FMath::DegreesToRadians(Degrees * Sample.Weight)), BoneSpacePivot});
	};
	const FName Torso = EmoteTorso(Ref), Head = EmoteHead(Ref);
	const FString Name = Asset->GetName();
	if (Name == TEXT("SK_ReconField"))
	{
		BuildFieldScoutEmote(Sample, Forward, Right, Up, Out);
		return;
	}
	if (Name == TEXT("SK_TeddyBear") && (Sample.Kind == ETBEmoteKind::Wave || Sample.Kind == ETBEmoteKind::Surprise))
	{
		// The joints lie inside the paws. The imported skeleton has a 100x root
		// scale, so convert the measured mesh-centimeter offsets to bone-local units.
		const bool Plush = IsPlushBear(Asset);
		const FVector LeftSeam = (Plush ? FVector(.06, -.24, .82) : FVector(.06, .86, 1.48)) * .01;
		const FVector RightSeam = (Plush ? FVector(.185, -.24, -.804) : FVector(.29, .87, -1.53)) * .01;
		if (Sample.Kind == ETBEmoteKind::Wave)
		{
			Add(TEXT("arm_R"), Forward, -67 - 18 * FMath::Sin(Beat * 2), RightSeam);
			Add(Head, Forward, -7);
		}
		else
		{
			const double Raise = 85. * (1. - FMath::SmoothStep(.35, 1., double(Sample.Progress)));
			Add(TEXT("arm_L"), Forward, Raise, LeftSeam);
			Add(TEXT("arm_R"), Forward, -Raise, RightSeam);
		}
		return;
	}
	if (Sample.Kind == ETBEmoteKind::Surprise)
	{
		// A sharp recoil, raised hands and a small settling tremble. Keep the
		// collision/root and planted legs unchanged, including on toy meshes.
		const double Recoil = 1. - FMath::SmoothStep(.35, 1., double(Sample.Progress));
		if (Name == TEXT("SK_TinRobot"))
		{
			Add(TEXT("arm_L"), Forward, 145 * Recoil);
			Add(TEXT("arm_R"), Forward, -145 * Recoil);
			return;
		}
		const double Tremble = FMath::Sin(Beat * 7) * FMath::Exp(-4. * Sample.Progress);
		if (Name == TEXT("SK_Duck"))
		{
			Add(EmoteBone(Ref, {TEXT("pelvis")}), Right, -28 * Recoil);
			Add(EmoteBone(Ref, {TEXT("pelvis")}), Forward, 7 * Tremble);
		}
		else
		{
			Add(Torso, Right, -18 * Recoil); Add(Head, Right, -8 * Recoil);
			// This child's jaw is bone-skinned; the Jaw_Open corrective alone
			// does not separate the lips.
			Add(EmoteBone(Ref, {TEXT("cc_base_jawroot")}), Right, 16 * Recoil);
			Add(Torso, Forward, 3 * Tremble);
			const FName UpperL = EmoteBone(Ref, {TEXT("upperarm_l"), TEXT("L_UpperArm"), TEXT("LeftArm"), TEXT("Arm_L"), TEXT("mixamorig:LeftArm")});
			const FName UpperR = EmoteBone(Ref, {TEXT("upperarm_r"), TEXT("R_UpperArm"), TEXT("RightArm"), TEXT("Arm_R"), TEXT("mixamorig:RightArm")});
			Add(UpperL, Forward, -65 * Recoil); Add(UpperL, Right, -20 * Recoil);
			Add(EmoteBone(Ref, {TEXT("lowerarm_l"), TEXT("L_Forearm"), TEXT("LeftForeArm"), TEXT("ForeArm_L")}), Forward, -65 * Recoil);
			// Keep the recon soldier's rifle hand on its weapon.
			if (Name != TEXT("SK_ReconSoldier"))
			{
				Add(UpperR, Forward, 65 * Recoil); Add(UpperR, Right, -20 * Recoil);
				Add(EmoteBone(Ref, {TEXT("lowerarm_r"), TEXT("R_Forearm"), TEXT("RightForeArm"), TEXT("ForeArm_R")}), Forward, 65 * Recoil);
			}
		}
		const TPair<FName, float> Face[] = {
			{TEXT("Brow_Raise_Inner_L"), .85f}, {TEXT("Brow_Raise_Inner_R"), .85f},
			{TEXT("Brow_Raise_Outer_L"), .7f}, {TEXT("Brow_Raise_Outer_R"), .7f},
			{TEXT("Eye_Wide_L"), .9f}, {TEXT("Eye_Wide_R"), .9f}, {TEXT("Jaw_Open"), .65f}};
		for (const auto& Curve : Face)
			if (Asset->FindMorphTarget(Curve.Key)) Out.MorphCurves.Emplace(Curve.Key, Curve.Value * Sample.Weight * Recoil);
		return;
	}
	// The rubber duck is rigidly skinned to pelvis. Head and spine rotations do not move its surface.
	if (Name == TEXT("SK_Duck"))
	{
		const FName Body = EmoteBone(Ref, {TEXT("pelvis")});
		switch (Sample.Kind)
		{
		case ETBEmoteKind::Wave:
			Add(Body, Up, 32 * FMath::Sin(Beat * 2));
			break;
		case ETBEmoteKind::Cheer:
			Add(Body, Right, -30 * FMath::Abs(FMath::Sin(Beat)));
			break;
		case ETBEmoteKind::Dance:
			Add(Body, Forward, 23 * FMath::Sin(Beat * 3));
			Add(Body, Up, 14 * FMath::Sin(Beat * 3));
			break;
		case ETBEmoteKind::WildDance:
			Add(Body, Up, 40 * FMath::Sin(Beat * 5));
			Add(Body, Forward, 28 * FMath::Cos(Beat * 6));
			Add(Body, Right, 18 * FMath::Sin(Beat * 4));
			break;
		default:
			break;
		}
		return;
	}
	const bool Animal = Name.Contains(TEXT("Dinosaur"));
	const FName UpperL = EmoteBone(Ref, {TEXT("upperarm_l"), TEXT("L_UpperArm"), TEXT("LeftArm"), TEXT("Arm_L"), TEXT("mixamorig:LeftArm")});
	const FName UpperR = EmoteBone(Ref, {TEXT("upperarm_r"), TEXT("R_UpperArm"), TEXT("RightArm"), TEXT("Arm_R"), TEXT("mixamorig:RightArm")});
	const bool Arms = !Animal && !UpperL.IsNone() && !UpperR.IsNone();
	const bool Wave = Sample.Kind == ETBEmoteKind::Wave;
	const bool Cheer = Sample.Kind == ETBEmoteKind::Cheer;
	const bool Wild = Sample.Kind == ETBEmoteKind::WildDance;
	const double Swing = FMath::Sin(Beat * (Wild ? 6 : 2));
	const auto* Character = Cast<ATBCharacter>(Mesh->GetOwner());
	if (Arms && Character && Mesh == Character->GetMesh())
	{
		// Keep the human locomotion pose underneath. The look/hand IK pass runs afterwards.
		const FName Forearm = EmoteBone(Ref, {TEXT("lowerarm_r"), TEXT("RightForeArm")});
		if (Wave) { Add(UpperR, Forward, 68); Add(Forearm, Forward, 56 + 18 * Swing); }
		else if (Cheer)
		{
			Add(UpperL, Forward, -85 - 14 * Swing); Add(UpperR, Forward, 85 + 14 * Swing);
			Add(Forearm, Forward, 26); Add(EmoteBone(Ref, {TEXT("lowerarm_l")}), Forward, -26);
		}
		else
		{
			Add(Torso, Up, (Wild ? 21 : 12) * Swing); Add(UpperR, Right, 27 * Swing);
			Add(UpperL, Right, -27 * Swing); Add(UpperR, Forward, Wild ? 60 : 28); Add(UpperL, Forward, Wild ? -60 : -28);
		}
		return;
	}
	if (Name == TEXT("SK_ReconSoldier"))
	{
		// The rifle is in the right hand. Signal and pump with the free arm.
		if (Wave) { Add(UpperL, Forward, -48); Add(EmoteBone(Ref, {TEXT("ForeArm_L")}), Forward, -58 - 12 * Swing); }
		else if (Cheer) { Add(UpperL, Forward, -70 - 20 * Swing); Add(Torso, Right, -6); }
		else { Add(Torso, Up, (Wild ? 20 : 10) * Swing); Add(UpperL, Right, 24 * Swing); Add(Head, Right, 7 * Swing); }
		return;
	}
	if (Name == TEXT("SK_TinRobot"))
	{
		const double Step = FMath::Clamp(2.4 * Swing, -1., 1.);
		// On this rig arm_L sits on +Right and arm_R on -Right. Open the hinges
		// outwards first; pitching around Right then preserves that sideways clearance.
		if (Wild)
		{
			const double Turn = 360. * FMath::SmoothStep(0., 1., double(Sample.Progress));
			// The last full turn ends at rest, so the weight can fade without rewinding the spin.
			const double ArmSpin = FMath::UnwindDegrees(6. * Turn);
			Add(Head, Up, FMath::UnwindDegrees(4. * Turn));
			Add(UpperL, Forward, 16); Add(UpperR, Forward, -16);
			Add(UpperL, Right, ArmSpin); Add(UpperR, Right, -ArmSpin);
		}
		else if (Wave)
		{
			Add(UpperR, Forward, -78 - 18 * Step);
			Add(Head, Up, 10 * Step);
		}
		else if (Cheer)
		{
			Add(UpperL, Forward, 27); Add(UpperR, Forward, -27);
			const double Lift = -112 - 22 * Step;
			Add(UpperL, Right, Lift); Add(UpperR, Right, Lift);
		}
		else { Add(Torso, Up, 13 * Step); Add(UpperR, Right, 28 * Step); Add(UpperL, Right, -28 * Step); }
		return;
	}
	if (Name == TEXT("SK_TeddyBear"))
	{
		// Short plush arms have no elbow; small shoulder arcs keep the paws against the body.
		if (Cheer) { Add(UpperR, Right, -33 - 12 * Swing); Add(UpperL, Right, -33 - 12 * Swing); Add(Head, Right, 9 * Swing); }
		else { Add(Torso, Forward, (Wild ? 18 : 10) * Swing); Add(Head, Forward, -6 * Swing); Add(UpperR, Forward, 16 + 10 * Swing); Add(UpperL, Forward, -16 + 10 * Swing); }
		return;
	}
	if (Sample.Kind == ETBEmoteKind::Wave)
	{
		if (Arms)
		{
			const FName LowerR = EmoteBone(Ref, {TEXT("lowerarm_r"), TEXT("R_Forearm"), TEXT("RightForeArm"), TEXT("mixamorig:RightForeArm")});
			// 前腕の無いおもちゃ（テディやロボット）は、上腕ごと振らないと手を上げたまま止まって見える。
			Add(UpperR, Forward, LowerR.IsNone() ? 125 + 18 * FMath::Sin(Beat * 3) : 125);
			Add(LowerR, Forward, 15 + 18 * FMath::Sin(Beat * 3));
		}
		else { Add(Torso, Up, 9 * FMath::Sin(Beat * 3)); Add(Head, Right, 8 * FMath::Sin(Beat * 2)); }
	}
	else if (Sample.Kind == ETBEmoteKind::Cheer)
	{
		if (Arms) { Add(UpperR, Forward, 140 + 7 * FMath::Sin(Beat * 2)); Add(UpperL, Forward, -140 - 7 * FMath::Sin(Beat * 2)); }
		Add(Torso, Right, -10 * FMath::Sin(PI * Sample.Progress)); Add(Head, Right, 6 * FMath::Sin(Beat * 2));
	}
	else if (Sample.Kind == ETBEmoteKind::WildDance)
	{
		Add(Torso, Up, 38 * FMath::Sin(Beat * 8));
		Add(Torso, Forward, 24 * FMath::Sin(Beat * 12));
		Add(Torso, Right, 18 * FMath::Sin(Beat * 6));
		Add(Head, Right, 16 * FMath::Sin(Beat * 12));
		Add(Head, Up, 22 * FMath::Sin(Beat * 5));
		if (Arms)
		{
			Add(UpperR, Forward, 95 + 65 * FMath::Sin(Beat * 8));
			Add(UpperL, Forward, -95 + 65 * FMath::Cos(Beat * 8));
			Add(UpperR, Right, 45 * FMath::Cos(Beat * 6));
			Add(UpperL, Right, -45 * FMath::Sin(Beat * 6));
		}
		Add(EmoteBone(Ref, {TEXT("thigh_l"), TEXT("LeftUpLeg"), TEXT("mixamorig:LeftUpLeg")}), Right, 20 * FMath::Sin(Beat * 8));
		Add(EmoteBone(Ref, {TEXT("thigh_r"), TEXT("RightUpLeg"), TEXT("mixamorig:RightUpLeg")}), Right, -20 * FMath::Sin(Beat * 8));
	}
	else if (Sample.Kind == ETBEmoteKind::Dance)
	{
		Add(Torso, Up, 12 * FMath::Sin(Beat * 3)); Add(Torso, Forward, 7 * FMath::Sin(Beat * 6));
		Add(Head, Right, 6 * FMath::Sin(Beat * 6));
		if (Arms) { Add(UpperR, Forward, 45 + 22 * FMath::Sin(Beat * 3)); Add(UpperL, Forward, -45 + 22 * FMath::Sin(Beat * 3)); }
	}
}

void TBToyPresentation::ApplyEmotePose(FPoseContext& Output, const FTBEmotePose& Pose)
{
	// Evaluated curves belong to this pose only; stopping restores the incoming
	// face automatically, without sticky component-level morph overrides.
	for (const auto& Curve : Pose.MorphCurves)
	{
		Output.Curve.Set(Curve.Key, Curve.Value);
		Output.Curve.SetFlags(Curve.Key, UE::Anim::ECurveElementFlags::MorphTarget);
	}
	// Bone names and numeric rotations only. Never touch UObjects on the animation worker.
	for (const FTBEmoteBone& Change : Pose.Bones)
	{
		FBoneReference Reference; Reference.BoneName = Change.Name; Reference.Initialize(Output.Pose.GetBoneContainer());
		const auto Bone = Reference.GetCompactPoseIndex(Output.Pose.GetBoneContainer());
		if (Bone == INDEX_NONE || Change.Rotation.ContainsNaN()) continue;
		FCSPose<FCompactPose> Current; Current.InitPose(Output.Pose);
		const auto Parent = Output.Pose.GetBoneContainer().GetParentBoneIndex(Bone);
		if (Parent == INDEX_NONE) continue; // Never move the skeleton root.
		const FTransform& ParentCS = Current.GetComponentSpaceTransform(Parent);
		const FTransform& BoneCS = Current.GetComponentSpaceTransform(Bone);
		if (!Change.BoneSpacePivot.IsZero())
		{
			const FVector Offset = BoneCS.TransformVector(Change.BoneSpacePivot);
			Output.Pose[Bone].AddToTranslation(ParentCS.InverseTransformVector(Offset - Change.Rotation.RotateVector(Offset)));
		}
		Output.Pose[Bone].SetRotation((ParentCS.GetRotation().Inverse() * Change.Rotation * BoneCS.GetRotation()).GetNormalized());
	}
}

void TBToyPresentation::RestoreEmoteVisual(AActor* Visual)
{
	for (auto It = CarEmoteRest.CreateIterator(); It; ++It)
	{
		auto* Part = It.Key().Get();
		if (!Part || Part->GetOwner() == Visual)
		{
			if (Part)
			{
				Part->SetRelativeTransform(It.Value().Transform);
				if (auto* Pawn = It.Value().Pawn.Get()) Part->GetOwner()->OnEndPlay.RemoveDynamic(Pawn, &ATBCharacter::OnEmoteVisualEndPlay);
			}
			It.RemoveCurrent();
		}
	}
}

void TBToyPresentation::RestoreEmoteOwner(ATBCharacter* Pawn)
{
	TArray<AActor*> Visuals;
	for (const auto& Pair : CarEmoteRest)
		if (Pair.Value.Pawn.Get() == Pawn && Pair.Key.IsValid()) Visuals.AddUnique(Pair.Key->GetOwner());
	for (AActor* Visual : Visuals) RestoreEmoteVisual(Visual);
}

void TBToyPresentation::ApplyCarEmote(UStaticMeshComponent* Car, ATBCharacter* Pawn)
{
	if (!IsValid(Car)) return;
	FTBEmoteSample Sample;
	if (!IsValid(Pawn) || !Pawn->GetEmoteSample(Sample) || Sample.Kind == ETBEmoteKind::HairDisappear) { RestoreEmoteVisual(Car->GetOwner()); return; }
	for (auto It = CarEmoteRest.CreateIterator(); It; ++It) if (!It.Key().IsValid()) It.RemoveCurrent();
	if (!CarEmoteRest.Contains(Car))
	{
		CarEmoteRest.Add(Car, {Car->GetRelativeTransform(), Pawn});
		Car->GetOwner()->OnEndPlay.AddUniqueDynamic(Pawn, &ATBCharacter::OnEmoteVisualEndPlay);
	}
	const auto& Rest = CarEmoteRest.FindChecked(Car);
	const double Beat = Sample.Progress * 2 * PI;
	const FRotator Sway = Sample.Kind == ETBEmoteKind::Wave ? FRotator(0, 10 * FMath::Sin(Beat * 3), 0) :
	    Sample.Kind == ETBEmoteKind::Surprise ? FRotator(-18 * (1. - FMath::SmoothStep(.35, 1., double(Sample.Progress))), 0, 5 * FMath::Sin(Beat * 7) * FMath::Exp(-4. * Sample.Progress)) :
	    Sample.Kind == ETBEmoteKind::WildDance ? FRotator(18 * FMath::Sin(Beat * 12), 38 * FMath::Sin(Beat * 8), 24 * FMath::Cos(Beat * 10)) :
	    Sample.Kind == ETBEmoteKind::Cheer ? FRotator(-9 * FMath::Sin(Beat * 2), 0, 0) :
	    FRotator(5 * FMath::Sin(Beat * 6), 8 * FMath::Sin(Beat * 3), 7 * FMath::Sin(Beat * 6));
	FTransform Pose = Rest.Transform;
	Pose.SetRotation((Sway.Quaternion() * Rest.Transform.GetRotation()).GetNormalized());
	Car->SetRelativeTransform(FTransform(FQuat::Slerp(Rest.Transform.GetRotation(), Pose.GetRotation(), Sample.Weight), Rest.Transform.GetLocation(), Rest.Transform.GetScale3D()));
}

int32 TBToyPresentation::SelectionWeight(const UClass* VisualClass)
{
	if (!VisualClass) return 0;
	const auto& Toys = TB::Rules().Toys;
	const int32* Weight = Toys.ToyWeights.Find(TSoftClassPtr<AActor>(VisualClass));
	// 上限を付けて、カタログ全体の合計があふれないようにする。
	return FMath::Clamp(Weight ? *Weight : Toys.DefaultToyWeight, 0, 1000);
}

int32 TBToyPresentation::SelectToy(const TArray<TSubclassOf<AActor>>& Catalogue)
{
	int32 Total = 0;
	for (auto Class : Catalogue) Total += SelectionWeight(Class.Get());
	if (Total == 0) return INDEX_NONE;
	int32 Roll = FMath::RandHelper(Total);
	for (int32 Index = 0; Index < Catalogue.Num(); ++Index)
	{
		Roll -= SelectionWeight(Catalogue[Index].Get());
		if (Roll < 0) return Index;
	}
	return INDEX_NONE;
}

void TBToyPresentation::Initialize(AActor* Visual)
{
	if (!Visual)
	{
		return;
	}
	Visual->SetActorEnableCollision(false);
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
	ApplyPlushBear(Parts);
	for (auto* Part : Parts)
	{
		Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Part->SetComponentTickEnabled(true);
		Part->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
		if (Part->LeaderPoseComponent.IsValid() || !Part->GetSkeletalMeshAsset())
		{
			continue;
		}
		const FString Directory = ToyAnimationDirectory(Part->GetSkeletalMeshAsset());
		const FString Name = Directory.Contains(TEXT("/Recon")) ? TEXT("BS_Recon") : TEXT("BS_Locomotion");
		if (auto* Blend = LoadObject<UBlendSpace>(nullptr, *(Directory / Name)))
		{
			// Configure the post-process before PlayAnimation: reinitializing afterwards clears single-node playback.
			Part->SetOverridePostProcessAnimBP(LookPoseClass(Part), false);
			Part->PlayAnimation(Blend, true);
		}
	}
}

UClass* TBToyPresentation::LookPoseClass(const USkeletalMeshComponent* Part)
{
	const auto* Mesh = Part ? Part->GetSkeletalMeshAsset() : nullptr;
	if (!Mesh) return nullptr;
	const FString Directory = ToyAnimationDirectory(Mesh);
	return LoadClass<UAnimInstance>(nullptr, *(Directory / TEXT("ABP_TBLookLocomotion.ABP_TBLookLocomotion_C")));
}

void TBToyPresentation::UseLookPose(AActor* Visual)
{
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
	for (auto* Part : Parts)
	{
		if (Part->LeaderPoseComponent.IsValid()) continue;
		// シーケンスが動かすアニメはそのままで、骨を回す後処理だけ足す。
		if (UClass* Look = LookPoseClass(Part)) Part->SetOverridePostProcessAnimBP(Look, true);
	}
}

void TBToyPresentation::Animate(AActor* Visual, float Speed, bool Frozen)
{
	if (auto* Car = Cast<ATBToyCarVisual>(Visual))
	{
		Car->Animate(Speed, Frozen);
		return;
	}
	if (!Visual)
	{
		return;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
	for (auto* Part : Parts)
	{
		if (auto* Anim = Part->GetSingleNodeInstance())
		{
			if (Frozen)
			{
				// A watched/captured player uses the same authored rest pose as a decoy.
				if (auto* Blend = Cast<UBlendSpace>(Anim->GetCurrentAsset()))
				{
					const FBlendSample* Idle = nullptr;
					for (const FBlendSample& Sample : Blend->GetBlendSamples())
					{
						if (Sample.Animation && (!Idle || Sample.SampleValue.X < Idle->SampleValue.X))
						{
							Idle = &Sample;
						}
					}
					if (Idle)
					{
						Part->bPauseAnims = false;
						Part->PlayAnimation(Idle->Animation, false);
						Part->GetSingleNodeInstance()->SetPosition(0, false);
						Part->GetSingleNodeInstance()->SetPlaying(false);
						Part->TickAnimation(0, false);
						Part->RefreshBoneTransforms();
					}
				}
				Part->bPauseAnims = true;
				continue;
			}
			if (!Cast<UBlendSpace>(Anim->GetCurrentAsset()) && Part->GetSkeletalMeshAsset())
			{
				const FString Directory = ToyAnimationDirectory(Part->GetSkeletalMeshAsset());
				const FString Name = Directory.Contains(TEXT("/Recon")) ? TEXT("BS_Recon") : TEXT("BS_Locomotion");
				if (auto* Blend = LoadObject<UBlendSpace>(nullptr, *(Directory / Name)))
				{
					Part->PlayAnimation(Blend, true);
				}
				Anim = Part->GetSingleNodeInstance();
			}
			if (!Anim) continue;
			Part->bPauseAnims = false;
			const bool Moving = Speed > 1.f;
			float MinSpeed = MAX_flt, MaxSpeed = 0.f;
			if (const auto* Blend = Cast<UBlendSpace>(Anim->GetCurrentAsset()))
			{
				for (const FBlendSample& Sample : Blend->GetBlendSamples())
				{
					if (Sample.Animation && Sample.SampleValue.X > 0.f)
					{
						MinSpeed = FMath::Min(MinSpeed, float(Sample.SampleValue.X));
						MaxSpeed = FMath::Max(MaxSpeed, float(Sample.SampleValue.X));
					}
				}
			}
			// Blend through the authored walk/run range rather than jumping between samples at speed 65.
			// Outside that range, adjust cadence as before; idle and the decoy-matching frozen pose stay intact.
			const float ReferenceSpeed = Moving && MaxSpeed > 0.f
			                                 ? FMath::Clamp(Speed / SizeScale, MinSpeed, MaxSpeed)
			                                 : 0.f;
			Anim->SetBlendSpacePosition(FVector(ReferenceSpeed, 0, 0));
			const auto* Pawn = Cast<ATBCharacter>(Visual->GetOwner());
			const bool Backwards =
			    Pawn && FVector::DotProduct(Pawn->GetVelocity(), Pawn->GetActorForwardVector()) < -1.f;
			Anim->SetPlayRate(ReferenceSpeed > 0.f ? FMath::Clamp(Speed / (ReferenceSpeed * SizeScale), .15f, 2.f) *
			                                           (Backwards ? -1.f : 1.f)
			                                     : 1.f);
		}
		else
		{
			Part->bPauseAnims = Frozen;
		}
	}
}

FRotator TBToyPresentation::FallRotation(AActor* Visual, float Angle)
{
	if (Visual)
		for (const auto* Part : TInlineComponentArray<USkeletalMeshComponent*>(Visual))
		{
			const auto* Mesh = Part->GetSkeletalMeshAsset();
			if (Part->LeaderPoseComponent.IsValid() || !Mesh) continue;
			const FName Name = Mesh->GetFName();
			// The rigid nutcracker's rifle projects behind its back. A 15-degree incline
			// rests its heels and rifle on the floor without burying either surface.
			if (Name == TEXT("SK_Nutcracker")) return FRotator(Angle * (75.f / 90.f), 0, 0);
			if (Name == TEXT("SK_TeddyBear")) return FRotator(-Angle, 0, 0);
			if (Name == TEXT("SK_ReconSoldier") || Name == TEXT("SK_ReconField") || Name == TEXT("SK_TinRobot"))
				return FRotator(Angle, 0, 0);
		}
	return FRotator(0, 0, Angle);
}

void TBToyPresentation::Ground(UChildActorComponent* Visual, float FloorZ)
{
	if (!Visual || !Visual->GetChildActor())
	{
		return;
	}
	const FVector Local = Visual->GetRelativeLocation();
	if (!FMath::IsNearlyZero(Local.X) || !FMath::IsNearlyZero(Local.Y))
	{
		Visual->SetRelativeLocation(FVector(0, 0, Local.Z));
	}
	if (auto* Car = Cast<ATBToyCarVisual>(Visual->GetChildActor()))
	{
		Car->Ground(Visual, FloorZ);
		return;
	}
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual->GetChildActor());
	for (auto* Part : Parts)
	{
		if (Part->LeaderPoseComponent.IsValid() || !Part->GetSkeletalMeshAsset())
		{
			continue;
		}
		FName Left = Part->DoesSocketExist(TEXT("foot_L")) ? TEXT("foot_L") : TEXT("foot_l");
		FName Right = Part->DoesSocketExist(TEXT("foot_R")) ? TEXT("foot_R") : TEXT("foot_r");
		if (!Part->DoesSocketExist(Left) || !Part->DoesSocketExist(Right))
		{
			continue;
		}
		// Foot bones sit slightly above the sole. Use the lower supporting foot, never the lifted one.
		// 新しい兵士の足首は身長100cmのメッシュで靴底から約8cm。
		const auto* Mesh = Part->GetSkeletalMeshAsset();
		const bool Plush = IsPlushBear(Mesh);
		float Sole = Mesh->GetFName() == TEXT("SK_ReconField") ? 8.f * Part->GetComponentScale().Z : .7f;
		// 新しいクマは座ったときも足裏が最下点。腰の高さで補正すると浮く。
		if (Plush) Sole = .56f * Part->GetComponentScale().Z;
		float Bottom = FMath::Min(Part->GetSocketLocation(Left).Z, Part->GetSocketLocation(Right).Z) - Sole;
		if (!Plush && Mesh->GetName().Contains(TEXT("Teddy")))
		{
			Bottom = FMath::Min(Bottom, float(Part->GetSocketLocation(TEXT("pelvis")).Z - 3.f));
		}
		const float Correction = FMath::Clamp(FloorZ - Bottom, -10.f, 10.f);
		Visual->AddWorldOffset(FVector(0, 0, Correction));
		break;
	}
}

void TBToyPresentation::GroundFallen(UChildActorComponent* Visual, float FloorZ, FTBFallenSupportCache& Cache)
{
	if (!Visual || !Visual->GetChildActor()) return;
	bool bRebuild = Cache.Visual.Get() != Visual->GetChildActor();
	for (const auto& Pair : Cache.Meshes)
		bRebuild |= !Pair.Key.IsValid() || Pair.Key->GetSkeletalMeshAsset() != Pair.Value.Get();
	if (bRebuild)
	{
		Cache = {};
		Cache.Visual = Visual->GetChildActor();
		const FTransform ToWorld = Visual->GetComponentTransform();
		for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Visual->GetChildActor()))
		{
			if (!Part->IsVisible()) continue;
			if (auto* Mesh = Cast<USkeletalMeshComponent>(Part))
			{
				// Fur follows the body; its inflated render box is not a supporting surface.
				if (Mesh->LeaderPoseComponent.IsValid() || !Mesh->GetSkeletalMeshAsset()) continue;
				Cache.Meshes.Add({Mesh, Mesh->GetSkeletalMeshAsset()});
				const auto* Data = Mesh->GetSkeletalMeshRenderData();
				const auto* Weights = Mesh->GetSkinWeightBuffer(0);
				if (Data && Data->LODRenderData.IsValidIndex(0) && Weights &&
				    Weights->GetDataVertexBuffer()->GetWeightData() &&
				    Data->LODRenderData[0].StaticVertexBuffers.PositionVertexBuffer.GetVertexData())
				{
					// Freeze the idle pose before this call. This is CPU math on retained LOD0
					// data, once per stance: no GPU readback or render-state recreation.
					TArray<FMatrix44f> Matrices;
					Mesh->CacheRefToLocalMatrices(Matrices);
					TArray<FVector3f> Positions;
					Mesh->ComputeSkinnedPositions(Mesh, Positions, Matrices, Data->LODRenderData[0], *Weights);
					const FTransform PartToVisual = Mesh->GetComponentTransform().GetRelativeTransform(ToWorld);
					for (const FVector3f& Point : Positions)
						Cache.Points.Add(PartToVisual.TransformPosition(FVector(Point)));
					if (!Positions.IsEmpty()) { ++Cache.SkinnedParts; continue; }
				}
				Cache.bMissingCPUData = true;
			}
			else if (!Part->IsA<UStaticMeshComponent>()) continue;
			// Static car (or an unsupported future mesh without CPU data): keep a safe
			// geometric fallback. The catalogue's skeletal toys must never use it.
			const FBox Box = Part->CalcBounds(FTransform::Identity).GetBox();
			const FTransform PartToVisual = Part->GetComponentTransform().GetRelativeTransform(ToWorld);
			for (int32 Corner = 0; Corner < 8; ++Corner)
				Cache.Points.Add(PartToVisual.TransformPosition(FVector(
				    Corner & 1 ? Box.Max.X : Box.Min.X, Corner & 2 ? Box.Max.Y : Box.Min.Y,
				    Corner & 4 ? Box.Max.Z : Box.Min.Z)));
		}
	}
	if (Cache.Points.IsEmpty()) return;
	const FTransform ToWorld = Visual->GetComponentTransform();
	if (bRebuild || !Cache.Rotation.Equals(ToWorld.GetRotation()) || !Cache.Scale.Equals(ToWorld.GetScale3D()))
	{
		Cache.Rotation = ToWorld.GetRotation(); Cache.Scale = ToWorld.GetScale3D();
		Cache.BottomOffset = MAX_flt;
		for (const FVector& Point : Cache.Points)
			Cache.BottomOffset = FMath::Min(Cache.BottomOffset, float(ToWorld.TransformVector(Point).Z));
	}
	Visual->AddWorldOffset(FVector(0, 0, FloorZ - ToWorld.GetLocation().Z - Cache.BottomOffset));
}

static bool IsPlushBear(const USkeletalMeshComponent* Part)
{
	static const FName PlushMesh(TEXT("SK_TeddyBear"));
	return Part->GetSkeletalMeshAsset() && Part->GetSkeletalMeshAsset()->GetFName() == PlushMesh;
}

static FVector CarryCenter(const ATBCharacter* Human, bool bPlush)
{
	const FVector Center = Human->GetCarryGripLocation();
	return bPlush ? Center - Human->GetActorForwardVector() * 5.f + FVector::UpVector * 3.f : Center;
}

void TBToyPresentation::Grip(UChildActorComponent* Visual, const ATBCharacter* Human, FTBGripCache& Cache)
{
	if (!Visual || !Visual->GetChildActor())
	{
		return;
	}
	if (auto* Car = Cast<ATBToyCarVisual>(Visual->GetChildActor()))
	{
		Car->Grip(Visual, Human->GetCarryGripLocation());
		return;
	}
	if (!Cache.Part.IsValid() || Cache.Part->GetOwner() != Visual->GetChildActor())
	{
		Cache.Part.Reset();
		TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual->GetChildActor());
		for (auto* Part : Parts)
		{
			if (Part->LeaderPoseComponent.IsValid() || !Part->GetSkeletalMeshAsset())
			{
				continue;
			}
			if (Part->DoesSocketExist(TEXT("TB_CarryCenter")))
			{
				Cache.Part = Part;
				break;
			}
			const auto* Mesh = Part->GetSkeletalMeshAsset();
			const auto& Skeleton = Mesh->GetRefSkeleton();
			Cache.BodyBone = Skeleton.FindBoneIndex(TEXT("spine")) != INDEX_NONE ? TEXT("spine") : TEXT("Spine02");
			const int32 Head = Skeleton.FindBoneIndex(Cache.BodyBone);
			if (Head == INDEX_NONE)
			{
				continue;
			}
			FTransform Reference = FTransform::Identity;
			for (int32 Bone = Head; Bone != INDEX_NONE; Bone = Skeleton.GetParentIndex(Bone))
			{
				Reference = Reference * Skeleton.GetRefBonePose()[Bone];
			}
			FVector Contact = Reference.GetLocation();
			Contact.X = Mesh->GetBounds().Origin.X + Mesh->GetBounds().BoxExtent.X * .5f;
			Cache.ContactInBody = Reference.InverseTransformPosition(Contact);
			Cache.Part = Part;
			break;
		}
	}
	if (auto* Part = Cache.Part.Get())
	{
		const FVector Contact = Part->DoesSocketExist(TEXT("TB_CarryCenter"))
		                            ? Part->GetSocketLocation(TEXT("TB_CarryCenter"))
		                            : Part->GetSocketTransform(Cache.BodyBone).TransformPosition(Cache.ContactInBody);
		Visual->AddWorldOffset(CarryCenter(Human, IsPlushBear(Part)) - Contact);
	}
}

bool TBToyPresentation::CarryContacts(const ATBCharacter* Human, FVector& Left, FVector& Right)
{
	const auto* Toy = Human ? Cast<ATBToyCharacter>(Human->CarriedToy) : nullptr;
	const auto* Visual = Toy                            ? Toy->ToyVisual.Get()
	                     : Human && Human->CarriedDummy ? Human->CarriedDummy->Visual.Get()
	                                                    : nullptr;
	if (!Visual || !Visual->GetChildActor())
	{
		return false;
	}
	if (const auto* Car = Cast<ATBToyCarVisual>(Visual->GetChildActor()))
	{
		return Car->CarryContacts(Human, Left, Right);
	}
	TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual->GetChildActor());
	for (auto* Part : Parts)
	{
		if (Part->LeaderPoseComponent.IsValid() || !Part->DoesSocketExist(TEXT("TB_CarryCenter")))
		{
			continue;
		}
		const FVector Center = Part->GetSocketLocation(TEXT("TB_CarryCenter"));
		const bool bPlush = IsPlushBear(Part);
		const FVector GripOrigin = CarryCenter(Human, bPlush);
		Left = GripOrigin + Part->GetSocketLocation(TEXT("TB_CarryLeft")) - Center;
		Right = GripOrigin + Part->GetSocketLocation(TEXT("TB_CarryRight")) - Center;
		if (bPlush)
		{
			// Support the round body at the same depth and height with both palms.
			const FVector Midpoint = (Left + Right) * .5;
			const FVector Axis = Human->GetActorRightVector();
			const FVector HalfSpan = Axis * (.5 * FMath::Abs(FVector::DotProduct(Right - Left, Axis)));
			Left = Midpoint - HalfSpan;
			Right = Midpoint + HalfSpan;
		}
		else
		{
			// Slender figures need staggered hands so the fingers do not intersect in front.
			const double Stagger = FMath::Clamp((12. - FVector::Distance(Left, Right)) * .6, 0., 3.);
			Left.Z -= Stagger;
			Right.Z += Stagger;
		}
		// Keep the palm skin outside the torso; only the curled fingertips wrap around it.
		Left -= Human->GetActorRightVector() * 1.2f;
		Right += Human->GetActorRightVector() * 1.2f;
		return true;
	}
	return false;
}
