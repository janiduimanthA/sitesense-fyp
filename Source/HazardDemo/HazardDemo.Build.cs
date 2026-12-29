// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class HazardDemo : ModuleRules
{
	public HazardDemo(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"AIModule",
			"StateTreeModule",
			"GameplayStateTreeModule",
			"UMG",
			"Slate",
			"SlateCore"
		});

		PrivateDependencyModuleNames.AddRange(new string[] { "HTTP", "Json", "JsonUtilities" });

		PublicIncludePaths.AddRange(new string[] {
			"HazardDemo",
			"HazardDemo/Variant_Horror",
			"HazardDemo/Variant_Horror/UI",
			"HazardDemo/Variant_Shooter",
			"HazardDemo/Variant_Shooter/AI",
			"HazardDemo/Variant_Shooter/UI",
			"HazardDemo/Variant_Shooter/Weapons"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
