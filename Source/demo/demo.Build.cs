// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

// demo 模块的构建规则：声明模块依赖与 PCH 策略
public class demo : ModuleRules
{
	public demo(ReadOnlyTargetRules Target) : base(Target)
	{
		// 使用显式/共享 PCH（UE4.27 默认推荐），加快编译
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
	
		// 公共依赖：本模块对外暴露的头文件会用到这些模块
		// Core/CoreUObject：UObject 基础；Engine：AActor/ACharacter/PlayerController 等；InputCore：输入绑定
		// UMG：MyUIBase.h 公开包含 TextBlock/ProgressBar 等控件头文件，必须显式声明
		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "UMG" });

		// 私有依赖：仅本模块 .cpp 内部使用
		PrivateDependencyModuleNames.AddRange(new string[] {  });

		// 如需 Slate UI 可取消注释：
		// PrivateDependencyModuleNames.AddRange(new string[] { "Slate", "SlateCore" });
		
		// 如需第三方模块（如 OnlineSubsystem），在 .uproject 的 Modules 里加 Enabled 后取消注释：
		// PrivateDependencyModuleNames.Add("OnlineSubsystem");

		// 仅主机平台需要的依赖示例：
		// if (Target.Platform == UnrealTargetPlatform.Win64) { PrivateDependencyModuleNames.Add("LinuxCore"); }
	}
}
