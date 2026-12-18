#pragma once

#include "AttributeSet.h"
#include "Engine/DeveloperSettings.h"
#include "UObject/SoftObjectPath.h"
#include "AOAIDebugSettings.generated.h"

// 编辑态为关卡对象准备的一条库存内容，由编辑器在 PIE/SIE 入场后经共享库存入口发放。
USTRUCT()
struct FAOAIDebugStartingItem
{
	GENERATED_BODY()

	// 真实物品定义类，用于按玩家的库存规则创建物品实例。
	UPROPERTY(EditAnywhere, Category = "Inventory", meta = (MetaClass = "/Script/AegisOdyssey.AOInventoryItemDefinition"))
	FSoftClassPath Item;

	// 入场时在所选库存中尝试放入的数量，取正整数。
	UPROPERTY(EditAnywhere, Category = "Inventory", meta = (ClampMin = "1"))
	int32 Count = 1;

	// 是否放入快捷栏。为 false 时只使用背包。
	UPROPERTY(EditAnywhere, Category = "Inventory")
	bool bQuickBar = true;
};

// 编辑态为对象指定的属性基值，由 GAS 在其属性集已就绪后接收。
USTRUCT()
struct FAOAIDebugStartingAttribute
{
	GENERATED_BODY()

	// 需要调整的 GAS 属性，属性所属的集合由角色现有能力配置决定。
	UPROPERTY(EditAnywhere, Category = "Attribute")
	FGameplayAttribute Attribute;

	// 进入 PIE/SIE 后写入的基值，运行中仍受已有属性规则约束。
	UPROPERTY(EditAnywhere, Category = "Attribute")
	float Value = 0.0f;
};

// 一名放置对象的编辑器调试配置，路径指向编辑世界中的具体实例。
USTRUCT()
struct FAOAIDebugTarget
{
	GENERATED_BODY()

	// 对象的关卡路径，PIE 中会解析到同一个已放置对象的运行副本。
	UPROPERTY(EditAnywhere, Category = "Target", meta = (AllowedClasses = "/Script/Engine.Actor"))
	FSoftObjectPath Actor;

	// 开启观察时是否绘出此对象当前的导航路径。
	UPROPERTY(EditAnywhere, Category = "Debug")
	bool bShowRoute = true;

	// 开启观察时是否显示此对象配置或运行中的行为分数。
	UPROPERTY(EditAnywhere, Category = "Debug")
	bool bShowScores = true;

	// 在编辑态配置的物品清单，每次 PIE/SIE 启动时发放一次。
	UPROPERTY(EditAnywhere, Category = "Startup")
	TArray<FAOAIDebugStartingItem> Items;

	// 在编辑态配置的属性基值，每次 PIE/SIE 启动时应用一次。
	UPROPERTY(EditAnywhere, Category = "Startup")
	TArray<FAOAIDebugStartingAttribute> Attributes;
};

// 工具的关卡调试档案，编辑态保存到项目配置供后续编辑器会话使用。
UCLASS(Config = AOAIDebug, DefaultConfig, meta = (DisplayName = "AI 调试工具"))
class UAOAIDebugSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	// 各关卡实例的观察选项和入场配置。编辑器修改，PIE 读取。
	UPROPERTY(Config, EditAnywhere, Category = "Targets", meta = (TitleProperty = "Actor"))
	TArray<FAOAIDebugTarget> Targets;
};
