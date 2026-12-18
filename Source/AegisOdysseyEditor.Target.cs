// Fill out your copyright notice in the Description page of Project Settings.

using UnrealBuildTool;
using System.Collections.Generic;

public class AegisOdysseyEditorTarget : TargetRules
{
	// 编辑器目标同时加载玩法模块和调试工具，游戏目标仍单独构建玩法。
	public AegisOdysseyEditorTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Editor;
		// 编辑器目标与 UnrealEditor 共享构建产物，构建设置和头文件顺序按 UE 5.8 固定。
		DefaultBuildSettings = BuildSettingsVersion.V7;
		IncludeOrderVersion = EngineIncludeOrderVersion.Unreal5_8;

		ExtraModuleNames.AddRange(new string[] { "AegisOdyssey", "AegisOdysseyEditor" });
	}
}
