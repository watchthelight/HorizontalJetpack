using UnrealBuildTool;
public class HorizontalJetpackHost : ModuleRules { public HorizontalJetpackHost(ReadOnlyTargetRules Target) : base(Target) { PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs; PublicDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine" }); } }
