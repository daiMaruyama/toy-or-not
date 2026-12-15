// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TBBoxEscapeCourse.generated.h"

class ATBBox;
class ATBCharacter;
class ATriggerBox;
class ATargetPoint;
class UBoxComponent;
class UPrimitiveComponent;

/** Server-owned height-based escape. No checkpoint sequence or automatic fall reset. */
UCLASS()
class TOONSTORY_API ATBBoxEscapeCourse : public AActor
{
	GENERATED_BODY()
public:
	static constexpr const TCHAR* SharedRoomPackage = TEXT("/Game/Maps/TB_ToyBoxRoom");

	ATBBoxEscapeCourse();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> CourseBounds;
	UPROPERTY(EditInstanceOnly, Category = "Course")
	TObjectPtr<ATBBox> Box;
	/** Locates the final platform used as the reference height, not a required XY landing area. */
	UPROPERTY(EditInstanceOnly, Category = "Course", meta = (DisplayName = "最終到達領域"))
	TObjectPtr<ATriggerBox> Goal;
	// Resolve component tags in the loaded shared level; no cross-level actor/component hard reference.
	UPROPERTY(EditInstanceOnly, Category = "Course")
	FName FinalSupportTag = TEXT("TBBoxEscapeFinalSupport");
	UPROPERTY(EditInstanceOnly, Category = "Course")
	FName FinalSupportLevelPackage = SharedRoomPackage;
	UPROPERTY(EditInstanceOnly, Category = "Course", meta = (ClampMin = "1", ClampMax = "2"))
	int32 ExpectedFinalSupportCount = 2;
	UPROPERTY(EditInstanceOnly, Category = "Course", meta = (ClampMin = "0", ClampMax = "5"))
	float GoalMarginCm = 1.f;
	/** Feet must rise this far above the final platform. */
	UPROPERTY(EditAnywhere, Category = "Course", meta = (DisplayName = "最終段からの脱出高さ", Units = "cm", ClampMin = "5"))
	float EscapeHeightAboveFinalSupport = 40.f;
	UPROPERTY(EditInstanceOnly, Category = "Course")
	TArray<TObjectPtr<ATargetPoint>> ExitPoints;
	bool Validate(FString& Error, bool CheckSafety = true) const;
	bool Protects(const ATBCharacter* Toy) const;
	bool ReachedGoal(const ATBCharacter* Toy) const;
	static ATBBoxEscapeCourse* Find(const UWorld* World, const ATBBox* ForBox);
private:
	struct FCaptureAttempt
	{
		uint32 Generation = 0;
		bool bDescendedBelowGoal = false;
		// ゴールの瞬間にふたへの頭突きを出したか。出してから出口へ移すまでの残り秒。
		bool bBumped = false;
		float ReleaseIn = 0.f;
		// 出口へ移すのに失敗したか。失敗後は、ゴールの高さからいったん離れ（bLeftGoal）、もう一度届いたときだけやり直す。
		bool bFailed = false;
		bool bLeftGoal = false;
	};
	TMap<TWeakObjectPtr<ATBCharacter>, FCaptureAttempt> Attempts;
	bool Contains(const UBoxComponent* Volume, const ATBCharacter* Toy, float Margin = 0) const;
	bool ValidateWithSupports(FString& Error, bool CheckSafety, TArray<UPrimitiveComponent*>& Supports) const;
	bool ResolveFinalSupports(TArray<UPrimitiveComponent*>& Out, FString& Error) const;
	bool IsAtGoalHeight(const ATBCharacter* Toy, const TArray<UPrimitiveComponent*>& Supports) const;
	bool Eligible(const ATBCharacter* Toy) const;
	bool SafeExitPoint(FVector Position, const ATBCharacter* Toy = nullptr) const;
};
