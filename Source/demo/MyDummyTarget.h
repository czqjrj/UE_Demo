// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "MyDummyTarget.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class AMyEnemyProjectile;

/**
 * 训练木桩：静止的木头人形状靶子，会按固定间隔向玩家发射子弹。
 *
 * 组成：
 *  - 根组件（仅用于定位，Actor 原点在木桩底部地面）；
 *  - 圆柱身体 + 横臂 + 方块头（全部用引擎自带 BasicShapes 拼出来，无需额外美术资源）；
 *  - 炮口位置（Muzzle，位于木桩胸口高度，子弹从这里生成）。
 *
 * 行为：
 *  - BeginPlay 启动循环定时器，每隔 FireInterval 秒调用 FireAtPlayer；
 *  - FireAtPlayer 找到 0 号玩家 Pawn（必须是 AMyBaseCharacter 或其蓝图子类），
 *    玩家已死亡或超出 FireRange 时不开火；
 *  - 开火时生成 ProjectileClass（默认 AMyEnemyProjectile）并调用 Launch；
 *    伤害记在子弹上，命中后由子弹调用 IMyDamageable::Execute_ApplyDamage 扣血；
 *  - 多个木桩的首次开火时间带随机错开，避免所有木桩同一时刻齐射。
 *
 * 可直接拖入关卡摆放，也可由 AdemoGameModeBase 在关卡开始时自动在玩家周围生成。
 */
UCLASS()
class DEMO_API AMyDummyTarget : public AActor
{
	GENERATED_BODY()

public:
	AMyDummyTarget();

protected:
	virtual void BeginPlay() override;

	/** 定时器回调：朝当前玩家发射一发子弹。 */
	void FireAtPlayer();

	/** 根组件（Actor 原点 = 木桩底部地面）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* RootScene;

	/** 身体：圆柱（引擎 BasicShapes/Cylinder）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* BodyMesh;

	/** 横臂：扁长方块（引擎 BasicShapes/Cube）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* ArmsMesh;

	/** 头部：小方块（引擎 BasicShapes/Cube）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* HeadMesh;

	/** 子弹生成位置（木桩胸口高度）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* Muzzle;

	/** 开火间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.2"))
	float FireInterval;

	/** 首次开火前的额外延迟（秒）；实际首次延迟还会叠加一点随机值，避免多木桩齐射。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.0"))
	float InitialFireDelay;

	/** 每发子弹的伤害值。玩家 MaxHealth = 100 时，10 点伤害约 10 发致死。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "1.0"))
	float BulletDamage;

	/** 子弹飞行速度（cm/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "100.0"))
	float BulletSpeed;

	/** 开火距离上限（cm）；玩家超出该距离时不开火。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "100.0"))
	float FireRange;

	/** 子弹类；默认使用 AMyEnemyProjectile，可在蓝图子类里替换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dummy|Combat")
	TSubclassOf<AMyEnemyProjectile> ProjectileClass;

private:
	/** 循环开火定时器句柄。 */
	FTimerHandle FireTimerHandle;
};
