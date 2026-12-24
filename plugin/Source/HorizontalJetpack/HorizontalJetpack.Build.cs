using UnrealBuildTool;

// Engine modules only. The jetpack is read through reflection, so the FactoryGame module (and Wwise) is not needed.
public class HorizontalJetpack : ModuleRules
{
	public HorizontalJetpack(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		CppStandard = CppStandardVersion.Cpp20;
		PrivateDependencyModuleNames.AddRange(new[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput" });
	}
}
