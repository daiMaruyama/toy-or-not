// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/ScopeExit.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Animation/BlendSpace.h"
#include "Character/TBCharacter.h"
#include "Character/TBMovement.h"
#include "Character/TBHumanPose.h"
#include "Character/TBToyCarVisual.h"
#include "Character/TBToyCharacter.h"
#include "Character/TBToyPresentation.h"
#include "Character/TBToyFacingPose.h"
#include "Components/ChildActorComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/BoxComponent.h"
#include "Core/TBPlayerState.h"
#include "Core/TBGameState.h"
#include "Core/TBController.h"
#include "UI/TBHUD.h"
#include "Input/TBInputSettings.h"
#include "Input/TBKeyLabels.h"
#include "Input/TBKeyRemap.h"
#include "EnhancedInputComponent.h"
#include "InputAction.h"
#include "AIController.h"
#include "Data/TBDataSettings.h"
#include "Engine/Engine.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GamePlay/TBDummyToy.h"

namespace
{
	UWorld* AnimationTestWorld()
	{
		for (const auto& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game && Context.World()->GetNetMode() == NM_Standalone)
				return Context.World();
		}
		return nullptr;
	}

	// Deterministic pose evaluation, not gameplay/capture validation. Freeze only the fixture's base idle clock;
	// the real post-process PreUpdate/Evaluate still receive Delta and must implement the blend themselves.
	void PoseFrames(USkeletalMeshComponent* Mesh, int32 Frames = 1)
	{
		for (int32 Frame = 0; Frame < Frames; ++Frame)
		{
			Mesh->TickAnimation(1.f / 60.f, false);
			Mesh->RefreshBoneTransforms();
		}
	}

	using FHands = TArray<FTransform>;
	FHands Hands(USkeletalMeshComponent* Mesh)
	{
		return {Mesh->GetSocketTransform(TEXT("hand_l"), RTS_Component),
		        Mesh->GetSocketTransform(TEXT("hand_r"), RTS_Component)};
	}

	double PoseDistance(const FHands& A, const FHands& B)
	{
		double Result = 0;
		for (int32 Hand = 0; Hand < A.Num(); ++Hand)
		{
			Result += FVector::Distance(A[Hand].GetLocation(), B[Hand].GetLocation());
			Result += 10. * A[Hand].GetRotation().AngularDistance(B[Hand].GetRotation());
		}
		return Result;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBNormalCarryPoseTest, "ToonStory.NormalAnimation.CarryRelease",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBNormalCarryPoseTest::RunTest(const FString&)
{
	auto* World = AnimationTestWorld();
	if (!TestNotNull(TEXT("Standalone game world"), World)) return false;
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT { for (auto* Actor : Fixtures) if (IsValid(Actor)) Actor->Destroy(); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Human = World->SpawnActor<ATBCharacter>(ATBCharacter::StaticClass(), FVector(-10000, 0, 2000),
	                                          FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Pose fixture human"), Human)) return false;
	Fixtures.Add(Human);
	Human->SetActorTickEnabled(false);
	Human->SetActorEnableCollision(false);
	Human->GetCharacterMovement()->SetComponentTickEnabled(false);
	auto* Info = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Pose fixture state"), Info)) return false;
	Fixtures.Add(Info);
	Info->Team = ETBTeam::Human;
	Human->SetPlayerState(Info);
	Human->ApplyState();
	auto* Mesh = Human->GetMesh();
	auto* Child = Mesh->GetSkeletalMeshAsset();
	auto* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ChildAnimation/Child_MM_Idle"));
	auto* Post = LoadClass<UAnimInstance>(nullptr,
	    TEXT("/Game/Characters/ChildAnimation/ABP_TBHumanPose.ABP_TBHumanPose_C"));
	if (!TestNotNull(TEXT("Configured child mesh"), Child) || !TestNotNull(TEXT("Existing child idle"), Idle) ||
	    !TestNotNull(TEXT("Existing HumanPose class"), Post)) return false;
	if (!TestTrue(TEXT("Human hand bones"), Mesh->DoesSocketExist(TEXT("hand_l")) &&
	              Mesh->DoesSocketExist(TEXT("hand_r")))) return false;
	auto ConfigureIdle = [&]
	{
		// The previous fixture may have a native post-process on another skeleton. Changing the override
		// alone does not replace that instance; PlayAnimation also does not reinitialize an existing
		// SingleNode mode. Reinitialize first, then restore the deterministic idle playback.
		Mesh->SetOverridePostProcessAnimBP(Post, true);
		Mesh->PlayAnimation(Idle, false);
		Mesh->GetSingleNodeInstance()->SetPosition(0, false);
		Mesh->GetSingleNodeInstance()->SetPlaying(false);
		Mesh->bPauseAnims = false;
	};
	ConfigureIdle();
	if (!TestTrue(TEXT("Native human post-process active"), IsValid(Cast<UTBHumanPose>(Mesh->GetPostProcessInstance()))))
		return false;
	PoseFrames(Mesh, 2);
	const FHands Rest = Hands(Mesh);
	ATBDummyToy* Toys[2] = {};
	for (int32 Index = 0; Index < 2; ++Index)
	{
		Toys[Index] = World->SpawnActor<ATBDummyToy>();
		if (!TestNotNull(TEXT("Carry presentation fixture"), Toys[Index])) return false;
		Fixtures.Add(Toys[Index]);
		Toys[Index]->SetActorTickEnabled(false);
		Toys[Index]->SetActorEnableCollision(false);
		Toys[Index]->Visual->SetChildActorClass(ATBToyCarVisual::StaticClass());
		auto* Car = Cast<ATBToyCarVisual>(Toys[Index]->Visual->GetChildActor());
		if (!TestNotNull(TEXT("Existing car presentation"), Car) ||
		    !TestNotNull(TEXT("Existing car mesh"), Car->Car->GetStaticMesh().Get())) return false;
		Car->Car->SetRelativeScale3D(FVector(Index == 0 ? .85f : 1.5f));
	}
	FVector Left, Right;
	Human->CarriedDummy = Toys[0];
	if (!TestTrue(TEXT("Fixture has real carry contact geometry"), TBToyPresentation::CarryContacts(Human, Left, Right)))
		return false;
	PoseFrames(Mesh);
	const FHands FreshA = Hands(Mesh);
	PoseFrames(Mesh, 50);
	const FHands Held = Hands(Mesh);
	const double HeldDistance = PoseDistance(Held, Rest);
	TestTrue(TEXT("Real carrying IK differs from idle"), HeldDistance > 1.);
	Human->CarriedDummy = nullptr;
	Toys[0]->SetActorLocation(FVector(5000, 5000, 5000));
	PoseFrames(Mesh);
	const FHands Releasing = Hands(Mesh);
	TestTrue(TEXT("Release retains a decaying pose instead of snapping to idle"), PoseDistance(Releasing, Rest) > .1);
	TestTrue(TEXT("First release step is smaller than the whole return to idle"),
	         PoseDistance(Releasing, Held) < HeldDistance * .75);
	Human->CarriedDummy = Toys[0];
	PoseFrames(Mesh);
	TestTrue(TEXT("Reacquiring the same toy starts fresh rather than reusing release alpha"),
	         PoseDistance(Hands(Mesh), FreshA) < .05);
	Human->CarriedDummy = nullptr;
	PoseFrames(Mesh, 90);
	TestTrue(TEXT("Release converges back to the unchanged base idle"), PoseDistance(Hands(Mesh), Rest) < .05);
	Human->CarriedDummy = Toys[1];
	PoseFrames(Mesh);
	const FHands FreshB = Hands(Mesh);
	Human->CarriedDummy = Toys[0];
	PoseFrames(Mesh, 50);
	Human->CarriedDummy = Toys[1];
	PoseFrames(Mesh);
	TestTrue(TEXT("Changing carried object discards the old target and blend alpha"),
	         PoseDistance(Hands(Mesh), FreshB) < .05);
	Toys[1]->Visual->SetChildActorClass(nullptr);
	PoseFrames(Mesh);
	TestTrue(TEXT("Missing visual contacts cannot reuse old IK"), PoseDistance(Hands(Mesh), Rest) < .05);
	Human->CarriedDummy = Toys[0];
	PoseFrames(Mesh, 50);
	Info->Team = ETBTeam::Toy;
	PoseFrames(Mesh);
	TestTrue(TEXT("Role change clears human IK immediately"), PoseDistance(Hands(Mesh), Rest) < .05);
	Info->Team = ETBTeam::Human;
	Human->CarriedDummy = nullptr;
	PoseFrames(Mesh);
	TestTrue(TEXT("Returning to human without a toy has no stale grip"), PoseDistance(Hands(Mesh), Rest) < .05);
	Human->CarriedDummy = Toys[0];
	PoseFrames(Mesh, 50);
	// A different skeleton with no humanoid hands must be safe even with a native post-process attached.
	// This is a transient fixture configuration, not a retarget or a Content edit.
	auto* Duck = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/ToyCollectionRealistic/Duck/SK_Duck"));
	auto* DuckIdle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ToyCollectionRealistic/Duck/AN_Idle"));
	if (!TestNotNull(TEXT("Existing alternate skeleton"), Duck) || !TestNotNull(TEXT("Matching alternate idle"), DuckIdle))
		return false;
	Mesh->SetOverridePostProcessAnimBP(UTBHumanPose::StaticClass(), false);
	Mesh->SetSkeletalMesh(Duck);
	Mesh->PlayAnimation(DuckIdle, false);
	Mesh->GetSingleNodeInstance()->SetPlaying(false);
	TestFalse(TEXT("Alternate skeleton lacks required human hands"), Mesh->DoesSocketExist(TEXT("hand_l")));
	TestNotNull(TEXT("Native post-process on alternate skeleton"), Mesh->GetPostProcessInstance());
	PoseFrames(Mesh, 3);
	for (const auto& Bone : Mesh->GetComponentSpaceTransforms())
		TestFalse(TEXT("Missing humanoid bones produce finite fallback transforms"), Bone.ContainsNaN());
	Mesh->SetSkeletalMesh(nullptr);
	Human->CarriedDummy = nullptr;
	Mesh->SetSkeletalMesh(Child);
	auto* BeforeRestore = Mesh->GetPostProcessInstance();
	AddInfo(FString::Printf(TEXT("Restore before ConfigureIdle: post=%s expected=%s, pose distance=%.6f"),
	                       *GetPathNameSafe(BeforeRestore ? BeforeRestore->GetClass() : nullptr),
	                       *GetPathNameSafe(Post), PoseDistance(Hands(Mesh), Rest)));
	ConfigureIdle();
	auto* RestoredPost = Mesh->GetPostProcessInstance();
	if (!TestTrue(TEXT("Restored compiled human post-process is actually installed"),
	              RestoredPost && RestoredPost->GetClass() == Post)) return false;
	if (!TestNotNull(TEXT("Restored post-process has its linked base-pose input"),
	                 RestoredPost->GetLinkedInputPoseNode())) return false;
	TestTrue(TEXT("Restored single-node base asset is the original idle"),
	         Mesh->GetSingleNodeInstance() && Mesh->GetSingleNodeInstance()->GetCurrentAsset() == Idle);
	PoseFrames(Mesh);
	const double RestoredDistance = PoseDistance(Hands(Mesh), Rest);
	AddInfo(FString::Printf(TEXT("Restore after one pose frame: post=%s, pose distance=%.6f, held distance=%.6f"),
	                       *GetPathNameSafe(RestoredPost->GetClass()), RestoredDistance, HeldDistance));
	TestTrue(TEXT("Mesh/animation reinitialization cannot retain the old carry pose"),
	         RestoredDistance < .05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBNormalToyGaitTest, "ToonStory.NormalAnimation.ToyGait",
                                 EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBNormalToyGaitTest::RunTest(const FString&)
{
	auto* World = AnimationTestWorld();
	if (!TestNotNull(TEXT("Standalone game world"), World)) return false;
	auto* Class = LoadClass<ATBToyCharacter>(nullptr, TEXT("/Game/Characters/Toys/BP_ToyCharacter.BP_ToyCharacter_C"));
	if (!TestNotNull(TEXT("Existing toy catalogue"), Class)) return false;
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT { for (auto* Actor : Fixtures) if (IsValid(Actor)) Actor->Destroy(); };
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Owner = World->SpawnActor<ATBCharacter>(ATBCharacter::StaticClass(), FVector(-12000, 0, 2000),
	                                          FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Toy presentation owner"), Owner)) return false;
	Fixtures.Add(Owner);
	Owner->SetActorTickEnabled(false);
	Owner->SetActorEnableCollision(false);
	Owner->GetCharacterMovement()->SetComponentTickEnabled(false);
	auto* Info = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Toy fixture state"), Info)) return false;
	Fixtures.Add(Info);
	Info->Team = ETBTeam::Toy;
	Owner->SetPlayerState(Info);
	Spawn.Owner = Owner;
	int32 TestedMeshes = 0;
	for (auto VisualClass : Class->GetDefaultObject<ATBToyCharacter>()->ToyCatalogue)
	{
		auto* Visual = World->SpawnActor<AActor>(VisualClass, Spawn);
		if (!TestNotNull(TEXT("Catalogue visual"), Visual)) return false;
		Fixtures.Add(Visual);
		Visual->SetActorTickEnabled(false);
		TBToyPresentation::Initialize(Visual);
		if (Cast<ATBToyCarVisual>(Visual)) continue; // Car has no skeletal gait; existing appearance coverage remains.
		TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
		for (auto* Part : Parts)
		{
			if (Part->LeaderPoseComponent.IsValid()) continue;
			auto* Anim = Part->GetSingleNodeInstance();
			if (!TestNotNull(TEXT("Initialized single-node locomotion"), Anim)) return false;
			if (!TestNotNull(TEXT("Existing locomotion BlendSpace"), Cast<UBlendSpace>(Anim->GetCurrentAsset()))) return false;
			++TestedMeshes;
			float Input64 = 0, Rate64 = 0, Input50 = 0;
			for (float Speed : {0.f, 50.f, 64.f, 65.f, 66.f, 120.f, 0.f})
			{
				Owner->GetCharacterMovement()->Velocity = FVector(Speed, 0, 0);
				TBToyPresentation::Animate(Visual, Speed, false);
				PoseFrames(Part);
				FVector Input, Filtered;
				Anim->GetBlendSpaceState(Input, Filtered);
				TestTrue(TEXT("Finite, forward cadence"), FMath::IsFinite(Anim->GetPlayRate()) && Anim->GetPlayRate() > 0);
				TestFalse(TEXT("Moving and idle are not paused"), Part->bPauseAnims);
				if (Speed == 0) TestTrue(TEXT("Idle sample preserved"), FMath::IsNearlyZero(Input.X));
				if (Speed == 0 && Part->GetSkeletalMeshAsset()->GetFName() == TEXT("SK_ReconField"))
				{
					// 歩行から戻った後も、後処理を止めずに全身が静止する。
					PoseFrames(Part, 30);
					const auto Idle = Part->GetComponentSpaceTransforms();
					PoseFrames(Part, 60);
					const auto& Later = Part->GetComponentSpaceTransforms();
					bool Still = !Idle.IsEmpty() && Idle.Num() == Later.Num();
					for (int32 Bone = 0; Still && Bone < Idle.Num(); ++Bone)
						Still = Idle[Bone].Equals(Later[Bone], .001);
					TestTrue(TEXT("兵士の待機中は全身が静止する"), Still);
				}
				if (Speed == 50) Input50 = Input.X;
				if (Speed == 64) { Input64 = Input.X; Rate64 = Anim->GetPlayRate(); }
				if (Speed == 66)
				{
					TestTrue(TEXT("Walk/run input continuous through 65"), Input.X >= Input64 && Input.X - Input64 < 5.);
					TestTrue(TEXT("Cadence continuous through 65"), FMath::Abs(Anim->GetPlayRate() - Rate64) < .1f);
				}
			}
			Owner->GetCharacterMovement()->Velocity = FVector(-50, 0, 0);
			TBToyPresentation::Animate(Visual, 50, false);
			FVector Input, Filtered;
			Anim->GetBlendSpaceState(Input, Filtered);
			TestTrue(TEXT("Backward travel reverses the same gait"), Anim->GetPlayRate() < 0 && FMath::IsNearlyEqual(float(Input.X), Input50));
			Info->bFrozen = true;
			TBToyPresentation::Animate(Visual, 50, true);
			TestTrue(TEXT("Frozen pose paused"), Part->bPauseAnims);
			Anim = Part->GetSingleNodeInstance();
			TestTrue(TEXT("Frozen selects authored rest sequence"), Anim && Cast<UAnimSequence>(Anim->GetCurrentAsset()));
			if (Anim) TestTrue(TEXT("Frozen rest starts at zero"), FMath::IsNearlyZero(Anim->GetCurrentTime()));
			Info->bFrozen = false;
			TBToyPresentation::Animate(Visual, 50, false);
			Anim = Part->GetSingleNodeInstance();
			TestTrue(TEXT("Thaw restores locomotion"), Anim && Cast<UBlendSpace>(Anim->GetCurrentAsset()) && !Part->bPauseAnims);
			if (Anim) TestTrue(TEXT("Thaw preserves backward playback"), Anim->GetPlayRate() < 0);
		}
	}
	TestTrue(TEXT("Skeletal catalogue entries tested"), TestedMeshes >= 7);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBHumanLookTest, "ToonStory.NormalAnimation.HumanLook",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBHumanLookTest::RunTest(const FString&)
{
	auto* World = AnimationTestWorld();
	auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	if (!TestNotNull(TEXT("Standalone pose fixture world/state"), State)) return false;
	const ETBPhase OriginalPhase = State->Phase;
	const auto OriginalPreparation = State->HidePreparation;
	const double OriginalEnd = State->EndTime;
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT
	{
		for (auto* Actor : Fixtures) if (IsValid(Actor)) Actor->Destroy();
		State->Phase = OriginalPhase; State->HidePreparation = OriginalPreparation; State->EndTime = OriginalEnd;
	};
	// Only a presentation fixture: normal Mode start/rematch and actual network delivery remain integration QA.
	State->Phase = ETBPhase::Playing; State->HidePreparation.bValid = true; State->HidePreparation.bHiding = false;
	++State->HidePreparation.Round; State->EndTime = World->GetTimeSeconds() + 600;
	FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto MakeBody = [&](FVector Location)
	{
		auto* Body = World->SpawnActor<ATBCharacter>(ATBCharacter::StaticClass(), Location, FRotator::ZeroRotator, Spawn);
		if (Body)
		{
			Fixtures.Add(Body); Body->SetActorTickEnabled(false); Body->SetActorEnableCollision(false);
			Body->GetCharacterMovement()->SetComponentTickEnabled(false);
		}
		return Body;
	};
	auto* Source = MakeBody(FVector(-14000, 0, 2000));
	auto* Proxy = MakeBody(FVector(-14500, 0, 2000));
	auto* Controller = World->SpawnActor<AAIController>();
	auto* Player = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Source human"), Source) || !TestNotNull(TEXT("Simulated peer human"), Proxy) ||
	    !TestNotNull(TEXT("Pose source controller"), Controller) || !TestNotNull(TEXT("Pose source state"), Player)) return false;
	Fixtures.Add(Controller); Fixtures.Add(Player);
	Player->Team = ETBTeam::Human; Player->SetOwner(Controller); Controller->SetPlayerState(Player);
	Controller->Possess(Source); Source->ApplyState();
	Proxy->SetPlayerState(Player); Proxy->ApplyState(); Proxy->SetRole(ROLE_SimulatedProxy);
	auto* Mesh = Proxy->GetMesh();
	auto* Child = Mesh->GetSkeletalMeshAsset();
	auto* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ChildAnimation/Child_MM_Idle"));
	auto* Post = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/ChildAnimation/ABP_TBHumanPose.ABP_TBHumanPose_C"));
	if (!TestNotNull(TEXT("Configured human mesh"), Child) || !TestNotNull(TEXT("Existing idle"), Idle) ||
	    !TestNotNull(TEXT("Existing compiled human post-process"), Post)) return false;
	auto Configure = [&]()
	{
		Mesh->SetOverridePostProcessAnimBP(Post, true); Mesh->PlayAnimation(Idle, false);
		Mesh->GetSingleNodeInstance()->SetPosition(0, false); Mesh->GetSingleNodeInstance()->SetPlaying(false);
		Mesh->bPauseAnims = false;
	};
	Configure();
	if (!TestTrue(TEXT("Real linked-input HumanPose is installed"), Cast<UTBHumanPose>(Mesh->GetPostProcessInstance()) &&
	    Mesh->GetPostProcessInstance()->GetLinkedInputPoseNode())) return false;
	const auto& Ref = Child->GetRefSkeleton();
	const int32 Head = Ref.FindBoneIndex(TEXT("head"));
	if (!TestTrue(TEXT("Configured child exposes the required head/neck/torso chain"), Head != INDEX_NONE &&
	    Ref.FindBoneIndex(TEXT("neck_01")) != INDEX_NONE && Ref.FindBoneIndex(TEXT("spine_03")) != INDEX_NONE)) return false;
	FTransform RefHead = FTransform::Identity;
	for (int32 Bone = Head; Bone != INDEX_NONE; Bone = Ref.GetParentIndex(Bone)) RefHead = RefHead * Ref.GetRefBonePose()[Bone];
	const FVector FaceAxis = RefHead.GetRotation().UnrotateVector(FVector::YAxisVector);
	auto Face = [&]() { return Mesh->GetSocketQuaternion(TEXT("head")).RotateVector(FaceAxis).GetSafeNormal(); };
	auto BoneRotations = [&]()
	{
		TArray<FQuat> Result;
		for (FName Bone : {FName(TEXT("spine_03")), FName(TEXT("neck_01")), FName(TEXT("head"))})
			Result.Add(Mesh->GetSocketTransform(Bone, RTS_ParentBoneSpace).GetRotation());
		return Result;
	};
	FTBHumanLookSnapshot Read;
	TestFalse(TEXT("Unreceived peer snapshot does not substitute actor yaw for the real gaze"), Proxy->GetHumanLook(Read));
	PoseFrames(Mesh, 3);
	const auto Natural = BoneRotations();
	auto Publish = [&]()
	{
		Source->UpdateHumanLook(); Proxy->HumanLook = Source->HumanLook; Proxy->OnRep_HumanLook();
	};
	auto Aim = [&](FRotator Rotation)
	{
		Controller->SetControlRotation(Rotation); Publish();
	};
	Aim(FRotator::ZeroRotator); PoseFrames(Mesh, 90);
	TestTrue(TEXT("Ref-pose face basis aligns the configured child with actual forward gaze"), FVector::DotProduct(Face(), FVector::ForwardVector) > .995);
	TestTrue(TEXT("Simulated peer has no controller"), Proxy->GetController() == nullptr);
	TestTrue(TEXT("Authority samples exactly the same ControlRotation used by gaze judging"), Source->GetHumanLook(Read) && Read.View.Equals(Controller->GetControlRotation(), .01));
	Aim(FRotator(0, 45, 0)); PoseFrames(Mesh);
	const double FirstStep = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Face(), FVector::ForwardVector), -1., 1.)));
	TestTrue(TEXT("First look step is visible but interpolated rather than a full snap"), FirstStep > 1 && FirstStep < 44);
	PoseFrames(Mesh, 90);
	TestTrue(TEXT("Peer head follows yaw independently of an unchanged actor yaw"),
	    FMath::Abs(Proxy->GetActorRotation().Yaw) < .01 && FVector::DotProduct(Face(), FRotator(0, 45, 0).Vector()) > .995);
	const auto Turned = BoneRotations();
	TestTrue(TEXT("Torso visibly contributes to the turn"), Turned[0].AngularDistance(Natural[0]) > .03);
	TestTrue(TEXT("Neck visibly contributes to the turn"), Turned[1].AngularDistance(Natural[1]) > .03);
	for (const FRotator& Direction : {FRotator(0, -45, 0), FRotator(35, 0, 0), FRotator(-45, 0, 0), FRotator(-30, 35, 0)})
	{
		Aim(Direction); PoseFrames(Mesh, 90);
		TestTrue(FString::Printf(TEXT("Evaluated head face follows left/right/up/down %s"), *Direction.ToCompactString()),
		    FVector::DotProduct(Face(), Direction.Vector()) > .995);
	}
	Proxy->SetActorRotation(FRotator(0, 170, 0)); Aim(FRotator(0, 179, 0)); PoseFrames(Mesh, 120);
	TestTrue(TEXT("Near-wrap world gaze is reached with a matching body heading"), FVector::DotProduct(Face(), FRotator(0, 179, 0).Vector()) > .995);
	Aim(FRotator(0, -179, 0)); PoseFrames(Mesh);
	const double WrapStep = FMath::FindDeltaAngleDegrees(179., Face().Rotation().Yaw);
	TestTrue(TEXT("179 to -179 interpolates the short two-degree path"), WrapStep > 0 && WrapStep < 2);
	PoseFrames(Mesh, 90);
	TestTrue(TEXT("Wrapped gaze converges without a full spin"), FVector::DotProduct(Face(), FRotator(0, -179, 0).Vector()) > .995);
	Proxy->SetActorRotation(FRotator::ZeroRotator); Aim(FRotator(0, 45, 0)); PoseFrames(Mesh, 120);
	for (double BodyYaw : {10., 25., 45., 65.})
	{
		Proxy->SetActorRotation(FRotator(0, BodyYaw, 0)); PoseFrames(Mesh);
		TestTrue(TEXT("Root following the view does not drag the head away from its world gaze"),
		    FVector::DotProduct(Face(), FRotator(0, 45, 0).Vector()) > .995);
	}
	Proxy->SetActorRotation(FRotator::ZeroRotator);
	Aim(FRotator(89, 179, 0)); PoseFrames(Mesh, 120);
	const auto Limited = BoneRotations();
	const double MaxAngle[] = {19., 28.5, 47.5};
	for (int32 Part = 0; Part < 3; ++Part)
		TestTrue(TEXT("Each joint remains inside its bounded correction"), FMath::RadiansToDegrees(Limited[Part].AngularDistance(Natural[Part])) <= MaxAngle[Part] + .1);
	TestTrue(TEXT("Extreme view remains a finite anatomically bounded face direction"), !Face().ContainsNaN() &&
	    FMath::Abs(Face().Rotation().Yaw) <= 86 && FMath::Abs(Face().Rotation().Pitch) <= 76);
	Aim(FRotator(0, 30, 0)); Proxy->bIsCrouched = true; PoseFrames(Mesh, 90);
	TestTrue(TEXT("Crouch leg IK preserves head gaze"), FVector::DotProduct(Face(), FRotator(0, 30, 0).Vector()) > .995);
	Proxy->bIsCrouched = false;
	auto* Toy = World->SpawnActor<ATBDummyToy>();
	if (!TestNotNull(TEXT("Carry/look fixture"), Toy)) return false;
	Fixtures.Add(Toy); Toy->SetActorTickEnabled(false); Toy->SetActorEnableCollision(false);
	Toy->Visual->SetChildActorClass(ATBToyCarVisual::StaticClass()); Proxy->CarriedDummy = Toy;
	FVector Left, Right;
	if (!TestTrue(TEXT("Real carried prop exposes both contact targets"), TBToyPresentation::CarryContacts(Proxy, Left, Right))) return false;
	Aim(FRotator(-20, 35, 0)); PoseFrames(Mesh, 90);
	TestTrue(TEXT("Carry IK does not erase head direction"), FVector::DotProduct(Face(), FRotator(-20, 35, 0).Vector()) > .995);
	TestTrue(TEXT("Arms keep left/right palm contacts after torso look correction"),
	    FVector::Distance(Mesh->GetSocketLocation(TEXT("middle_01_l")), Left) < 8 &&
	    FVector::Distance(Mesh->GetSocketLocation(TEXT("middle_01_r")), Right) < 8);
	Toy->Visual->SetChildActorClass(nullptr); PoseFrames(Mesh, 60);
	TestTrue(TEXT("Missing carry contacts cannot skip valid head look"), FVector::DotProduct(Face(), FRotator(-20, 35, 0).Vector()) > .995);
	Proxy->CarriedDummy = nullptr;
	Player->bFrozen = true; Aim(FRotator(20, -30, 0)); PoseFrames(Mesh, 90);
	TestTrue(TEXT("A valid human gaze remains readable with a frozen flag; it does not use toy pause rules"),
	    FVector::DotProduct(Face(), FRotator(20, -30, 0).Vector()) > .995);
	Player->bFrozen = false;
	auto NaturalAgain = [&]()
	{
		PoseFrames(Mesh, 3); const auto Current = BoneRotations();
		for (int32 Part = 0; Part < 3; ++Part)
			TestTrue(TEXT("Invalid look cannot retain previous joint correction"), Current[Part].AngularDistance(Natural[Part]) < .001);
	};
	Player->Team = ETBTeam::Toy; Player->ToyState = ETBToyState::Boxed;
	TestFalse(TEXT("Role change including storage invalidates old human snapshot"), Proxy->GetHumanLook(Read)); NaturalAgain();
	Player->Team = ETBTeam::Human; Publish(); PoseFrames(Mesh, 90);
	State->HidePreparation.Round++; TestFalse(TEXT("New round rejects a previous-round view"), Proxy->GetHumanLook(Read)); NaturalAgain();
	Publish(); PoseFrames(Mesh, 90);
	State->HidePreparation.bHiding = true; TestFalse(TEXT("Preparation cannot reuse a previous gaze"), Proxy->GetHumanLook(Read)); NaturalAgain();
	State->HidePreparation.bHiding = false; Publish(); PoseFrames(Mesh, 90);
	const auto Previous = Source->HumanLook;
	Controller->UnPossess(); Proxy->HumanLook = Source->HumanLook; Proxy->OnRep_HumanLook();
	TestFalse(TEXT("Unpossess immediately publishes invalid view"), Source->HumanLook.bValid);
	TestFalse(TEXT("Received unpossess invalidates peer look"), Proxy->GetHumanLook(Read)); NaturalAgain();
	Proxy->HumanLook = Previous; Proxy->OnRep_HumanLook();
	TestFalse(TEXT("An older possession snapshot cannot revive the previous view"), Proxy->GetHumanLook(Read));
	Controller->Possess(Source); Aim(FRotator(0, 45, 0));
	TestTrue(TEXT("Repossess has a distinct valid generation"), Source->HumanLook.bValid && Source->HumanLook.Possession != Previous.Possession);
	PoseFrames(Mesh); const double NewFirstStep = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Face(), FVector::ForwardVector), -1., 1.)));
	TestTrue(TEXT("Repossess starts fresh interpolation rather than retaining the previous aim"), NewFirstStep > 1 && NewFirstStep < 44);
	PoseFrames(Mesh, 90);
	Proxy->HumanLook.Player = nullptr; TestFalse(TEXT("Unresolved snapshot player stays invalid"), Proxy->GetHumanLook(Read)); NaturalAgain();
	auto* OtherPlayer = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Unrelated player reference fixture"), OtherPlayer)) return false;
	Fixtures.Add(OtherPlayer); OtherPlayer->Team = ETBTeam::Human; Proxy->HumanLook.Player = OtherPlayer;
	TestFalse(TEXT("Resolved but mismatched player reference cannot supply another human's look"), Proxy->GetHumanLook(Read));
	Publish(); State->EndTime = 0;
	TestFalse(TEXT("Unstarted deadline cannot revive a stale human view"), Proxy->GetHumanLook(Read));
	State->EndTime = State->GetServerWorldTimeSeconds() - 1;
	TestFalse(TEXT("Expired server deadline invalidates the human view"), Proxy->GetHumanLook(Read));
	State->EndTime = State->GetServerWorldTimeSeconds() + 600;
	Publish(); State->Phase = ETBPhase::Results; TestFalse(TEXT("Results invalidates the old gaze"), Proxy->GetHumanLook(Read)); NaturalAgain();
	State->Phase = ETBPhase::Playing; Publish();
	// Native post-process on an incompatible mesh: no guessed head-axis or old look survives the asset swap.
	auto* Duck = LoadObject<USkeletalMesh>(nullptr, TEXT("/Game/Characters/ToyCollectionRealistic/Duck/SK_Duck"));
	auto* DuckIdle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ToyCollectionRealistic/Duck/AN_Idle"));
	if (!TestNotNull(TEXT("Existing missing-chain fallback mesh"), Duck) || !TestNotNull(TEXT("Matching fallback idle"), DuckIdle)) return false;
	Mesh->SetOverridePostProcessAnimBP(UTBHumanPose::StaticClass(), false); Mesh->SetSkeletalMesh(Duck); Mesh->PlayAnimation(DuckIdle, false);
	Mesh->GetSingleNodeInstance()->SetPlaying(false); PoseFrames(Mesh, 3);
	for (const auto& Bone : Mesh->GetComponentSpaceTransforms()) TestFalse(TEXT("Missing human chain keeps finite fallback pose"), Bone.ContainsNaN());
	Mesh->SetSkeletalMesh(nullptr); Mesh->SetSkeletalMesh(Child); Configure(); PoseFrames(Mesh, 90);
	TestTrue(TEXT("Restored mesh derives a fresh face basis and view"), FVector::DotProduct(Face(), FRotator(0, 45, 0).Vector()) > .995);
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBEmoteTest, "ToonStory.NormalAnimation.Emotes",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBEmoteTest::RunTest(const FString&)
{
	auto* World = AnimationTestWorld(); auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	if (!TestNotNull(TEXT("Isolated standalone emote fixture world"), State)) return false;
	const auto OriginalPhase = State->Phase; const auto OriginalHide = State->HidePreparation; const double OriginalEnd = State->EndTime;
	const auto OriginalWinner = State->Winner;
	const bool bOriginalTravelPending = State->bTravelPending;
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT
	{
		for (auto* Actor : Fixtures)
			if (IsValid(Actor))
			{
				// Simulated proxies also belong to this standalone fixture; restore authority for destruction.
				Actor->SetRole(ROLE_Authority);
				TestTrue(TEXT("Emote fixture actor is removed"), Actor->Destroy());
			}
		State->Phase = OriginalPhase; State->HidePreparation = OriginalHide; State->EndTime = OriginalEnd;
		State->Winner = OriginalWinner;
		State->bTravelPending = bOriginalTravelPending;
	};
	State->Phase = ETBPhase::Playing; State->HidePreparation.bValid = true; State->HidePreparation.bHiding = false;
	++State->HidePreparation.Round; State->EndTime = State->GetServerWorldTimeSeconds() + 600;
	auto* Floor = World->SpawnActor<AActor>(); Fixtures.Add(Floor);
	auto* Surface = NewObject<UBoxComponent>(Floor); Floor->SetRootComponent(Surface);
	Surface->SetBoxExtent(FVector(600, 400, 5)); Surface->SetCollisionProfileName(TEXT("BlockAll")); Surface->RegisterComponent();
	Floor->SetActorLocation(FVector(-16000, 0, 1900));
	auto* Controller = World->SpawnActor<AAIController>(); auto* Player = World->SpawnActor<ATBPlayerState>();
	if (!Controller || !Player) return false;
	Fixtures.Add(Controller); Fixtures.Add(Player); Controller->SetPlayerState(Player); Player->SetOwner(Controller);
	State->AddPlayerState(Player);
	Player->Team = ETBTeam::Human;
	FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto MakeBody = [&](UClass* Class, double X)
	{
		auto* Body = World->SpawnActor<ATBCharacter>(Class, FVector(X, 0, 2000), FRotator::ZeroRotator, Spawn);
		if (Body)
		{
			Fixtures.Add(Body); Body->SetActorTickEnabled(false); Body->GetCharacterMovement()->SetComponentTickEnabled(false);
		}
		return Body;
	};
	auto Stand = [&](ATBCharacter* Body)
	{
		Body->SetActorLocation(FVector(Body->GetActorLocation().X, 0, 1905 + Body->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.15));
		Body->GetCharacterMovement()->SetMovementMode(MOVE_Walking); Body->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	};
	auto* Source = MakeBody(ATBCharacter::StaticClass(), -15900); auto* Proxy = MakeBody(ATBCharacter::StaticClass(), -16200);
	if (!Source || !Proxy) return false;
	Controller->Possess(Source); Proxy->SetPlayerState(Player); Source->ApplyState(); Proxy->ApplyState();
	Stand(Source); Stand(Proxy); Proxy->SetRole(ROLE_SimulatedProxy);
	auto* Idle = LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ChildAnimation/Child_MM_Idle"));
	auto* Post = LoadClass<UAnimInstance>(nullptr, TEXT("/Game/Characters/ChildAnimation/ABP_TBHumanPose.ABP_TBHumanPose_C"));
	if (!TestNotNull(TEXT("Existing human idle"), Idle) || !TestNotNull(TEXT("Existing compiled human post-process"), Post)) return false;
	auto* HumanMesh = Proxy->GetMesh(); HumanMesh->SetOverridePostProcessAnimBP(Post, true); HumanMesh->PlayAnimation(Idle, false);
	HumanMesh->GetSingleNodeInstance()->SetPlaying(false); HumanMesh->GetSingleNodeInstance()->SetPosition(0, false);
	Controller->SetControlRotation(FRotator(-15, 30, 0)); Source->UpdateHumanLook(); Proxy->HumanLook = Source->HumanLook; Proxy->OnRep_HumanLook();
	PoseFrames(HumanMesh, 90); const FHands HumanRest = Hands(HumanMesh);
	const auto& HumanRef = HumanMesh->GetSkeletalMeshAsset()->GetRefSkeleton(); FTransform HeadRef = FTransform::Identity;
	for (int32 Bone = HumanRef.FindBoneIndex(TEXT("head")); Bone != INDEX_NONE; Bone = HumanRef.GetParentIndex(Bone)) HeadRef = HeadRef * HumanRef.GetRefBonePose()[Bone];
	const FVector FaceAxis = HeadRef.GetRotation().UnrotateVector(FVector::YAxisVector);
	FTBEmoteSample Sample;
	// Synchronous pose/state test: payload delivery and elapsed time are injected, never reported as network/input proof.
	auto Start = [&](ETBEmoteKind Kind)
	{
		Source->CancelEmote(); Source->Emote.NextAllowedAt = 0; Source->Emotes.LastEmoteCancelFrame = MAX_uint64;
		Source->GetCharacterMovement()->Velocity = FVector::ZeroVector; Source->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
		Source->UpdateHumanLook();
		return TestTrue(TEXT("Eligible authority accepts a fresh emote"), Source->TryEmote(Kind));
	};
	auto Deliver = [&](float Progress = .31f)
	{
		Proxy->HumanLook = Source->HumanLook; Proxy->OnRep_HumanLook();
		Proxy->Emote = Source->Emote;
		const double Duration = Proxy->Emote.EndsAt - Proxy->Emote.StartsAt;
		Proxy->Emote.StartsAt = State->GetServerWorldTimeSeconds() - Duration * Progress;
		Proxy->Emote.EndsAt = Proxy->Emote.StartsAt + Duration; Proxy->OnRep_Emote();
	};
	for (ETBEmoteKind Kind : {ETBEmoteKind::Wave, ETBEmoteKind::Cheer, ETBEmoteKind::Dance, ETBEmoteKind::WildDance, ETBEmoteKind::Surprise})
	{
		if (!Start(Kind)) return false;
		const FTransform Root = Proxy->GetActorTransform(); const double Half = Proxy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		const FQuat RestJaw = HumanMesh->GetSocketQuaternion(TEXT("cc_base_jawroot"));
		Deliver(); TestTrue(TEXT("Peer reconstructs active elapsed emote"), Proxy->GetEmoteSample(Sample) && Sample.Kind == Kind && FMath::IsNearlyEqual(Sample.Progress, .31f, .001f));
		PoseFrames(HumanMesh, 90);
		if (Kind == ETBEmoteKind::Surprise)
		{
			auto* Face = HumanMesh->GetPostProcessInstance();
			if (!TestNotNull(TEXT("Human surprise post-process"), Face)) return false;
			TestTrue(TEXT("Surprise opens the mouth and widens both eyes"), Face->GetCurveValue(TEXT("Jaw_Open")) > .3f &&
			    Face->GetCurveValue(TEXT("Eye_Wide_L")) > .5f && Face->GetCurveValue(TEXT("Eye_Wide_R")) > .5f);
			TestTrue(TEXT("The skinned jaw opens as well as its corrective morph"),
			    RestJaw.AngularDistance(HumanMesh->GetSocketQuaternion(TEXT("cc_base_jawroot"))) > FMath::DegreesToRadians(8.));
		}
		TestTrue(TEXT("Human arms/body visibly differ from ordinary idle"), PoseDistance(Hands(HumanMesh), HumanRest) > .5);
		TestTrue(TEXT("Real human view direction survives emote composition"), FVector::DotProduct(HumanMesh->GetSocketQuaternion(TEXT("head")).RotateVector(FaceAxis), Controller->GetControlRotation().Vector()) > .995);
		TestTrue(TEXT("Emote cannot move the actor or change its capsule"), Proxy->GetActorTransform().Equals(Root, .001) && Proxy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() == Half);
		Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote(); PoseFrames(HumanMesh, 4);
		TestTrue(TEXT("Cancellation restores the unchanged normal base pose"), PoseDistance(Hands(HumanMesh), HumanRest) < .05);
		if (Kind == ETBEmoteKind::Surprise)
		{
			TestTrue(TEXT("Cancelling surprise also clears the face"), FMath::IsNearlyZero(HumanMesh->GetPostProcessInstance()->GetCurveValue(TEXT("Jaw_Open"))));
			TestTrue(TEXT("Cancelling surprise restores the jaw"), RestJaw.AngularDistance(HumanMesh->GetSocketQuaternion(TEXT("cc_base_jawroot"))) < .01);
		}
	}
	if (!Start(ETBEmoteKind::HairDisappear)) return false;
	Deliver(); PoseFrames(HumanMesh, 90);
	TestTrue(TEXT("Hair disappearance preserves the normal body pose"), PoseDistance(Hands(HumanMesh), HumanRest) < .05);
	Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote();
	for (const auto& Look : GetDefault<UTBDataSettings>()->HumanAppearances)
	{
		Player->HumanAppearance = Look; Proxy->ApplyState();
		auto* Assembly = Proxy->HumanVisual->GetChildActor();
		if (!TestNotNull(TEXT("Hair emote human assembly"), Assembly)) return false;
		UPrimitiveComponent* Hair = nullptr;
		for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Assembly))
			if (Part->GetFName() == TEXT("Hair")) Hair = Part;
		if (!TestNotNull(TEXT("Scalp hair exists"), Hair)) return false;
		TestTrue(TEXT("Scalp hair keeps shadow resources for first-person reflections"), Hair->bCastHiddenShadow);
		for (bool OriginallyHidden : {false, true})
		for (bool OriginallyShadowed : {false, true})
		{
			Hair->SetHiddenInGame(OriginallyHidden);
			Hair->SetCastHiddenShadow(OriginallyShadowed);
			if (!Start(ETBEmoteKind::HairDisappear)) return false;
			Deliver(); Proxy->UpdateHairEmote();
			TestTrue(TEXT("Peer hides scalp hair during emote"), Hair->bHiddenInGame);
			TestFalse(TEXT("Disappearing scalp hair cannot leave a hidden shadow"), Hair->bCastHiddenShadow);
			Deliver(1.01f); Proxy->UpdateHairEmote();
			TestEqual(TEXT("Expiry restores previous hair visibility"), bool(Hair->bHiddenInGame), OriginallyHidden);
			TestEqual(TEXT("Expiry restores previous hair shadow visibility"), bool(Hair->bCastHiddenShadow), OriginallyShadowed);
			if (!Start(ETBEmoteKind::HairDisappear)) return false;
			Deliver(); Proxy->UpdateHairEmote();
			Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote(); Proxy->UpdateHairEmote();
			TestEqual(TEXT("Cancellation restores previous hair visibility"), bool(Hair->bHiddenInGame), OriginallyHidden);
			TestEqual(TEXT("Cancellation restores previous hair shadow visibility"), bool(Hair->bCastHiddenShadow), OriginallyShadowed);
		}
		Hair->SetHiddenInGame(false);
		Hair->SetCastHiddenShadow(true);
	}
	// Replacing the appearance during the emote must not retain the old groom state.
	if (!Start(ETBEmoteKind::HairDisappear)) return false;
	Deliver(); Proxy->UpdateHairEmote();
	Player->HumanAppearance = GetDefault<UTBDataSettings>()->HumanAppearances[0];
	Proxy->ApplyState();
	Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote(); Proxy->UpdateHairEmote();
	for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Proxy->HumanVisual->GetChildActor()))
		if (Part->GetFName() == TEXT("Hair"))
			TestTrue(TEXT("Appearance replacement restores the new hair and its reflection support"),
			    !Part->bHiddenInGame && Part->bCastHiddenShadow);
	TestTrue(TEXT("Appearance replacement releases saved groom state"), Proxy->Emotes.EmoteHairVisibility.IsEmpty());
	// Lobby avatars use the human appearance before a match assigns a team.
	State->Phase = ETBPhase::Lobby; Player->Team = ETBTeam::None;
	Source->ApplyState(); Proxy->ApplyState(); Stand(Source); Stand(Proxy);
	if (!Start(ETBEmoteKind::HairDisappear)) return false;
	Deliver(); Proxy->UpdateHairEmote();
	TestTrue(TEXT("Unassigned lobby avatar presents the hair emote"), Proxy->GetEmoteSample(Sample) && Sample.Kind == ETBEmoteKind::HairDisappear);
	for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Proxy->HumanVisual->GetChildActor()))
		if (Part->GetFName() == TEXT("Hair")) TestTrue(TEXT("Lobby scalp hair is hidden"), Part->bHiddenInGame);
	State->bTravelPending = true;
	TestFalse(TEXT("Lobby travel still blocks hair emotes"), Source->EmoteGameplayEligible());
	Proxy->UpdateHairEmote();
	for (auto* Part : TInlineComponentArray<UPrimitiveComponent*>(Proxy->HumanVisual->GetChildActor()))
		if (Part->GetFName() == TEXT("Hair")) TestFalse(TEXT("Lobby travel restores hair"), Part->bHiddenInGame);
	State->bTravelPending = false; State->Phase = ETBPhase::Playing;
	TestFalse(TEXT("Unassigned player cannot use the hair emote during a match"), Source->SupportsEmoteKind(ETBEmoteKind::HairDisappear));
	Player->Team = ETBTeam::Human;
	Player->HumanAppearance.Reset(); Proxy->ApplyState();
	State->Phase = ETBPhase::Results; State->Winner = ETBWinner::Humans;
	if (!Start(ETBEmoteKind::Cheer)) return false;
	Deliver();
	TestTrue(TEXT("Remote winner presents a results emote"), Proxy->GetEmoteSample(Sample));
	State->bTravelPending = true;
	TestFalse(TEXT("Travel blocks new results emotes"), Source->EmoteGameplayEligible());
	State->bTravelPending = false;
	State->Phase = ETBPhase::Playing; State->Winner = OriginalWinner;
	if (!Start(ETBEmoteKind::Dance)) return false;
	Source->CrouchPressed();
	auto* Move = Source->GetCharacterMovement();
	TestTrue(TEXT("Dance allows the normal crouch input"), Move->bWantsToCrouch != 0);
	TestFalse(TEXT("A pending crouch immediately suppresses the emote pose"), Source->GetEmoteSample(Sample));
	Move->Crouch(false);
	TestTrue(TEXT("The character crouches and cancels the dance"), Source->bIsCrouched && !Source->Emote.bActive);
	Source->Emote.NextAllowedAt = 0; Source->Emotes.LastEmoteCancelFrame = MAX_uint64;
	TestFalse(TEXT("A crouched character cannot start an emote"), Source->TryEmote(ETBEmoteKind::Wave));
	Source->CrouchReleased(); Move->UnCrouch(false);
	TestFalse(TEXT("Standing again does not resume the dance"), Source->Emote.bActive);
	Start(ETBEmoteKind::Wave); const double Cooldown = Source->Emote.NextAllowedAt;
	TestFalse(TEXT("Invalid ID is rejected"), Source->TryEmote(static_cast<ETBEmoteKind>(255)));
	TestFalse(TEXT("Repeating the active gesture does not restart it"), Source->TryEmote(ETBEmoteKind::Wave));
	TestEqual(TEXT("Rejected requests never extend cooldown"), Source->Emote.NextAllowedAt, Cooldown);
	Deliver(); const auto ReplacedWave = Proxy->Emote;
	TestTrue(TEXT("A different gesture replaces an active one immediately"), Source->TryEmote(ETBEmoteKind::Dance));
	Deliver();
	TestTrue(TEXT("Peer presents the replacement gesture"), Proxy->GetEmoteSample(Sample) && Sample.Kind == ETBEmoteKind::Dance);
	Proxy->Emote = ReplacedWave; Proxy->OnRep_Emote();
	TestFalse(TEXT("Delayed replaced gesture cannot reappear"), Proxy->GetEmoteSample(Sample));
	Source->Emote.StartsAt = State->GetServerWorldTimeSeconds() - ATBCharacter::EmoteDuration(ETBEmoteKind::Dance);
	Source->Emote.EndsAt = State->GetServerWorldTimeSeconds();
	TestTrue(TEXT("The same gesture can start again at its exact end boundary"), Source->TryEmote(ETBEmoteKind::Dance));
	TestEqual(TEXT("Natural expiry introduces no cooldown"), Source->Emote.NextAllowedAt, 0.0);
	TestFalse(TEXT("A proxy cannot authoritatively start an emote"), Proxy->TryEmote(ETBEmoteKind::Wave));
	Deliver(); Proxy->GetCharacterMovement()->Velocity = FVector(3, 0, 0);
	Proxy->UpdateEmote();
	TestFalse(TEXT("First payload waits for replicated stop"), Proxy->GetEmoteSample(Sample));
	Proxy->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	TestTrue(TEXT("Replicated stop allows the unseen revision to start"), Proxy->GetEmoteSample(Sample));
	Deliver(); TestTrue(TEXT("Peer initially presents the active revision"), Proxy->GetEmoteSample(Sample));
	Proxy->GetCharacterMovement()->Velocity = FVector(3, 0, 0); TestFalse(TEXT("Local movement immediately stops presentation"), Proxy->GetEmoteSample(Sample));
	Proxy->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	TestFalse(TEXT("Standing again cannot revive locally cancelled revision"), Proxy->GetEmoteSample(Sample));
	Source->GetCharacterMovement()->Velocity = FVector(3, 0, 0); Source->UpdateEmote();
	TestFalse(TEXT("Authority movement publishes cancellation"), Source->Emote.bActive);
	Source->GetCharacterMovement()->Velocity = FVector::ZeroVector; Source->Emote.NextAllowedAt = 0;
	TestFalse(TEXT("A same-frame cancellation cannot immediately restart"), Source->TryEmote(ETBEmoteKind::Wave));
	Start(ETBEmoteKind::Cheer); Deliver(); const auto OldStart = Proxy->Emote;
	Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote();
	Proxy->Emote = OldStart; Proxy->OnRep_Emote(); TestFalse(TEXT("Delayed old start cannot override cancellation watermark"), Proxy->GetEmoteSample(Sample));
	Start(ETBEmoteKind::Dance); Deliver(); Proxy->HumanLook.Possession = 0;
	TestFalse(TEXT("A new payload waits for possession metadata"), Proxy->GetEmoteSample(Sample));
	Proxy->HumanLook = Source->HumanLook; Proxy->OnRep_HumanLook();
	TestTrue(TEXT("Reordered metadata before first presentation is deferred, not permanently cancelled"), Proxy->GetEmoteSample(Sample));
	Proxy->Emote.StartsAt = State->GetServerWorldTimeSeconds() - 3.1; Proxy->Emote.EndsAt = State->GetServerWorldTimeSeconds() - .1;
	TestFalse(TEXT("Late expired emote is not replayed"), Proxy->GetEmoteSample(Sample));
	Start(ETBEmoteKind::Wave); Deliver();
	Proxy->GetEmoteSample(Sample);
	Player->bFrozen = true; Proxy->UpdateEmote(); // No pose evaluation/HUD sample between state changes.
	Player->bFrozen = false; Proxy->UpdateEmote();
	TestTrue(TEXT("Server payload is still active in the offscreen cancellation fixture"), Proxy->Emote.bActive);
	TestFalse(TEXT("Remote GT observation prevents freeze/unfreeze revival even without pose evaluation"), Proxy->GetEmoteSample(Sample));
	for (int32 Condition = 0; Condition < 4; ++Condition)
	{
		Start(ETBEmoteKind::Wave); Deliver(); Proxy->GetEmoteSample(Sample);
		if (Condition == 0) Player->bFrozen = true;
		if (Condition == 1) Proxy->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
		if (Condition == 2) Player->ToyState = ETBToyState::Carried;
		if (Condition == 2) Player->Team = ETBTeam::Toy;
		if (Condition == 3) State->Phase = ETBPhase::Results;
		TestFalse(TEXT("Freeze/fall/captured role/results takes priority"), Proxy->GetEmoteSample(Sample));
		Player->bFrozen = false; Player->Team = ETBTeam::Human; Player->ToyState = ETBToyState::Free;
		State->Phase = ETBPhase::Playing; Stand(Proxy);
		TestFalse(TEXT("Removing the interruption cannot resurrect the old revision"), Proxy->GetEmoteSample(Sample));
	}
	Start(ETBEmoteKind::Wave); Deliver(); Proxy->GetEmoteSample(Sample);
	++State->HidePreparation.Round; TestFalse(TEXT("Round change invalidates old presentation"), Proxy->GetEmoteSample(Sample));
	Source->UpdateEmote(); TestFalse(TEXT("Authority clears old round"), Source->Emote.bActive);
	Start(ETBEmoteKind::Wave); Deliver(); Proxy->GetEmoteSample(Sample);
	Controller->UnPossess(); Proxy->HumanLook = Source->HumanLook; Proxy->Emote = Source->Emote; Proxy->OnRep_Emote();
	TestFalse(TEXT("Unpossess cancels authority state"), Source->Emote.bActive);
	TestFalse(TEXT("Unpossess payload cancels peer state"), Proxy->GetEmoteSample(Sample));
	Controller->Possess(Source); Stand(Source);
	auto* Carried = World->SpawnActor<ATBDummyToy>(); Fixtures.Add(Carried);
	Start(ETBEmoteKind::Cheer); Source->CarriedDummy = Carried; Source->UpdateEmote();
	TestFalse(TEXT("Starting to carry cancels an emote"), Source->Emote.bActive);
	Source->Emotes.LastEmoteCancelFrame = MAX_uint64; Source->Emote.NextAllowedAt = 0;
	TestFalse(TEXT("Carrying cannot start a new emote"), Source->TryEmote(ETBEmoteKind::Cheer)); Source->CarriedDummy = nullptr;
	auto* HumanAsset = Source->GetMesh()->GetSkeletalMeshAsset();
	Source->GetMesh()->SetSkeletalMesh(nullptr); Source->Emotes.LastEmoteCancelFrame = MAX_uint64;
	TestFalse(TEXT("Missing model is explicitly unsupported"), Source->SupportsEmotes());
	TestFalse(TEXT("Unsupported presentation is not accepted as a silent emote success"), Source->TryEmote(ETBEmoteKind::Wave));
	Source->GetMesh()->SetSkeletalMesh(HumanAsset);
	// Every existing catalogue entry must be mapped or explicitly fail this acceptance test, never silently succeed.
	auto* ToyClass = LoadClass<ATBToyCharacter>(nullptr, TEXT("/Game/Characters/Toys/BP_ToyCharacter.BP_ToyCharacter_C"));
	if (!TestNotNull(TEXT("Existing toy catalogue"), ToyClass)) return false;
	Player->Team = ETBTeam::Toy;
	auto* ToySource = Cast<ATBToyCharacter>(MakeBody(ToyClass, -15900));
	auto* ToyProxy = Cast<ATBToyCharacter>(MakeBody(ToyClass, -16200));
	if (!ToySource || !ToyProxy) return false;
	Controller->Possess(ToySource); ToyProxy->SetPlayerState(Player); ToyProxy->SetRole(ROLE_SimulatedProxy);
	Source = ToySource; Proxy = ToyProxy;
	for (int32 Index = 0; Index < ToySource->ToyCatalogue.Num(); ++Index)
	{
		ToySource->SelectedToyIndex = ToyProxy->SelectedToyIndex = Index;
		ToySource->RefreshToyPresentation(); ToyProxy->RefreshToyPresentation(); Stand(Source); Stand(Proxy);
		TestTrue(TEXT("Catalogue visual has explicit emote support"), Source->SupportsEmotes());
		TestFalse(TEXT("Every toy rejects the human-only hair emote"), Source->SupportsEmoteKind(ETBEmoteKind::HairDisappear));
		auto* Visual = ToyProxy->ToyVisual->GetChildActor();
		if (!TestNotNull(TEXT("Catalogue visual instance"), Visual)) return false;
		TInlineComponentArray<USkeletalMeshComponent*> Parts(Visual);
		for (auto* Part : Parts)
			if (auto* Anim = Part->GetSingleNodeInstance()) { Anim->SetPlaying(false); Anim->SetPosition(0, false); }
		for (ETBEmoteKind Kind : {ETBEmoteKind::Wave, ETBEmoteKind::Cheer, ETBEmoteKind::Dance, ETBEmoteKind::WildDance, ETBEmoteKind::Surprise})
		{
			TMap<USkeletalMeshComponent*, TArray<FTransform>> RestPoses;
			for (auto* Part : Parts)
				if (!Part->LeaderPoseComponent.IsValid() && Part->GetSkeletalMeshAsset())
				{ PoseFrames(Part, 2); RestPoses.Add(Part, Part->GetComponentSpaceTransforms()); }
			if (!Start(Kind)) return false;
			if (Kind == ETBEmoteKind::Wave)
			{
				ToyProxy->ToyVisual->SetChildActorClass(nullptr);
				Deliver(); Proxy->UpdateEmote();
				TestFalse(TEXT("First payload waits while runtime child visual is missing"), Proxy->GetEmoteSample(Sample));
				ToyProxy->RefreshToyPresentation(); Visual = ToyProxy->ToyVisual->GetChildActor();
				if (!TestNotNull(TEXT("Delayed child visual is recreated"), Visual)) return false;
				TestTrue(TEXT("Same revision resumes at elapsed time after visual preparation"), Proxy->GetEmoteSample(Sample));
				Parts.Reset(); Visual->GetComponents(Parts); RestPoses.Reset();
				// Obtain the recreated visual's normal baseline without publishing another emote revision.
				const auto Active = Proxy->Emote; Proxy->Emote.bActive = false;
				for (auto* Part : Parts)
					if (!Part->LeaderPoseComponent.IsValid() && Part->GetSkeletalMeshAsset())
					{
						if (auto* Anim = Part->GetSingleNodeInstance()) { Anim->SetPlaying(false); Anim->SetPosition(0, false); }
						PoseFrames(Part, 2); RestPoses.Add(Part, Part->GetComponentSpaceTransforms());
					}
				Proxy->Emote = Active;
			}
			Deliver(); const FTransform ActorBefore = Proxy->GetActorTransform();
			if (auto* Car = Cast<ATBToyCarVisual>(Visual))
			{
				const FTransform Rest = Car->Car->GetRelativeTransform(); Car->Animate(0, false);
				TestFalse(TEXT("Car body has a visible emote rotation"), Car->Car->GetRelativeTransform().Equals(Rest, .001));
				Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote(); Car->Animate(0, false);
				TestTrue(TEXT("Car returns exactly to its saved baseline"), Car->Car->GetRelativeTransform().Equals(Rest, .001));
			}
			else
			{
				int32 Mapped = 0;
				for (auto* Part : Parts)
				{
					if (Part->LeaderPoseComponent.IsValid() || !Part->GetSkeletalMeshAsset()) continue;
					FTBEmotePose Pose; TBToyPresentation::BuildEmotePose(Part, Proxy, Pose);
					TestTrue(TEXT("Current skeletal model maps a semantic emote"), !Pose.Bones.IsEmpty());
					if (Part->GetSkeletalMeshAsset()->GetName() == TEXT("SK_Duck"))
						TestTrue(TEXT("Duck emote drives the bone weighted to its surface"),
						    Pose.Bones.ContainsByPredicate([](const FTBEmoteBone& Bone) { return Bone.Name == TEXT("pelvis"); }));
					TestNotNull(TEXT("Toy's existing post-process really uses the native facing/emote proxy"), Cast<UTBToyFacingPose>(Part->GetPostProcessInstance()));
					++Mapped; PoseFrames(Part, 2);
					const auto& Rest = RestPoses.FindChecked(Part);
					const auto& Moving = Part->GetComponentSpaceTransforms();
					if (Part->GetSkeletalMeshAsset()->GetFName() == TEXT("SK_ReconField"))
					{
						for (FName Foot : {FName(TEXT("foot_l")), FName(TEXT("foot_r"))})
						{
							const int32 Id = Part->GetBoneIndex(Foot);
							TestTrue(TEXT("兵士のエモート中は両足を固定する"),
							    Rest.IsValidIndex(Id) && Moving.IsValidIndex(Id) && Rest[Id].Equals(Moving[Id], .001));
						}
						if (Kind == ETBEmoteKind::Wave)
						{
							const FVector Shoulder = Part->GetSocketLocation(TEXT("upperarm_r"));
							const FVector Elbow = Part->GetSocketLocation(TEXT("lowerarm_r"));
							const FVector Hand = Part->GetSocketLocation(TEXT("hand_r"));
							TestTrue(TEXT("手振りは肩より下に肘、上に手を置く"), Elbow.Z < Shoulder.Z && Hand.Z > Shoulder.Z);
						}
					}
					if (Part->GetSkeletalMeshAsset()->GetName() == TEXT("SK_TeddyBear") &&
					    (Kind == ETBEmoteKind::Wave || Kind == ETBEmoteKind::Surprise))
					{
						const int32 Paw = Part->GetBoneIndex(TEXT("arm_R"));
						if (!TestTrue(TEXT("Teddy has its right paw"), Rest.IsValidIndex(Paw) && Moving.IsValidIndex(Paw))) return false;
						const FVector Travel = Moving[Paw].GetLocation() - Rest[Paw].GetLocation();
						TestTrue(TEXT("Teddy raises its paw within reach of the sewn shoulder"), Travel.Z > .1 && Travel.Size() < 5.);
					}
					bool Changed = false;
					for (int32 Bone = 1; Bone < FMath::Min(Rest.Num(), Moving.Num()); ++Bone)
						Changed |= Moving[Bone].GetRotation().AngularDistance(Rest[Bone].GetRotation()) > .001;
					TestTrue(TEXT("Evaluated toy bones visibly change, not only the snapshot ID"), Changed);
					TestTrue(TEXT("Emote never changes the skeleton root"), !Rest.IsEmpty() && Rest[0].Equals(Moving[0], .001));
					for (const auto& Bone : Part->GetComponentSpaceTransforms()) TestFalse(TEXT("Emote pose remains finite"), Bone.ContainsNaN());
				}
				TestTrue(TEXT("Skeletal catalogue visual was actually tested"), Mapped > 0);
				Source->CancelEmote(); Proxy->Emote = Source->Emote; Proxy->OnRep_Emote();
				for (auto* Part : Parts)
					if (const auto* Rest = RestPoses.Find(Part))
					{
						PoseFrames(Part, 2); const auto& Current = Part->GetComponentSpaceTransforms();
						bool Restored = Rest->Num() == Current.Num();
						for (int32 Bone = 0; Restored && Bone < Current.Num(); ++Bone) Restored &= (*Rest)[Bone].Equals(Current[Bone], .001);
						TestTrue(TEXT("Each model restores its ordinary pose after cancellation"), Restored);
					}
			}
			TestTrue(TEXT("Toy emote never changes gameplay actor transform"), Proxy->GetActorTransform().Equals(ActorBefore, .001));
		}
		Start(ETBEmoteKind::Dance); Deliver(); Proxy->GetEmoteSample(Sample);
		ToyProxy->SelectedToyIndex = INDEX_NONE; TestFalse(TEXT("Changing toy visual invalidates the old emote"), Proxy->GetEmoteSample(Sample));
		ToyProxy->SelectedToyIndex = Index; TestFalse(TEXT("Restoring the visual cannot revive that revision"), Proxy->GetEmoteSample(Sample));
	}
	// Execute the real Started delegates on an owned pawn. This is not physical keyboard/network delivery.
	auto* LocalPC = Cast<ATBController>(World->GetFirstPlayerController());
	auto* LocalPS = LocalPC ? LocalPC->GetPlayerState<ATBPlayerState>() : nullptr;
	if (!TestNotNull(TEXT("Local player for emote input routing"), LocalPS) ||
	    !TestTrue(TEXT("Input fixture begins with menu/chat closed"), !LocalPC->IsChatOpen() && !LocalPC->IsLeaveMenuOpen())) return false;
	auto* InputHUD = Cast<ATBHUD>(LocalPC->GetHUD());
	const bool HadStagePicker = InputHUD && InputHUD->IsStagePickerOpen();
	if (HadStagePicker)
	{
		const auto Phase = State->Phase; State->Phase = ETBPhase::Lobby;
		InputHUD->NotifyHitBoxClick(TEXT("CancelStage")); State->Phase = Phase;
	}
	const TWeakObjectPtr<APawn> PreviousPawn = LocalPC->GetPawn();
	const auto SavedTeam = LocalPS->Team; const auto SavedToyState = LocalPS->ToyState; const bool SavedFrozen = LocalPS->bFrozen;
	const FRotator SavedView = LocalPC->GetControlRotation();
	auto* Input = NewObject<UEnhancedInputComponent>(Source); Input->RegisterComponent();
	ON_SCOPE_EXIT
	{
		if (IsValid(Input)) Input->DestroyComponent();
		if (HadStagePicker && IsValid(InputHUD))
		{
			const auto Phase = State->Phase; State->Phase = ETBPhase::Lobby;
			InputHUD->NotifyHitBoxClick(TEXT("OpenSettings")); State->Phase = Phase;
		}
		if (IsValid(Source)) Source->CancelEmote();
		if (IsValid(LocalPC))
		{
			LocalPC->CloseChat();
			if (LocalPC->IsLeaveMenuOpen()) LocalPC->ToggleLeaveMenu();
			if (IsValid(LocalPS)) { LocalPS->Team = SavedTeam; LocalPS->ToyState = SavedToyState; LocalPS->bFrozen = SavedFrozen; }
			if (PreviousPawn.IsValid()) LocalPC->Possess(PreviousPawn.Get()); else LocalPC->UnPossess();
			LocalPC->SetControlRotation(SavedView);
			LocalPC->ClientPreparationRole(OriginalHide.Round, SavedTeam);
		}
		if (IsValid(Controller) && IsValid(Source)) Controller->Possess(Source);
	};
	LocalPS->Team = ETBTeam::Toy; LocalPS->ToyState = ETBToyState::Free; LocalPS->bFrozen = false;
	LocalPC->Possess(Source); ToySource->SelectedToyIndex = 0; Source->ApplyState(); Stand(Source);
	Source->SetupPlayerInputComponent(Input);
	LocalPC->ClientPreparationRole(State->HidePreparation.Round, ETBTeam::Toy);
	LocalPC->PlayerTick(0); // Create the ordinary chat widget through the existing local-player path.
	const auto* InputSettings = GetDefault<UTBInputSettings>();
	const TSoftObjectPtr<UInputAction> Actions[] = {InputSettings->EmoteWaveAction, InputSettings->EmoteCheerAction, InputSettings->EmoteDanceAction, InputSettings->EmoteSurpriseAction, InputSettings->EmoteHairDisappearAction};
	const ETBEmoteKind Kinds[] = {ETBEmoteKind::Wave, ETBEmoteKind::Cheer, ETBEmoteKind::Dance, ETBEmoteKind::Surprise, ETBEmoteKind::HairDisappear};
	const FName Names[] = {TB::Keys::EmoteWave, TB::Keys::EmoteCheer, TB::Keys::EmoteDance, TB::Keys::EmoteSurprise, TB::Keys::EmoteHairDisappear};
	auto ResetInputEmote = [&]()
	{
		Source->CancelEmote(); Source->Emote.NextAllowedAt = 0; Source->Emotes.LastEmoteCancelFrame = MAX_uint64;
	};
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actions); ++Index)
	{
		const UInputAction* Action = Actions[Index].LoadSynchronous();
		if (!TestNotNull(TEXT("Configured emote action"), Action)) return false;
		TB::FKeyboardKey Row;
		if (!TestTrue(TEXT("Input fixture has a non-conflicting saved/default emote key"), TB::FindKeyboardKey(LocalPC, Names[Index], Row) &&
		    TB::CheckRemap(LocalPC, Names[Index], Row.Key).Result == TB::ERemapResult::OK)) return false;
		const FKey SavedKey = Row.Key;
		auto Dispatch = [&]()
		{
			int32 Count = 0;
			for (const auto& Binding : Input->GetActionEventBindings())
				if (Binding->GetAction() == Action && Binding->GetTriggerEvent() == ETriggerEvent::Started)
				{ Binding->Execute(FInputActionInstance(Action)); ++Count; }
			return TestEqual(TEXT("Exactly one Started delegate handles the emote"), Count, 1);
		};
		ResetInputEmote();
		if (Kinds[Index] == ETBEmoteKind::HairDisappear)
		{
			const auto Revision = Source->Emote.Revision;
			const auto HairCooldown = Source->Emote.NextAllowedAt;
			TestTrue(TEXT("Toy is otherwise eligible for a new emote"), Source->CanRequestEmote());
			TestFalse(TEXT("Local toy hair request is rejected"), Source->RequestEmote(Kinds[Index]));
			TestFalse(TEXT("Authority rejects a direct toy hair request"), Source->TryEmote(Kinds[Index]));
			if (!Dispatch()) return false;
			TestFalse(TEXT("Hair shortcut does not start an invisible toy emote"), Source->Emote.bActive);
			TestTrue(TEXT("Rejected hair input does not consume revision or cooldown"),
			    Source->Emote.Revision == Revision && Source->Emote.NextAllowedAt == HairCooldown);
			continue;
		}
		if (!Dispatch()) return false;
		if (!TestTrue(TEXT("Started action routes to its exact server-authorized emote kind"), Source->Emote.bActive && Source->Emote.Kind == Kinds[Index]))
		{
			AddInfo(FString::Printf(TEXT("Emote input kind=%d eligible=%d request=%d crouched=%d wants=%d movement=%d cancelFrame=%llu frame=%llu hudStage=%d hudBlocked=%d"),
			    int32(Kinds[Index]), Source->EmoteEligible(), Source->CanRequestEmote(), Source->bIsCrouched,
			    Source->GetCharacterMovement()->bWantsToCrouch, int32(Source->GetCharacterMovement()->MovementMode),
			    Source->Emotes.LastEmoteCancelFrame, GFrameCounter, InputHUD && InputHUD->IsStagePickerOpen(), InputHUD && InputHUD->IsChatBlocked()));
			return false;
		}
		const uint32 AcceptedRevision = Source->Emote.Revision;
		const double AcceptedCooldown = Source->Emote.NextAllowedAt;
		Dispatch();
		TestTrue(TEXT("Repeated Started cannot restart an active emote or extend cooldown"),
		    Source->Emote.Revision == AcceptedRevision && Source->Emote.NextAllowedAt == AcceptedCooldown);
		ResetInputEmote(); LocalPC->ToggleLeaveMenu(); Dispatch();
		TestFalse(TEXT("Menu consumes the emote shortcut without starting it"), Source->Emote.bActive); LocalPC->ToggleLeaveMenu();
		// Ordinary chat is intentionally unavailable during Playing.
		State->Phase = ETBPhase::Lobby;
		LocalPC->PlayerTick(0);
		TestTrue(TEXT("Lobby shows a clickable cursor without blocking movement"),
		    LocalPC->bShowMouseCursor && LocalPC->bEnableClickEvents && !LocalPC->IsMoveInputIgnored());
		LocalPC->OpenChat();
		if (!TestTrue(TEXT("Ordinary chat is open for the negative input case"), LocalPC->IsChatOpen())) return false;
		Dispatch(); TestFalse(TEXT("Typing a digit in chat cannot emote"), Source->Emote.bActive); LocalPC->CloseChat();
		State->Phase = ETBPhase::Playing;
		LocalPC->PlayerTick(0);
		TestTrue(TEXT("Starting play hides the cursor and restores movement"),
		    !LocalPC->bShowMouseCursor && !LocalPC->bEnableClickEvents && !LocalPC->IsMoveInputIgnored());
		State->HidePreparation.bHiding = true; Dispatch(); TestFalse(TEXT("Preparation blocks every emote shortcut"), Source->Emote.bActive);
		State->HidePreparation.bHiding = false;
		LocalPS->bFrozen = true; Dispatch(); TestFalse(TEXT("Frozen pawn cannot emote from input"), Source->Emote.bActive); LocalPS->bFrozen = false;
		LocalPS->ToyState = ETBToyState::Boxed; Dispatch(); TestFalse(TEXT("Boxed pawn cannot emote from input"), Source->Emote.bActive); LocalPS->ToyState = ETBToyState::Free;
		Source->GetCharacterMovement()->Velocity = FVector(3, 0, 0); Dispatch();
		TestFalse(TEXT("Moving pawn cannot emote from input"), Source->Emote.bActive); Source->GetCharacterMovement()->Velocity = FVector::ZeroVector;
		State->Phase = ETBPhase::Results; State->Winner = ETBWinner::Humans;
		Dispatch(); TestFalse(TEXT("Spectating loser cannot emote"), Source->Emote.bActive);
		State->Winner = ETBWinner::Toys;
		LocalPC->PlayerTick(0); LocalPC->OpenChat(); LocalPC->PlayerTick(0);
		TestTrue(TEXT("Results chat stays open across controller ticks"), LocalPC->IsChatOpen());
		TestTrue(TEXT("Results chat retains menu input and cursor"), LocalPC->bShowMouseCursor && LocalPC->IsMoveInputIgnored());
		Dispatch(); TestFalse(TEXT("Typing in results chat cannot emote"), Source->Emote.bActive);
		LocalPC->CloseChat(); LocalPC->PlayerTick(0);
		TestFalse(TEXT("Closing results chat restores game input"), LocalPC->IsMoveInputIgnored());
		Dispatch(); TestTrue(TEXT("Winner can emote in results"), Source->Emote.bActive && Source->Emote.Kind == Kinds[Index]);
		ResetInputEmote(); State->Phase = ETBPhase::Playing; State->Winner = OriginalWinner;
		TestTrue(TEXT("The input route never rewrites the saved keyboard profile"), TB::FindKeyboardKey(LocalPC, Names[Index], Row) &&
		    Row.Key == SavedKey);
	}
	ResetInputEmote();
	int32 SecretBindings = 0;
	for (auto& Binding : Input->KeyBindings)
		if (Binding.Chord.Key == EKeys::Zero && Binding.KeyEvent == IE_Pressed)
		{
			++SecretBindings;
			Binding.KeyDelegate.Execute(EKeys::Zero);
		}
	TestEqual(TEXT("One hidden zero-key binding"), SecretBindings, 1);
	TestTrue(TEXT("Zero starts the hidden wild dance"), Source->Emote.bActive && Source->Emote.Kind == ETBEmoteKind::WildDance);
	ResetInputEmote(); LocalPC->ToggleLeaveMenu();
	for (auto& Binding : Input->KeyBindings)
		if (Binding.Chord.Key == EKeys::Zero) Binding.KeyDelegate.Execute(EKeys::Zero);
	TestFalse(TEXT("Hidden dance respects menus"), Source->Emote.bActive);
	LocalPC->ToggleLeaveMenu();
	return !HasAnyErrors();
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBRetargetedCarryTest, "ToonStory.NormalAnimation.RetargetedCarry",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBRetargetedCarryTest::RunTest(const FString&)
{
    auto* World = AnimationTestWorld();
    if (!TestNotNull(TEXT("Standalone world"), World)) return false;
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Human = World->SpawnActor<ATBCharacter>(FVector(-12000, 0, 2000), FRotator::ZeroRotator, Spawn);
    auto* Info = World->SpawnActor<ATBPlayerState>();
    auto* Toy = World->SpawnActor<ATBDummyToy>();
    ON_SCOPE_EXIT { Human->Destroy(); Info->Destroy(); Toy->Destroy(); };
    Human->SetActorTickEnabled(false); Human->SetActorEnableCollision(false);
    Human->GetCharacterMovement()->SetComponentTickEnabled(false);
    Human->SetPlayerState(Info); Info->Team = ETBTeam::Human;
    Toy->SetActorTickEnabled(false); Toy->SetActorEnableCollision(false);
    UClass* Army = LoadClass<AActor>(nullptr, TEXT("/Game/Characters/Toys/BP_ArmyMan_StarterPack.BP_ArmyMan_StarterPack_C"));
    if (!TestNotNull(TEXT("Army man visual"), Army)) return false;
    for (const auto& Look : GetDefault<UTBDataSettings>()->HumanAppearances)
    {
        Info->HumanAppearance = Look; Human->ApplyState();
        auto* Assembly = Human->HumanVisual->GetChildActor();
        if (!TestNotNull(TEXT("Human assembly"), Assembly)) return false;
        USkeletalMeshComponent* Body = nullptr;
        for (auto* Part : TInlineComponentArray<USkeletalMeshComponent*>(Assembly))
            if (Cast<UTBHumanBodyPose>(Part->GetAnimInstance())) Body = Part;
        if (!TestNotNull(TEXT("Retargeted body"), Body)) return false;
        auto* Driver = Human->GetMesh();
        Driver->PlayAnimation(LoadObject<UAnimSequence>(nullptr, TEXT("/Game/Characters/ChildAnimation/Child_MM_Idle")), false);
        Driver->GetSingleNodeInstance()->SetPosition(0, false);
        Driver->GetSingleNodeInstance()->SetPlaying(false);
        auto Advance = [&]() { for (int32 Frame=0; Frame<70; ++Frame) { PoseFrames(Driver); PoseFrames(Body); } };
        const auto& Ref = Body->GetSkeletalMeshAsset()->GetRefSkeleton();
        auto Rest = [&Ref](FName Name)
        {
            FTransform Result = FTransform::Identity;
            for (int32 Bone=Ref.FindBoneIndex(Name); Bone!=INDEX_NONE; Bone=Ref.GetParentIndex(Bone)) Result *= Ref.GetRefBonePose()[Bone];
            return Result;
        };
        for (int32 LOD : {1, 4})
        {
            Body->SetForcedLOD(LOD);
            Human->CarriedDummy = nullptr; Advance();
            const FHands Idle = Hands(Body);
            for (UClass* Visual : {Army, ATBToyCarVisual::StaticClass()})
            {
                Toy->Visual->SetChildActorClass(Visual);
                TBToyPresentation::Initialize(Toy->Visual->GetChildActor());
                Human->CarriedDummy = Toy; Advance();
                FVector Contact[2];
                if (!TestTrue(TEXT("Carry contacts exist"), TBToyPresentation::CarryContacts(Human, Contact[0], Contact[1]))) return false;
                for (int32 Side=0; Side<2; ++Side)
                {
                    const FName Hand(Side == 0 ? TEXT("hand_l") : TEXT("hand_r"));
                    const FName Middle(Side == 0 ? TEXT("middle_01_l") : TEXT("middle_01_r"));
                    const FVector Offset = Rest(Hand).InverseTransformPosition(Rest(Middle).GetLocation());
                    const FVector Palm = Body->GetSocketTransform(Hand).TransformPosition(Offset);
                    const FName IndexKnuckle(Side == 0 ? TEXT("index_01_l") : TEXT("index_01_r"));
                    const FName PinkyKnuckle(Side == 0 ? TEXT("pinky_01_l") : TEXT("pinky_01_r"));
                    const FVector ThumbSideLocal = Rest(Hand).InverseTransformVector(Rest(IndexKnuckle).GetLocation() - Rest(PinkyKnuckle).GetLocation());
                    const auto HandWorld = Body->GetSocketTransform(Hand);
                    TestTrue(TEXT("Fingers point forward, not upward"), FVector::DotProduct(HandWorld.TransformVectorNoScale(Offset).GetSafeNormal(), Human->GetActorForwardVector()) > .95);
                    TestTrue(TEXT("Thumb side is above the little finger on both hands"), FVector::DotProduct(HandWorld.TransformVectorNoScale(ThumbSideLocal).GetSafeNormal(), FVector::UpVector) > .8);
                    const FVector Outward = Human->GetActorRightVector() * (Side == 0 ? -1. : 1.);
                    const double Error = FVector::Distance(Palm, Contact[Side] + Outward * 2.5);
                    TestTrue(*FString::Printf(TEXT("%s LOD%d %s hand%d contact error %.2fcm"), *Assembly->GetName(), LOD, *Visual->GetName(), Side, Error), Error < 2.);
                    for (const TCHAR* Finger : {TEXT("thumb"), TEXT("index"), TEXT("middle"), TEXT("ring"), TEXT("pinky")})
                    {
                        const FName Tip(*FString::Printf(TEXT("%s_03_%s"), Finger, Side == 0 ? TEXT("l") : TEXT("r")));
                        const double Clearance = FVector::DotProduct(Body->GetSocketLocation(Tip) - Contact[Side], Outward);
                        TestTrue(*FString::Printf(TEXT("%s LOD%d %s %s stays outside toy: %.2fcm"), *Assembly->GetName(), LOD, *Visual->GetName(), *Tip.ToString(), Clearance), Clearance > 1.0);
                    }
                }
                Human->CarriedDummy = nullptr; Advance();
                TestTrue(TEXT("Release returns retargeted arms to idle"), PoseDistance(Hands(Body), Idle) < .1);
            }
        }
    }
    return !HasAnyErrors();
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FTBToyFallTest, "ToonStory.NormalAnimation.ToyFall",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)
bool FTBToyFallTest::RunTest(const FString&)
{
	auto* World = AnimationTestWorld(); auto* State = World ? World->GetGameState<ATBGameState>() : nullptr;
	if (!TestNotNull(TEXT("Standalone toy fall world"), State)) return false;
	const auto OriginalPhase = State->Phase; const auto OriginalHide = State->HidePreparation;
	const double OriginalEnd = State->EndTime;
	const auto OriginalWinner = State->Winner; const bool OriginalVehicleResult = State->bVehicleEscapeResult;
	TArray<AActor*> Fixtures;
	ON_SCOPE_EXIT
	{
		for (auto* Actor : Fixtures) if (IsValid(Actor)) { Actor->SetRole(ROLE_Authority); Actor->Destroy(); }
		State->Phase = OriginalPhase; State->HidePreparation = OriginalHide; State->EndTime = OriginalEnd;
		State->Winner = OriginalWinner; State->bVehicleEscapeResult = OriginalVehicleResult;
	};
	State->Phase = ETBPhase::Playing; State->HidePreparation.bValid = true; State->HidePreparation.bHiding = false;
	++State->HidePreparation.Round; State->EndTime = State->GetServerWorldTimeSeconds() + 600;
	auto* Floor = World->SpawnActor<AActor>(); Fixtures.Add(Floor);
	auto* Surface = NewObject<UBoxComponent>(Floor); Floor->SetRootComponent(Surface);
	Surface->SetBoxExtent(FVector(400, 400, 5)); Surface->SetCollisionProfileName(TEXT("BlockAll")); Surface->RegisterComponent();
	Floor->SetActorLocation(FVector(-20000, 0, 1900));
	auto* Controller = World->SpawnActor<APlayerController>(); auto* Player = World->SpawnActor<ATBPlayerState>();
	if (!Controller || !Player) return false;
	Fixtures.Add(Controller); Fixtures.Add(Player);
	if (auto* Initial = Controller->GetPlayerState<APlayerState>()) Fixtures.Add(Initial);
	Controller->SetAsLocalPlayerController(); Controller->SetPlayerState(Player); Player->SetOwner(Controller);
	State->AddPlayerState(Player); Player->Team = ETBTeam::Toy;
	auto* ToyClass = LoadClass<ATBToyCharacter>(nullptr, TEXT("/Game/Characters/Toys/BP_ToyCharacter.BP_ToyCharacter_C"));
	if (!TestNotNull(TEXT("Existing toy catalogue"), ToyClass)) return false;
	FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Toy = World->SpawnActor<ATBToyCharacter>(ToyClass, FVector(-20000, 0, 2000), FRotator::ZeroRotator, Spawn);
	if (!TestNotNull(TEXT("Toy fall fixture"), Toy)) return false;
	Fixtures.Add(Toy); Controller->Possess(Toy); Toy->ApplyState();
	auto* Proxy = World->SpawnActor<ATBToyCharacter>(ToyClass, FVector(-20200, 0, 1916.9), FRotator::ZeroRotator, Spawn);
	auto* ProxyPlayer = World->SpawnActor<ATBPlayerState>();
	if (!TestNotNull(TEXT("Toy presentation proxy"), Proxy) || !ProxyPlayer) return false;
	Fixtures.Add(Proxy); Fixtures.Add(ProxyPlayer); ProxyPlayer->Team = ETBTeam::Toy;
	Proxy->SetPlayerState(ProxyPlayer); Proxy->ApplyState(); Proxy->SetRole(ROLE_SimulatedProxy);
	Proxy->SetActorTickEnabled(false); Proxy->GetCharacterMovement()->SetComponentTickEnabled(false);
	Proxy->SetActorEnableCollision(false);
	auto ReplicateStance = [&](bool Crouched, bool Frozen)
	{
		ProxyPlayer->bFrozen = Frozen;
		Proxy->SetIsCrouched(Crouched); Proxy->OnRep_IsCrouched(); Proxy->Tick(.2f);
	};

	Toy->SetActorTickEnabled(false); auto* Move = CastChecked<UTBMovement>(Toy->GetCharacterMovement()); Move->SetComponentTickEnabled(false);
	const float Half = Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	Toy->SetActorLocation(FVector(-20000, 0, 1905 + Half + 2.15)); Move->SetMovementMode(MOVE_Walking);
	Move->FindFloor(Toy->GetActorLocation(), Move->CurrentFloor, false);
	auto ThawAndLand = [&]()
	{
		Toy->SetFrozen(false);
		int32 Frames = 0;
		do
		{
			Move->PerformMovement(.016f);
			++Frames;
		}
		while (!Move->IsMovingOnGround() && Frames < 120);
		AddInfo(FString::Printf(TEXT("Thaw fixture: %d movement steps, mode %d, floor %.3f"),
		    Frames, int32(Move->MovementMode), Move->CurrentFloor.GetDistanceToFloor()));
		TestTrue(TEXT("Thawed fixture settles before its next ground-only fall input"), Move->IsMovingOnGround());
	};

	// Start from standing with existing velocity, then deliver the first compressed input packet.
	// This exercises the authority entry point, rather than pre-setting crouch in the fixture.
	const FVector BeforeFirstFall = Toy->GetActorLocation();
	Move->Velocity = FVector(80, 0, 0);
	Move->MoveAutonomous(0.f, .016f, FSavedMove_Character::FLAG_WantsToCrouch | FSavedMove_Character::FLAG_JumpPressed,
	    FVector(1000, 0, 0));
	TestTrue(TEXT("First fall packet immediately rejects horizontal motion and simultaneous jump"),
	    Toy->bIsCrouched && FVector::Dist2D(BeforeFirstFall, Toy->GetActorLocation()) < .01 &&
	    Move->Velocity.Size2D() < .01 && Move->Velocity.Z <= 0 && !Toy->bPressedJump);
	Toy->UnCrouch(); Move->UnCrouch(false);
	Controller->SetControlRotation(FRotator(-18.f, 37.f, 0.f));
	for (int32 Index = 0; Index < Toy->ToyCatalogue.Num(); ++Index)
	{
		Toy->SelectedToyIndex = Index; Toy->RefreshToyPresentation();
		Toy->CrouchPressed(); Move->PerformMovement(.016f); Toy->Tick(.2f);
		TestTrue(TEXT("Holding Ctrl keeps the toy fallen"), Toy->IsToyFallen() && Move->bWantsToCrouch);
		Toy->CrouchPressed(); Move->PerformMovement(.016f);
		TestTrue(TEXT("Repeated Started never toggles a held fall off"), Toy->bIsCrouched && Move->bWantsToCrouch);
		const FString VisualName = Toy->ToyCatalogue[Index]->GetName();
		const bool Supine = VisualName.Contains(TEXT("TinRobot")) || VisualName.Contains(TEXT("ArmyMan")) || VisualName.Contains(TEXT("Nutcracker"));
		const bool Nutcracker = VisualName.Contains(TEXT("Nutcracker"));
		const bool Teddy = VisualName.Contains(TEXT("TeddyBear"));
		const FRotator ExpectedRotation = Teddy ? FRotator(-90, 0, 0) : Supine ? FRotator(Nutcracker ? 75 : 90, 0, 0) : FRotator(0, 0, 90);
		TestTrue(TEXT("Toy rests in its model-specific orientation"), Toy->ToyVisual->GetRelativeRotation().Equals(ExpectedRotation, .01));
		if (Teddy) TestTrue(TEXT("Teddy faces the floor"), Toy->ToyVisual->GetForwardVector().Z < -.99);
		if (Supine) TestTrue(TEXT("Supine visual forward points away from the floor"), Toy->ToyVisual->GetForwardVector().Z > .96);
		Proxy->SelectedToyIndex = Index; Proxy->RefreshToyPresentation(); ReplicateStance(true, false);
		TestTrue(TEXT("Replicated held stance uses the same orientation without resizing the proxy"),
		    Proxy->IsToyFallen() && Proxy->ToyVisual->GetRelativeRotation().Equals(ExpectedRotation, .01) &&
		    FMath::IsNearlyEqual(Proxy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Half));
		FTBFallenSupportCache Support;
		TBToyPresentation::GroundFallen(Toy->ToyVisual, 1905.f, Support);
		if (!Cast<ATBToyCarVisual>(Toy->ToyVisual->GetChildActor()))
		{
			TestTrue(TEXT("Every skeletal toy has real posed support vertices, not bounds fallback"),
			    Support.SkinnedParts > 0 && !Support.bMissingCPUData && !Support.Points.IsEmpty());
			for (const auto& Pair : Support.Meshes)
				TestTrue(TEXT("Support LOD0 has CPU Access enabled for the next cook"),
				    Pair.Value.IsValid() && Pair.Value->GetLODInfo(0) && Pair.Value->GetLODInfo(0)->bAllowCPUAccess);
		}

		if (Nutcracker && TestTrue(TEXT("Nutcracker has a posed supporting mesh"), !Support.Meshes.IsEmpty()))
		{
			const auto* Mesh = Support.Meshes[0].Key.Get();
			if (TestNotNull(TEXT("Nutcracker support component"), Mesh))
				TestTrue(TEXT("Nutcracker heels also reach the floor, not just the projecting rifle"),
				    FMath::Max(Mesh->GetSocketLocation(TEXT("foot_L")).Z,
				               Mesh->GetSocketLocation(TEXT("foot_R")).Z) - 1905. < 1.);
		}

		TestEqual(TEXT("Falling does not shrink the collision target"), Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(), Half);
		TestEqual(TEXT("Fallen movement speed is zero"), Move->GetMaxSpeed(), 0.f);
		Toy->Forward(1); Toy->Right(1); Toy->JumpPressed();
		TestTrue(TEXT("Fallen movement and jump inputs are discarded"), Toy->GetPendingMovementInputVector().IsNearlyZero() && !Toy->bPressedJump);
		FTBEmoteSample Sample;
		TestFalse(TEXT("Fallen toy cannot start an emote"), Toy->TryEmote(ETBEmoteKind::Wave));
		const FVector Before = Toy->GetActorLocation();
		Move->MoveAutonomous(0.f, .016f, FSavedMove_Character::FLAG_WantsToCrouch | FSavedMove_Character::FLAG_JumpPressed, FVector(1000, 0, 0));
		TestTrue(TEXT("Server movement rejects fallen horizontal acceleration and jump"),
		    FVector::Dist2D(Before, Toy->GetActorLocation()) < .01 && Move->Velocity.Size2D() < .01 && Move->Velocity.Z <= 0);
		Controller->RotationInput = FRotator::ZeroRotator;
		Toy->Yaw(1.f); Toy->Pitch(1.f);
		TestTrue(TEXT("Look input is ignored while lying down"), Controller->RotationInput.IsNearlyZero());
		const FRotator StandingLook = Controller->GetControlRotation();
		FMinimalViewInfo FallenView;
		Toy->CalcCamera(.016f, FallenView);
		TestTrue(TEXT("The fallen toy looks at the ceiling, or at the floor when it lies face down"),
		    FallenView.Rotation.Vector().Equals(Teddy ? FVector::DownVector : FVector::UpVector, .001));
		const FVector BeforeStanding = Toy->GetActorLocation();
		Toy->CrouchReleased(); Move->PerformMovement(.016f); Toy->Tick(.1f);
		TestFalse(TEXT("Releasing the held action stands up"), Toy->IsToyFallen() || Move->bWantsToCrouch);
		// 起き上がる途中の視点は、倒れたときの向きと元の向きのあいだを通る。
		FMinimalViewInfo RisingView;
		Toy->CalcCamera(.016f, RisingView);
		const float FallenPitch = Teddy ? -90.f : 90.f;
		const float Rising = RisingView.Rotation.Pitch;
		TestTrue(TEXT("The view turns with the body while getting up"),
		    (Rising - StandingLook.Pitch) * (FallenPitch - StandingLook.Pitch) > 0.f &&
		    FMath::Abs(Rising - StandingLook.Pitch) > 10.f && FMath::Abs(FallenPitch - Rising) > 10.f);
		Toy->Tick(.1f);
		FMinimalViewInfo StandingView;
		Toy->CalcCamera(.016f, StandingView);
		TestTrue(TEXT("Standing restores the original look direction"), StandingView.Rotation.Equals(StandingLook, .01));
		TestTrue(TEXT("Standing never expands the toy to the human capsule or teleports it"),
		    Toy->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() == Half && Toy->GetActorLocation().Equals(BeforeStanding, .01));
		TestTrue(TEXT("Standing restores orientation and movement"), Toy->ToyVisual->GetRelativeRotation().IsNearlyZero(.01) && Move->GetMaxSpeed() > 0);
		ReplicateStance(false, false);
		TestTrue(TEXT("Replicated release stands the proxy up"), !Proxy->IsToyFallen() && Proxy->ToyVisual->GetRelativeRotation().IsNearlyZero(.01));

		Toy->CrouchPressed(); Move->PerformMovement(.016f); Toy->Tick(.2f);
		Toy->SetFrozen(true);
		Controller->RotationInput = FRotator::ZeroRotator; Toy->Yaw(1.f); Toy->Pitch(1.f);
		TestTrue(TEXT("Gaze freezing stops both look axes even while fallen"), Controller->RotationInput.IsNearlyZero());
		Move->MoveAutonomous(0.f, .016f, FSavedMove_Character::FLAG_WantsToCrouch | FSavedMove_Character::FLAG_JumpPressed, FVector(1000, 0, 0));
		TestTrue(TEXT("Frozen authority retains a held fall and rejects jump"), Toy->bIsCrouched && Move->bWantsToCrouch && !Toy->bPressedJump);
		Toy->CrouchReleased(); Move->MoveAutonomous(0.f, .016f, 0, FVector(1000, 0, 0));
		TestTrue(TEXT("Release during freeze preserves the visible stance but clears the held request"),
		    Toy->bIsCrouched && Toy->IsToyFallen() && !Move->bWantsToCrouch);
		ReplicateStance(true, true);
		TestTrue(TEXT("Proxy remains frozen in the server's fallen pose after owner release"), Proxy->IsToyFallen());
		Toy->CrouchPressed();
		Move->MoveAutonomous(0.f, .016f, FSavedMove_Character::FLAG_WantsToCrouch, FVector(1000, 0, 0));
		TestFalse(TEXT("A frozen toy cannot restart a hold after releasing it"), Move->bWantsToCrouch);
		ThawAndLand(); Toy->Tick(.2f);
		TestTrue(TEXT("Thaw completes the pending release without another key press"),
		    !Toy->bIsCrouched && !Move->bWantsToCrouch && !Toy->IsToyFallen() && Toy->ToyVisual->GetRelativeRotation().IsNearlyZero(.01));
		// PlayerState's thaw can arrive after the Character's crouch replication.
		ReplicateStance(false, true);
		TestTrue(TEXT("Proxy accepts replicated release even before its frozen flag clears"), !Proxy->IsToyFallen());
		ProxyPlayer->bFrozen = false;
		Toy->SetFrozen(true);
		Move->MoveAutonomous(0.f, .016f, FSavedMove_Character::FLAG_WantsToCrouch, FVector(1000, 0, 0));
		TestFalse(TEXT("A frozen standing toy cannot start falling through compressed flags"), Toy->bIsCrouched || Move->bWantsToCrouch);
		ThawAndLand();
		// 倒れたまま人間側に移っても、人間の視点を倒れたままにしない。
		ReplicateStance(true, false);
		ProxyPlayer->Team = ETBTeam::Human; Proxy->RefreshToyPresentation();
		TestEqual(TEXT("Switching to the human side clears the fallen view"), Proxy->GetFallenAlpha(), 0.f);
		ProxyPlayer->Team = ETBTeam::Toy; Proxy->RefreshToyPresentation(); ReplicateStance(false, false);

	}
	Player->ToyState = ETBToyState::Boxed; Toy->ApplyState(); Move->SetMovementMode(MOVE_Walking);
	Toy->CrouchPressed(); Move->Crouch(false);
	TestTrue(TEXT("A stored toy can lie down while ordinary interactions stay locked"), Toy->IsToyFallen() && !Toy->CanAct());
	Toy->CrouchReleased(); Move->UnCrouch(false);
	TestFalse(TEXT("Releasing crouch stands a stored toy back up"), Toy->IsToyFallen());
	Player->ToyState = ETBToyState::Free; Toy->ApplyState(); Move->SetMovementMode(MOVE_Walking);
	Toy->CrouchPressed(); Move->Crouch(false);
	State->Phase = ETBPhase::Results; State->Winner = ETBWinner::Toys; State->bVehicleEscapeResult = false;
	Toy->ApplyState(); Toy->Tick(.2f);
	TestTrue(TEXT("Winning while holding Ctrl preserves the fallen pose"), Toy->IsToyFallen());
	Toy->CrouchReleased(); Move->UnCrouch(false); Toy->Tick(.25f);
	TestTrue(TEXT("Releasing Ctrl lets the winner move and emote again"),
	    !Toy->IsToyFallen() && !Toy->IsMovementLocked() && Move->GetMaxSpeed() > 0 && Toy->EmoteGameplayEligible());
	Move->SetMovementMode(MOVE_Walking);
	Toy->CrouchPressed();
	TestTrue(TEXT("A fresh Ctrl press is accepted in the celebration"), Move->bWantsToCrouch);
	Move->Crouch(false); Toy->Tick(.25f); Toy->Tick(.25f);
	TestTrue(TEXT("Result updates retain the winner's visible fallen pose"),
	    Toy->IsToyFallen() && !Toy->ToyVisual->GetRelativeRotation().IsNearlyZero(.01));
	State->bVehicleEscapeResult = true;
	State->EscapedPlayers.Add(Player);
	Toy->ApplyState(); Move->SetMovementMode(MOVE_Walking);
	Toy->CrouchReleased(); Move->UnCrouch(false);
	Toy->CrouchPressed();
	TestTrue(TEXT("A vehicle escape winner can fall after disembarking"), Move->bWantsToCrouch);
	State->EscapedPlayers.RemoveSingleSwap(Player); Toy->ApplyState();
	Toy->CrouchPressed();
	TestFalse(TEXT("A toy spectating the vehicle escape stays upright"), Move->bWantsToCrouch || Toy->IsToyFallen());
	State->Winner = ETBWinner::Humans; Toy->ApplyState();
	Toy->CrouchPressed();
	TestFalse(TEXT("Spectating toys cannot fall during the other team's celebration"),
	    Move->bWantsToCrouch || Toy->IsToyFallen());
	State->Phase = ETBPhase::Playing; State->Winner = OriginalWinner; State->bVehicleEscapeResult = OriginalVehicleResult;
	Toy->ApplyState();
	Toy->CrouchPressed(); Move->Crouch(false);
	Player->ToyState = ETBToyState::Carried; Toy->ApplyState(); Toy->Tick(.2f);
	TestFalse(TEXT("Being picked up clears the fallen stance"), Toy->IsToyFallen() || Toy->bIsCrouched || Move->bWantsToCrouch);
	TestTrue(TEXT("Carried visual returns upright"), Toy->ToyVisual->GetRelativeRotation().IsNearlyZero(.01));
	Player->ToyState = ETBToyState::Free; Player->Team = ETBTeam::Human; Toy->ApplyState(); Move->SetMovementMode(MOVE_Walking);
	Toy->CrouchPressed(); Move->Crouch(false);
	TestTrue(TEXT("Human crouch remains a held action"), Toy->bIsCrouched && !Toy->IsToyFallen());
	Toy->CrouchReleased(); Move->UnCrouch(false);
	TestFalse(TEXT("Releasing the human action stands up"), Toy->bIsCrouched);
	return true;
}

#endif
