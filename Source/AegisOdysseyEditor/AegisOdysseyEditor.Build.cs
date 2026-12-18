using UnrealBuildTool;

public class AegisOdysseyEditor : ModuleRules
{
	// 建筑模型只在编辑器中切割。联机测试还需包含容器会话头文件引用的库存界面类型。
	public AegisOdysseyEditor(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "AegisOdyssey", "AIModule", "NavigationSystem",
			"GameplayAbilities", "GameplayTags", "DeveloperSettings", "UnrealEd",
			"Chaos", "FractureEngine", "DataflowCore", "GeometryCollectionEngine", "AssetRegistry",
			"Slate", "SlateCore", "InputCore", "ToolMenus", "PropertyEditor", "ModelViewViewModel"
		});
	}
}
