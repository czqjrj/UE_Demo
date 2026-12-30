// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "demoGameModeBase.generated.h"

/** 分数变化广播：参数是变化后的新总分（和 01 篇的 FMyHealthChangedEvent 一个套路）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyScoreChangedEvent, int32, NewScore);

/** 对局结束广播：bVictory 为 true 表示玩家胜利（木桩全灭），false 表示玩家失败（玩家死亡）。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyGameEndedEvent, bool, bVictory);

/**
 * demo 项目的游戏规则类。
 *
 * 当前职责：
 *  - 指定使用自定义玩家控制器 AMyPlayerController（由它在 BeginPlay 里创建并持有 UI）；
 *  - 指定默认 Pawn 为蓝图 BP_MyBaseCharacter（找不到时退回 AMyBaseCharacter），
 *    由 GameMode 在关卡的 PlayerStart（出生点）处生成并附身；
 *    （关卡里不再手动摆放角色，“再来一局”重载关卡后也会从 PlayerStart 重新出生）
 *  - 关卡开始时在玩家周围生成 3 个训练木桩（AMyDummyTarget），木桩会定时朝玩家发射子弹；
 *  - 管理本局分数：订阅每个木桩的 OnDeath，击杀一个加 ScorePerKill 分，并通过 OnScoreChanged 广播；
 *  - 管理胜负：木桩全部被击杀 → 广播 OnGameEnded(true)；玩家死亡由控制器调用 NotifyPlayerDefeated() → 广播 OnGameEnded(false)。每局只广播一次。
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
	// 构造函数：设置 PlayerControllerClass、默认 Pawn（BP_MyBaseCharacter）和分数默认值
	AdemoGameModeBase();

	/** 当前总分（只读）；要改分数一律走 AddScore。 */
	UFUNCTION(BlueprintPure, Category = "Score")
	int32 GetScore() const { return Score; }

	/** 加分并广播 OnScoreChanged。订阅方绑完后要自己读一次 GetScore() 同步初始值。 */
	UFUNCTION(BlueprintCallable, Category = "Score")
	void AddScore(int32 Delta);

	/** 分数变化事件：只在 AddScore 真正改动了分数时广播新总分。 */
	UPROPERTY(BlueprintAssignable, Category = "Score")
	FMyScoreChangedEvent OnScoreChanged;

	/** 对局结束事件（胜/负都会广播，且只广播一次）。PlayerController 订阅后显示结算文字。 */
	UPROPERTY(BlueprintAssignable, Category = "Game")
	FMyGameEndedEvent OnGameEnded;

	/** 玩家死亡时由 AMyPlayerController::OnDeath 调用：结束对局并广播失败。 */
	UFUNCTION(BlueprintCallable, Category = "Game")
	void NotifyPlayerDefeated();

protected:
	// 关卡开始：在玩家周围生成训练木桩
	virtual void BeginPlay() override;

	/** 木桩死亡回调：在 SpawnDummyTargets 里绑定到每个木桩的 HealthComponent->OnDeath。 */
	UFUNCTION()
	void HandleDummyDeath(AActor* Killer);

private:
	/**
	 * 在玩家四周按固定偏移生成 3 个训练木桩（AMyDummyTarget），并订阅它们的死亡事件。
	 * 取不到玩家 Pawn 时跳过并打印警告。
	 */
	void SpawnDummyTargets();

	/** 结束对局并广播 OnGameEnded；已经结束过则直接返回，保证胜负只结算一次。 */
	void EndGame(bool bVictory);

	/** 每击杀一个木桩加多少分。 */
	UPROPERTY(EditAnywhere, Category = "Score", meta = (ClampMin = "0"))
	int32 ScorePerKill;

	/** 当前总分，只能通过 AddScore 修改。 */
	int32 Score;

	/** 还没有被击杀的木桩数量；SpawnDummyTargets 时按实际生成数量初始化。 */
	int32 RemainingDummies;

	/** 对局是否已经结束（胜利或失败），保证 OnGameEnded 只广播一次。 */
	bool bGameEnded;
};
