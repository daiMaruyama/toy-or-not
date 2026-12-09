// Copyright (c) 2026 Mochilist. All Rights Reserved.

#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Data/TBTypes.h"
#include "TBLobbySettings.generated.h"
class ATBController;
class ATBGameMode;
class UTexture2D;

// Server-only handoff between the dedicated lobby and a selected match map.
UCLASS()
class TOONSTORY_API UTBLobbySettings : public UGameInstanceSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	FTBSettings PendingRules;
	FString PendingMap;
	int32 SelectedStage = 1;
	// A random preference stays selected; only this round's destination is resolved.
	int32 ResolvedStage = INDEX_NONE;
	int32 ExpectedPlayers = 0;
	bool bDedicatedLobby = false;
	bool bStartOnArrival = false;
	bool bArrivalCancelled = false;
	bool bStageSelected = false;
	double ArrivalDeadline = 0;
	// Monotonic time on the authority, shared by everyone before the hiding countdown starts.
	double StageRevealAt = 0;

private:
	FDelegateHandle MapLoadedHandle;
};
namespace TBLobbySettings
{
	inline constexpr int32 RandomStageId = 0;
	inline constexpr int32 DemoStageId = 1;
	inline constexpr int32 HouseStageId = 3;
	inline constexpr int32 MapleHouseStageId = 24;
	inline constexpr int32 CornerFlatStageId = 25;
	inline constexpr int32 MapleAtticStageId = 26;
	inline bool IsResidentialStage(int32 Id)
	{
		return Id == MapleHouseStageId || Id == CornerFlatStageId || Id == MapleAtticStageId;
	}
	const TCHAR* StagePath(int32 Index);
	bool IsPlayableStageId(int32 Index);
	int32 StagePageCount();
	int32 StagePage(int32 Index);
	int32 AdjacentStage(int32 Index, int32 Direction);
	TSoftObjectPtr<UTexture2D> StagePreview(int32 Index);
	FString StageDisplayName(int32 Index);
	bool IsStageAvailable(int32 Index);
	// Called after the host/readiness checks; arrival reuses the cached random destination.
	void ResolveStageForStart(UWorld* World);
	void ResetStageResolution(UWorld* World);
	int32 StageIndex(const UWorld* World);
	int32 StageItemCount(int32 Index);
	int32 AvailableItems(UWorld* World);
	void SelectStage(ATBController* Host, int32 Index);
	void Restore(ATBGameMode* Mode);
	bool IsLobby(const UWorld* World);
	// マップ名（パスやPIEの接頭辞が付いていてもよい）がロビーか。ロビーかどうかの判断はここだけ。
	bool IsLobbyMapName(const FString& MapName);
	// Empty on success, otherwise a reason suitable for display.
	FString TryTravel(ATBGameMode* Mode, bool StartMatch);
	inline bool Travel(ATBGameMode* Mode, bool StartMatch) { return TryTravel(Mode, StartMatch).IsEmpty(); }
	void TickArrival(ATBGameMode* Mode);
	void CancelTravel(UWorld* World);
	bool ShouldTravelToStage(const UWorld* World);
	bool HandleClick(ATBController* Controller, FName Name);
} // namespace TBLobbySettings
