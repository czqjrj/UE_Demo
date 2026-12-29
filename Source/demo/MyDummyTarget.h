// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "MyDamageable.h"
#include "MyDummyTarget.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UMyHealthComponent;
class AMyEnemyProjectile;

/**
 * 训练木桩：站在原地、每隔几秒朝玩家打一发子弹的靶子，同时自己也能挨打。
 *
 * 组件（4 个）：
 *  - RootScene：根组件，Actor 原点 = 木桩脚底，方便按地面坐标摆放；
 *  - DummyMesh：Blender 做的木桩模型 /Game/Meshes/TrainingDummy/SM_TrainingDummy
 *    （约 175cm 高，原点在脚底、正面朝 +X），碰撞 BlockAll；
 *  - Muzzle：子弹生成位置，放在胸口靶心高度（Z = 105cm）；
 *  - HealthComponent：生命值组件，默认 50 血；血量归零时木桩销毁自己。
 *
 * 逻辑（三步）：
 *  - BeginPlay：挂循环开火定时器 + 订阅自身生命值组件的 OnDeath；
 *  - FireAtPlayer：找到玩家 → 朝玩家生成一颗子弹（默认 AMyEnemyProjectile），
 *    扣血由子弹命中时通过 IMyDamageable 接口完成，木桩自己不管伤害；
 *  - ApplyDamage_Implementation：实现 IMyDamageable，把受到的伤害转交给 HealthComponent。
 *
 * 为了保持简单，这里刻意没有做：射程判断（子弹靠自身存活时间自然限制距离）、
 * 多木桩错峰开火（几个木桩会同帧齐射）、玩家死亡后停火（死亡后生命组件本来就不吃伤害）、
 * 木桩死亡后的重生。
 */
UCLASS()
class DEMO_API AMyDummyTarget : public AActor, public IMyDamageable
{
	GENERATED_BODY()

public:
	AMyDummyTarget();

	/**
	 * IMyDamageable 实现：把伤害转交给 HealthComponent（扣血、广播事件、死亡判定都在组件里）。
	 * 会忽略来自其它木桩的伤害（友军保护），避免木桩流弹互相打死、自动加分。
	 */
	virtual void ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator) override;

	/** 获取生命值组件（GameMode 通过它订阅 OnDeath 来加分，测试代码也通过它读血量）。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	UMyHealthComponent* GetHealthComponent() const { return HealthComponent; }

protected:
	/** 订阅自身死亡事件并挂循环开火定时器。 */
	virtual void BeginPlay() override;

	/** 定时器回调：朝当前玩家发射一发子弹；命中与扣血由子弹自己完成。 */
	void FireAtPlayer();

	/**
	 * 生命值组件的死亡回调（只在血量第一次降到 0 时触发一次）：
	 * 停止开火并销毁木桩自己。加分由 GameMode 自己订阅 OnDeath 完成，木桩不依赖 GameMode。
	 */
	UFUNCTION()
	void HandleDeath(AActor* Killer);

	/** 根组件（Actor 原点 = 木桩脚底）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* RootScene;

	/** 木桩模型（原点在脚底，+X 为正面）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* DummyMesh;

	/** 子弹生成位置（胸口靶心高度）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* Muzzle;

	/** 木桩的生命值组件：默认 50 血，玩家 AttackDamage = 25 时两下打掉。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UMyHealthComponent* HealthComponent;

	/** 开火间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.5"))
	float FireInterval;

	/** 每发子弹的伤害值。玩家 MaxHealth = 100 时，10 点伤害需要 10 发打死。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "1.0"))
	float BulletDamage;

	/** 子弹飞行速度（cm/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "50.0"))
	float BulletSpeed;

	/** 子弹类；默认 AMyEnemyProjectile，可在蓝图子类里换成别的。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dummy|Combat")
	TSubclassOf<AMyEnemyProjectile> ProjectileClass;

private:
	/** 循环开火定时器句柄。 */
	FTimerHandle FireTimerHandle;
};
