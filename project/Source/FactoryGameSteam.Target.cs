using UnrealBuildTool;
// Named like the game's own target so the DLL links to FactoryGameSteam-<Engine module>-Win64-Shipping.dll.
// Settings follow SML v3.12.1 Source/FactoryShared.Target.cs, without the FactoryGame module (which needs Wwise).
public class FactoryGameSteamTarget : TargetRules
{
	public FactoryGameSteamTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		BuildEnvironment = TargetBuildEnvironment.Shared;
		LinkType = TargetLinkType.Modular;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		bIsPublicBuild = true;
		bOverrideAppNameForSharedBuild = true;
		bOverrideBuildEnvironment = true;
		bUseLoggingInShipping = true;
		bUseConsoleInShipping = true;
		bUseChecksInShipping = true;
		bAllowGeneratedIniWhenCooked = true;
		bUsePDBFiles = false;
		bSupportEditAndContinue = false;
		bWithPushModel = true;
		GlobalDefinitions.Add("UE_WITH_CHEAT_MANAGER=1");
		GlobalDefinitions.Add("STOREFRONT_ID=steam");
		GlobalDefinitions.Add("UE_PROJECT_STEAMSHIPPINGID=526870");
		ExtraModuleNames.Add("HorizontalJetpackHost");
	}
}
