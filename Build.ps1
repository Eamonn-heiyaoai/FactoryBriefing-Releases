# SPDX-License-Identifier: MPL-2.0
[CmdletBinding()]
param(
    [string]$EngineRoot = $env:FB_ENGINE,
    [string]$GameRoot = $env:FB_GAME,
    [switch]$CoreOnly,
    [switch]$TestsOnly,
    [switch]$Deploy
)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$project = Join-Path $PSScriptRoot 'SteamProject\FactoryGame.uproject'
$plugin = Join-Path $PSScriptRoot 'FactoryBriefing'
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -products '*' -version '[17,18)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -latest -property installationPath
if (!$vs) { throw 'VS 2022 x64 C++ tools are required' }
$env:FB_VS = Join-Path $vs 'Common7\Tools\VsDevCmd.bat'
if (!(Test-Path $project)) { throw 'Missing Steam project' }
if (!(Test-Path "$plugin\FactoryBriefing.uplugin")) {throw 'Missing plugin'}
if ($CoreOnly) {
    & cmd.exe /d /s /c 'call "%FB_VS%" -arch=x64 -host_arch=x64 -no_logo && cl.exe /nologo /W4 /WX /std:c++20 /EHsc /utf-8 /O2 /IFactoryBriefing\Source\FactoryBriefing\Private Tests\Rates.cpp /FoTests\Rates.obj /FeTests\Rates.exe && Tests\Rates.exe'
    if ($LASTEXITCODE) { throw 'Core tests failed' }
    return
}
if (!$GameRoot) { throw 'Pass -GameRoot or set FB_GAME.' }
$GameRoot = (Resolve-Path -LiteralPath $GameRoot).Path
$env:FB_GAME = $GameRoot
$version = (Get-Content "$GameRoot\FactoryGame\Binaries\Win64\FactoryGameSteam-Win64-Shipping.modules" -Raw | ConvertFrom-Json).BuildId
$loader = Get-Content "$GameRoot\FactoryGame\Mods\SML\SML.uplugin" -Raw | ConvertFrom-Json
Write-Host "Game CL $version / SML $($loader.SemVersion) / $vs"
if ($version -ne '588266' -or $loader.SemVersion -ne '3.12.1') { Write-Warning 'Re-check compatibility before deploying a build.' }
& node.exe Tests\Fixtures.cjs
if ($LASTEXITCODE) { throw 'Game-data test fixtures failed' }
& cmd.exe /d /s /c 'call "%FB_VS%" -arch=x64 -host_arch=x64 -no_logo && cl.exe /nologo /W4 /WX /std:c++20 /EHsc /utf-8 /O2 /DFB_GAME_FIXTURES /IFactoryBriefing\Source\FactoryBriefing\Private Tests\Rates.cpp /FoTests\Rates.obj /FeTests\Rates.exe && Tests\Rates.exe'
if ($LASTEXITCODE) { throw 'Rates tests failed' }
if ($TestsOnly) { return }
if (!$EngineRoot) { throw "Pass -EngineRoot or set FB_ENGINE." }
& "$PSScriptRoot\BuildSteam.ps1" -EngineRoot $EngineRoot -GameRoot $GameRoot -Deploy:$Deploy
