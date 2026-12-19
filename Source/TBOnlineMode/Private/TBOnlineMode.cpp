// Copyright (c) 2026 Mochilist. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/CommandLine.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/Parse.h"
#include "Modules/ModuleManager.h"

// OnlineSubsystem プラグインが既定のサービスを読み込む前に、今回の起動だけ設定を差し替える。
class FTBOnlineModeModule final : public IModuleInterface
{
public:
	void StartupModule() override
	{
		const TCHAR* Args = FCommandLine::Get();
		const bool bLAN = FParse::Param(Args, TEXT("LANMode")) || FParse::Param(Args, TEXT("nosteam"));
		const bool bSteam = FParse::Param(Args, TEXT("SteamMode"));
		if (!bLAN && !bSteam) return;
		if (bLAN && bSteam)
		{
			UE_LOG(LogTemp, Warning, TEXT("[TBOnlineMode] Conflicting options, using LAN."));
		}

		const TCHAR* Service = bLAN ? TEXT("Null") : TEXT("Steam");
		const TCHAR* EnableSteam = bLAN ? TEXT("false") : TEXT("true");
		const TCHAR* Driver = bLAN ? TEXT("/Script/OnlineSubsystemUtils.IpNetDriver")
		                           : TEXT("/Script/SteamSockets.SteamSocketsNetDriver");
		FString Layer = FString::Printf(
		    TEXT("[OnlineSubsystem]\nDefaultPlatformService=%s\n")
		    TEXT("[OnlineSubsystemSteam]\nbEnabled=%s\nbUseSteamNetworking=%s\n")
		    TEXT("[/Script/Engine.GameEngine]\n"), Service, EnableSteam, EnableSteam);

		// リプレイ等のドライバーはそのまま残し、代替ドライバーも同じ通信方式に揃える。
		TArray<FString> Definitions;
		GConfig->GetArray(TEXT("/Script/Engine.GameEngine"), TEXT("NetDriverDefinitions"), Definitions, GEngineIni);
		for (const FString& Definition : Definitions)
		{
			if (Definition.Contains(TEXT("DefName=\"GameNetDriver\"")))
			{
				Layer += FString::Printf(TEXT("-NetDriverDefinitions=%s\n"), *Definition);
			}
		}
		Layer += FString::Printf(
		    TEXT("+NetDriverDefinitions=(DefName=\"GameNetDriver\",DriverClassName=\"%s\",DriverClassNameFallback=\"%s\")\n"),
		    Driver, Driver);
		FConfigBranch* Branch = GConfig->FindBranch(NAME_None, GEngineIni);
		if (!Branch || !Branch->AddDynamicLayerStringToHierarchy(TEXT("TBOnlineMode.ini"), Layer))
		{
			UE_LOG(LogTemp, Error, TEXT("[TBOnlineMode] Could not apply %s mode."), Service);
			return;
		}
		UE_LOG(LogTemp, Display, TEXT("[TBOnlineMode] Service=%s Driver=%s"), Service, Driver);
	}
};

IMPLEMENT_MODULE(FTBOnlineModeModule, TBOnlineMode)
