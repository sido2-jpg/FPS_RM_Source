// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class FPS_RM : ModuleRules
{
	public FPS_RM(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore" });

		// Niagara:エフェクト(チャージ・着弾・弾の軌跡など)を C++ から出すために使う
		// AIModule / GameplayTasks / NavigationSystem:ボットの AI(AIController・移動)に使う
		PrivateDependencyModuleNames.AddRange(new string[] { "Niagara", "AIModule", "GameplayTasks", "NavigationSystem" });

		// UMG / Slate / SlateCore:C++ から Widget(準備OK ボタンなど)を出すために使う
		PrivateDependencyModuleNames.AddRange(new string[] { "UMG", "Slate", "SlateCore" });

		// ProceduralMeshComponent:形をコードで作る部品。L_Map1 の火星の山・惑星(AMarsBackdrop)に使う
		PrivateDependencyModuleNames.Add("ProceduralMeshComponent");

		// Uncomment if you are using Slate UI
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// Uncomment if you are using online features
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
