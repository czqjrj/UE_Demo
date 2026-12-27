// Copyright Epic Games, Inc. All Rights Reserved.


#include "demoGameModeBase.h"
#include "MyPlayerController.h"

// 构造函数：指定本局游戏使用哪个玩家控制器，并明确 Pawn 的来源策略。
// GameMode spawns 玩家时（RestartPlayer）会用这个类创建 PlayerController，
// 之后 AMyPlayerController::BeginPlay 负责创建 UI（bp_ui）。
AdemoGameModeBase::AdemoGameModeBase()
{
	PlayerControllerClass = AMyPlayerController::StaticClass();

	// 本项目的玩家角色由关卡直接摆放（BP_MyBaseCharacter 蓝图，AutoPossess Player0），
	// 关闭 GameMode 的默认 Pawn 生成：避免关卡没摆角色时退回生成一个没有相机/动画的 ADefaultPawn。
	DefaultPawnClass = nullptr;
}
