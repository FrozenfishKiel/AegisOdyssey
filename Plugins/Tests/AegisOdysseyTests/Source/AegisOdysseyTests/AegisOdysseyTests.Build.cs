using UnrealBuildTool;

public class AegisOdysseyTests : ModuleRules
{
	public AegisOdysseyTests(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PrivateDependencyModuleNames.AddRange(new[]
		{
			"Core", "CoreUObject", "Engine", "AIModule", "GameplayTags", "SmartObjectsModule"
		});
	}
}
