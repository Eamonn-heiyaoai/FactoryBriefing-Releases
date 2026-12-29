// SPDX-License-Identifier: MPL-2.0
using UnrealBuildTool;
public class FactoryGameSteamTarget : TargetRules
{
    public FactoryGameSteamTarget(TargetInfo Target) : base(Target)
    {
        Type = TargetType.Game;
        LinkType = TargetLinkType.Modular;
        BuildEnvironment = TargetBuildEnvironment.Shared;
        bOverrideAppNameForSharedBuild = true;
        bOverrideBuildEnvironment = true;
        bIsPublicBuild = true;
        DefaultBuildSettings = BuildSettingsVersion.Latest;
        IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
        bUseChecksInShipping = true;
        bUseLoggingInShipping = true;
        bUseConsoleInShipping = true;
        bWithPushModel = true;
        bUsePDBFiles = false;
        bSupportEditAndContinue = false;
        GlobalDefinitions.Add("UE_WITH_CHEAT_MANAGER=1");
        GlobalDefinitions.Add("STOREFRONT_ID=steam");
        GlobalDefinitions.Add("UE_PROJECT_STEAMSHIPPINGID=526870");
        ExtraModuleNames.Add("FactoryGame");
    }
}
