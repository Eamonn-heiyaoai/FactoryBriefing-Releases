# SPDX-License-Identifier: MPL-2.0
[CmdletBinding()]
param([switch]$Deploy,[switch]$Full,[int]$Workers=3,[string]$EngineRoot=$env:FB_ENGINE,
      [string]$GameRoot=$env:FB_GAME)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
if (!$EngineRoot -or !$GameRoot) { throw 'Set FB_ENGINE and FB_GAME or pass both root paths.' }
$EngineRoot=(Resolve-Path -LiteralPath $EngineRoot).Path
$GameRoot=(Resolve-Path -LiteralPath $GameRoot).Path
$project=Join-Path $PSScriptRoot 'SteamProject\FactoryGame.uproject'
$plugin=Join-Path $PSScriptRoot 'SteamProject\Mods\FactoryBriefing'
$source=Join-Path $PSScriptRoot 'FactoryBriefing'
New-Item -ItemType Directory -Path $plugin -Force | Out-Null
$meta=Get-Content "$source\FactoryBriefing.uplugin" -Raw | ConvertFrom-Json
# Steam SDK accessors plus the factory for a detached, local HUD representation.
# SaveIdentifier isn't a reflected UPROPERTY. No save parsing or object offsets at runtime.
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs=& $vswhere -products '*' -version '[17,18)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
$tool=(Get-ChildItem "$vs\VC\Tools\MSVC\*\bin\Hostx64\x64\lib.exe" | Sort-Object FullName | Select-Object -Last 1).DirectoryName
if(!$tool){throw 'VS 2022 x64 tools required'}
$api="$plugin\Intermediate\WorldApi"
[IO.Directory]::CreateDirectory($api) | Out-Null
$module='FactoryGameSteam-FactoryGame-Win64-Shipping.dll'
$symbols=@('?Get@UFGSaveSession@@SAPEAV1@PEAVUWorld@@@Z','?GetSaveIdentifier@UFGSaveSession@@QEAA?AVFString@@XZ')
$symbols+='?CreateNewRepresentationNoActor@AFGActorRepresentationManager@@QEAAPEAVUFGActorRepresentation@@U?$TVector@N@Math@UE@@PEAVUTexture2D@@UFLinearColor@@M_N3W4ERepresentationType@@V?$TSubclassOf@VUFGActorRepresentation@@@@@Z'
$exports=& "$tool\dumpbin.exe" /nologo /exports "$GameRoot\FactoryGame\Binaries\Win64\$module" | Select-String -SimpleMatch -Pattern $symbols
if($LASTEXITCODE){throw 'Cannot validate FactoryGame API'}
foreach($symbol in $symbols){ if(!($exports | Select-String -SimpleMatch -Pattern $symbol)){throw "Incompatible FactoryGame public API: $symbol"} }
@("LIBRARY $module","EXPORTS")+$symbols | Set-Content "$api\WorldApi.def" -Encoding ascii
& "$tool\lib.exe" /nologo /machine:x64 "/def:$api\WorldApi.def" "/out:$api\WorldApi.lib"
if($LASTEXITCODE){throw 'Failed to generate world API import library'}
$meta | Select-Object -ExcludeProperty Plugins | ConvertTo-Json -Depth 8 | Set-Content "$plugin\FactoryBriefing.uplugin" -Encoding utf8NoBOM
foreach($file in Get-ChildItem "$source\Source" -File -Recurse) {
    $dest=Join-Path $plugin ([IO.Path]::GetRelativePath($source,$file.FullName))
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($dest)) | Out-Null
    if(!(Test-Path $dest) -or (Get-FileHash $file.FullName).Hash -ne (Get-FileHash $dest).Hash){Copy-Item $file.FullName $dest -Force}
}
. "$PSScriptRoot/tools/PackageFiles.ps1"
# Reject missing sources or stale files left in the staging tree after a rename.
$compiledFiles=@(
    foreach ($root in $plugin,"$PSScriptRoot/SteamProject") {
        $prefix=Split-Path $root -Leaf
        foreach ($file in Get-ChildItem "$root/Source" -File -Recurse) {
            "$prefix/" + [IO.Path]::GetRelativePath($root,$file.FullName).Replace('\','/')
        }
    }
)
if (Compare-Object $projectSources $compiledFiles -CaseSensitive) {
    throw 'Staged sources differ from tools/PackageFiles.ps1. Check the list and rebuild from a clean tree.'
}
$info=Get-Content "$EngineRoot\Engine\Build\Build.version" -Raw | ConvertFrom-Json
if("$($info.MajorVersion).$($info.MinorVersion).$($info.PatchVersion)" -ne '5.6.1'){throw 'Unexpected UE version'}
$env:TEMP=$env:TMP=Join-Path $PSScriptRoot 'Temp'
$env:DOTNET_CLI_HOME=Join-Path $PSScriptRoot 'DotNetHome'
$env:DOTNET_CLI_TELEMETRY_OPTOUT='1'
$env:NUGET_PACKAGES=Join-Path $PSScriptRoot 'Packages'
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath',"$PSScriptRoot\DerivedDataCache",'Process')
New-Item -ItemType Directory -Force -Path $env:TEMP,'Logs' | Out-Null
$log=Join-Path $PSScriptRoot "Logs\Steam-$(Get-Date -Format yyyyMMdd-HHmmss).log"
$buildArgs=@('FactoryGameSteam','Win64','Shipping',"-Project=$project",'-WaitMutex','-NoHotReloadFromIDE','-NoUBA','-NoXGE',"-MaxParallelActions=$Workers")
if(!$Full){$buildArgs+='-Module=FactoryBriefing'}
& "$EngineRoot\Engine\Build\BatchFiles\Build.bat" @buildArgs 2>&1 | Tee-Object -FilePath $log
if($LASTEXITCODE){throw "Compilation failed. See $log"}
# Code-only Steam mod. Alpakit sets the same SML module id when staging.

if($meta.CanContainContent){throw 'Use Alpakit for cooked content'}
$dll='FactoryGameSteam-FactoryBriefing-Win64-Shipping.dll'
$modules='FactoryGameSteam-Win64-Shipping.modules'
$out=Join-Path $PSScriptRoot 'Dist'
$package=Join-Path $out "FactoryBriefing-$($meta.SemVersion)-Steam-$(Get-Date -Format yyyyMMdd-HHmmss)"
$binaryFolder="$package\Binaries\Win64"
New-Item -ItemType Directory -Path $binaryFolder | Out-Null
Copy-Item "$plugin\Binaries\Win64\$dll" -Destination $binaryFolder
$meta | ConvertTo-Json -Depth 8 | Set-Content "$package\FactoryBriefing.uplugin" -Encoding utf8NoBOM
@{BuildId='SML';Modules=@{FactoryBriefing=$dll}} | ConvertTo-Json | Set-Content "$binaryFolder\$modules" -Encoding utf8NoBOM
foreach ($rel in $noticeFiles) {
    $to=Join-Path $package $rel
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)) | Out-Null
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $rel) -Destination $to
}
$zip=[IO.Compression.ZipFile]::Open((Join-Path $package $sourceZipName),'Create')
try {
    foreach ($rel in $sourceFiles) {
        [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,(Join-Path $PSScriptRoot $rel),$rel) | Out-Null
    }
} finally { $zip.Dispose() }
[IO.Compression.ZipFile]::CreateFromDirectory($package,"$package.zip")
$sha = (Get-FileHash "$package.zip" -Algorithm SHA256).Hash
"$sha  $([IO.Path]::GetFileName($package)).zip" | Set-Content "$package.zip.sha256" -Encoding ascii
& "$PSScriptRoot/tools/VerifyPackage.ps1" -Package "$package.zip"
Write-Host "Package $package.zip / SHA256 $sha"
if ($Deploy) {
    if(Get-Process 'FactoryGame*' -ErrorAction SilentlyContinue){throw 'Close game before deploying'}
    $target=Join-Path $GameRoot 'FactoryGame\Mods\FactoryBriefing'
    if((Get-Content "$GameRoot\FactoryGame\Mods\SML\SML.uplugin" -Raw | ConvertFrom-Json).SemVersion -ne '3.12.1'){throw 'SML changed'}
    if((Get-Content "$GameRoot\FactoryGame\Binaries\Win64\$modules" -Raw | ConvertFrom-Json).BuildId -ne '588266'){throw 'Game build changed'}
    if(Test-Path $target){
        if(!(Test-Path "$out\deployed.sha256") -or (Get-FileHash "$target\Binaries\Win64\$dll").Hash -ne (Get-Content "$out\deployed.sha256" -First 1)){throw 'Unrecognized existing install'}
    }
    New-Item -ItemType Directory -Path "$target\Binaries\Win64" -Force | Out-Null
    Copy-Item "$binaryFolder\$dll","$binaryFolder\$modules" -Destination "$target\Binaries\Win64" -Force
    Copy-Item "$package\FactoryBriefing.uplugin" -Destination $target -Force
    foreach ($rel in ($noticeFiles + @($sourceZipName))) {
        $to=Join-Path $target $rel
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($to)) | Out-Null
        Copy-Item -LiteralPath (Join-Path $package $rel) -Destination $to -Force
    }
    $hash=(Get-FileHash "$target\Binaries\Win64\$dll").Hash
    if ($hash -ne (Get-FileHash "$binaryFolder\$dll").Hash) {throw 'Deployment failed'}
    Set-Content "$out\deployed.sha256" $hash
    Write-Host "Deployed $target"
}
