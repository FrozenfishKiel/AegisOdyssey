// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;

public class AegisOdyssey : ModuleRules
{
	// 设施公开智能对象操作位和建筑破碎资产类型。切割模型的工具留在编辑器，游戏只模拟生成好的碎块。
	public AegisOdyssey(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"SmartObjectsModule", // 工作台在服务端向智能对象子系统申请唯一操作位。
			"GeometryCollectionEngine", // 建筑成功拆除后，各个观察者独立模拟短时碎片。
			"Core", "CoreUObject", "Engine", "InputCore","ModularGameplay" , "GameplayTags","GameplayAbilities","GameplayTasks" , "ModularGameplayActors" , "GameFeatures",
			"Chaos", "EnhancedInput" , "Slate" , "SlateCore" , "Networking" , "UIExtension","GameplayStateTreeModule","StateTreeModule","AIModule","MotionWarping","NavigationSystem","PropertyBindingUtils","Niagara","IKRig"
		});

		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"ModularGameplay","UMG" , "GameFeatures" , "NetCore" , "Slate" , "SlateCore" , "Networking" , "CommonUI"
			,"CommonInput" , "CommonUser" , "CommonGame" , "UIExtension" , "CommonStartupLoadingScreen" , "CommonLoadingScreen","ModelViewViewModel"
			,"PhysicsCore" // 建筑选址查询模型的已烹制简单碰撞。
			,"UnrealEd", "AnimationCore" // 持长柄武器时用引擎的两骨 IK 保持上臂和前臂骨长。
		});

		// 测试以编辑器方式编译树，运行时沿用已有 StateTree 模块。
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("StateTreeEditorModule");
		}

		// To include OnlineSubsystemSteam, add it to the plugins section in your uproject file with the Enabled attribute set to true
	}
}
