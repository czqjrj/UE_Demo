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
 *  - 训练木桩静态网格（/Game/Meshes/TrainingDummy/SM_TrainingDummy，由 Blender 脚本生成：
 *    圆木身体 + 左右横臂 + 前伸腿桩 + 头部 + 胸口红白靶心 + 麻绳/铁钉装饰，约 175cm 高、105cm 宽）；
 *  - 炮口位置（Muzzle，位于木桩胸口靶心高度，子弹从这里生成）。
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

	/** 木桩静态网格（SM_TrainingDummy，原点在脚底，+X 为正面）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* DummyMesh;

	/** 子弹生成位置（木桩胸口靶心高度）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* Muzzle;

	/** 开火间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.5"))
	float FireInterval;

	/** 首次开火前的额外延迟（秒）；实际首次延迟还会叠加一点随机值，避免多木桩齐射。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.0"))
	float InitialFireDelay;

	/** 每发子弹的伤害值。玩家 MaxHealth = 100 时，10 点伤害约 10 发致死。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "1.0"))
	float BulletDamage;

	/** 子弹飞行速度（cm/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "50.0"))
	float BulletSpeed;

	/** 开火距离上限（cm）；玩家超出该距离时不开火。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "50.0"))
	float FireRange;

	/** 子弹类；默认使用 AMyEnemyProjectile，可在蓝图子类里替换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dummy|Combat")
	TSubclassOf<AMyEnemyProjectile> ProjectileClass;

private:
	/** 循环开火定时器句柄。 */
	FTimerHandle FireTimerHandle;
};
