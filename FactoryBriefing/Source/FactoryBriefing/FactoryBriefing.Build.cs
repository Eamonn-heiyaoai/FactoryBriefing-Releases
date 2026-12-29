// SPDX-License-Identifier: MPL-2.0
using UnrealBuildTool;
public class FactoryBriefing : ModuleRules
{
    public FactoryBriefing(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
        CppStandard = CppStandardVersion.Cpp20;
        PublicAdditionalLibraries.Add(System.IO.Path.Combine(PluginDirectory, "Intermediate", "WorldApi", "WorldApi.lib"));
        PrivateDependencyModuleNames.AddRange(new[] {
            "Core","CoreUObject","Engine","InputCore","Slate","SlateCore","ApplicationCore","UMG"
        });
    }
}
