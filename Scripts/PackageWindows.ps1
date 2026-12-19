param(
    [Parameter(Mandatory=$true)][string]$EngineRoot,
    # 配布はShipping（LAN・Steamとも）。コンソールやTBBenchを使う確認・Steamの接続テストはDevelopment。
    [ValidateSet('Shipping','Development')][string]$Configuration = 'Shipping'
)
$ErrorActionPreference = 'Stop'
$ProjectRoot = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $ProjectRoot 'ToonStory.uproject'
$UAT = Join-Path $EngineRoot 'Engine\Build\BatchFiles\RunUAT.bat'
$Destination = Join-Path $ProjectRoot 'Builds\Windows'
$EngineConfig = [IO.File]::ReadAllText((Join-Path $ProjectRoot 'Config\DefaultEngine.ini'))
$IsSteam = $EngineConfig -match '(?m)^DefaultPlatformService=Steam\s*$'
if ($IsSteam -or $Configuration -eq 'Development') {
    $SteamAppIdMatch = [regex]::Match($EngineConfig, '(?m)^SteamDevAppId=([1-9][0-9]*)[ \t]*\r?$')
    if (!$SteamAppIdMatch.Success) { throw 'Steam mode requires a positive SteamDevAppId in Config/DefaultEngine.ini.' }
    $SteamAppId = $SteamAppIdMatch.Groups[1].Value
}
if (!(Test-Path $UAT)) { throw "RunUAT.bat not found: $UAT" }
foreach ($Map in @('Title', 'TB_Lobby', 'Arena', 'TB_ToyWorldDemoExpanded', 'TB_StylizedHouse')) {
    if (!(Test-Path (Join-Path $ProjectRoot "Content\Maps\$Map.umap"))) {
        throw "Missing /Game/Maps/$Map. Initialize/update the Content submodule before packaging."
    }
}
# 前の構成のexeや.pdbが残らないよう、出力先を空にしてから作る。
if (Test-Path $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
# Shippingでは.pdbを含めない。Developmentは落ちたときに調べられるよう残す。
[string[]]$DebugInfo = if ($Configuration -eq 'Shipping') { '-nodebuginfo' } else { @() }
& $UAT BuildCookRun "-project=$Project" -noP4 -platform=Win64 "-clientconfig=$Configuration" -build -cook -stage -pak -archive "-archivedirectory=$Destination" @DebugInfo
if ($LASTEXITCODE -ne 0) { throw "Packaging failed with code $LASTEXITCODE. Read the first UAT error." }
if ($Configuration -eq 'Development') {
    # 開発テスト専用。Steamで出すShippingには含めない（Steamから起動すればApp IDが渡る）。
    $ExecutableDirectories = Get-ChildItem -LiteralPath $Destination -Filter 'ToonStory*.exe' -File -Recurse |
        Select-Object -ExpandProperty DirectoryName -Unique
    foreach ($Directory in $ExecutableDirectories) {
        [IO.File]::WriteAllText((Join-Path $Directory 'steam_appid.txt'), "$SteamAppId`n", [Text.Encoding]::ASCII)
    }
    # 試遊用の起動ボタンは外側のexeの隣だけに置く。Steam配布時はSteamの起動オプションを使う。
    $Launcher = Get-ChildItem -LiteralPath $Destination -Filter ToonStory.exe -File -Recurse |
        Where-Object { $_.Directory.Name -ne 'Win64' } | Select-Object -First 1
    if (!$Launcher) { throw 'ToonStory.exe launcher was not found.' }
    foreach ($Mode in @('SteamMode', 'LANMode')) {
        $Command = '@echo off' + "`r`n" + 'start "" /D "%~dp0" "%~dp0ToonStory.exe" -' + $Mode + "`r`n"
        [IO.File]::WriteAllText((Join-Path $Launcher.DirectoryName "$Mode.cmd"), $Command, [Text.Encoding]::ASCII)
    }
}
Write-Host "Packaged output: $Destination"
