// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class MinecraftClone : ModuleRules
{
	public MinecraftClone(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[] {
			"Core",
			"CoreUObject",
			"Engine",
			"InputCore",
			"EnhancedInput",
			"UMG",
			"Slate",
			"SlateCore",
			"AIModule",
			"GameplayTasks",
			"NavigationSystem",
			"Json",
			"JsonUtilities",
			"ProceduralMeshComponent",
			"DeveloperSettings"
		});

		// ImageCore: FImage za citanje piksela iz Texture->Source (ItemMeshExtruder)
		PrivateDependencyModuleNames.AddRange(new string[] { "ImageCore" });

		// MeshDescription/StaticMeshDescription: mesh bloka iz modela u Blocks.json (BlockModel.cpp)
		PrivateDependencyModuleNames.AddRange(new string[] { "MeshDescription", "StaticMeshDescription", "PhysicsCore" });

		// ApplicationCore: zalijepi tekst iz meduspremnika u prozor znaka (SignEditScreenWidget)
		PrivateDependencyModuleNames.AddRange(new string[] { "ApplicationCore" });

		// RenderCore/RHI: vremena threadova, GPU-a i broj draw callova za snimku performansi (VoxelPerfRecorder)
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI" });

		PublicIncludePaths.AddRange(new string[] {
			"MinecraftClone",
			"MinecraftClone/World",
			"MinecraftClone/Generation",
			"MinecraftClone/Blocks",
			"MinecraftClone/Items",
			"MinecraftClone/Inventory",
			"MinecraftClone/UI",
			"MinecraftClone/Entities",
			"MinecraftClone/Entities/AI",
			"MinecraftClone/Combat",
			"MinecraftClone/Player",
			"MinecraftClone/Tests"
		});

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });

		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
