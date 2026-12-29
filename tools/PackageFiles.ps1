# SPDX-License-Identifier: MPL-2.0
# Explicit allowlist. The source archive must also build without Git.
$noticeFiles=@('LICENSE','docs/LICENSE','SOURCE.md','THIRD_PARTY_NOTICES.md','TRADEMARKS.md')
$sourceZipName='FactoryBriefing-Source.zip'
$projectSources=@(
    'FactoryBriefing/Source/FactoryBriefing/FactoryBriefing.Build.cs'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingBreakdown.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingDetails.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingDevices.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingDeviceTable.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingLocator.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingNearby.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingNetwork.inl'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingPanel.cpp'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingPanel.h'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingProbe.h'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingRates.h'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingRuntime.h'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingSubsystem.cpp'
    'FactoryBriefing/Source/FactoryBriefing/Private/BriefingSubsystem.h'
    'FactoryBriefing/Source/FactoryBriefing/Private/FactoryBriefing.cpp'
    'SteamProject/Source/FactoryGameSteam.Target.cs'
    'SteamProject/Source/FactoryGame/FactoryGame.Build.cs'
    'SteamProject/Source/FactoryGame/Private/FactoryGame.cpp'
)
$sourceFiles=$noticeFiles + $projectSources + @(
    'Build.ps1','BuildSteam.ps1','tools/PackageFiles.ps1','tools/VerifyPackage.ps1'
    'docs/Development.md','FactoryBriefing/FactoryBriefing.uplugin','SteamProject/FactoryGame.uproject'
    'Tests/Fixtures.cjs','Tests/Rates.cpp','Tests/VerifyDetails.ps1','Tests/VerifyFrames.ps1'
    'Tests/VerifyLocator.ps1','Tests/VerifyNear.ps1','Tests/VerifyWorldId.ps1'
)
