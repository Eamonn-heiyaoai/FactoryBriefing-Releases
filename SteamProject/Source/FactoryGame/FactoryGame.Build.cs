// SPDX-License-Identifier: MPL-2.0
using UnrealBuildTool;
public class FactoryGame : ModuleRules
{
    public FactoryGame(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        PrivateDependencyModuleNames.AddRange(new[] {"Core", "CoreUObject", "Engine"});
    }
}
