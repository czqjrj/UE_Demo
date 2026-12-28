// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "demoGameModeBase.generated.h"

/**
 * demo 项目的游戏规则类。
 *
 * 当前职责：
 *  - 指定使用自定义玩家控制器 AMyPlayerController（由它在 BeginPlay 里创建并持有 UI）；
 *  - 明确 Pawn 来源策略：DefaultPawnClass = nullptr，玩家角色由关卡摆放的
 *    BP_MyBaseCharacter 蓝图（AutoPossess Player0）提供，不生成默认 Pawn；
 *  - 关卡开始时在玩家周围生成若干训练木桩（AMyDummyTarget），木桩会定时朝玩家发射子弹。
 *
 * 启用方式（二选一，当前用的是第一种）：
 *  - Config/DefaultEngine.ini：GlobalDefaultGameMode=/Script/demo.demoGameModeBase
 *    （所有关卡默认使用，关卡 World Settings 里若单独设置会覆盖它）
 *  - 或在具体关卡的 World Settings → GameModeOverride 里指定。
 */
UCLASS()
class DEMO_API AdemoGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	// 构造函数：设置 PlayerControllerClass，并关闭默认 Pawn 生成
	AdemoGameModeBase();

protected:
	// 关卡开始：在玩家周围生成训练木桩
	virtual void BeginPlay() override;

private:
	/**
	 * 在玩家周围按固定偏移摆放几个训练木桩。
	 * 偏移在玩家局部坐标系里定义（X 前方、Y 右侧），并向下打射线贴合地面；
	 * 取不到玩家 Pawn 时退回 PlayerStart 的位置；都取不到则跳过生成并打印警告。
	 */
	void SpawnDummyTargets();
};
