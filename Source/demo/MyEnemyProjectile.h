// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "MyEnemyProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UProjectileMovementComponent;

/**
 * 木桩发射的子弹：一个会飞、会撞、会扣血的小 Actor。
 *
 * 组件（3 个）：
 *  - CollisionSphere：根组件，只管碰撞；只 Block Pawn 与 WorldStatic，其余通道 Ignore；
 *  - MeshComponent：Blender 做的飞弹模型 /Game/Meshes/EnemyProjectile/SM_EnemyProjectile
 *    （弹头朝 +X，约 34cm 长），NoCollision，纯外观；
 *  - ProjectileMovement：UProjectileMovementComponent，负责匀速直线飞行与扫掠碰撞检测。
 *
 * 生命周期：
 *  1. AMyDummyTarget::FireAtPlayer 里 SpawnActor 出来，然后调用 Launch(...)：给速度、
 *     记伤害/发起者、忽略发射者、挂 6 秒寿命；
 *  2. ProjectileMovement 每帧自动位移并扫掠；命中阻挡物时停止并广播 OnProjectileStop
 *     （BeginPlay 里用 AddDynamic 订阅的）；
 *  3. OnProjectileStop：如果命中的 Actor 实现了 IMyDamageable（玩家角色就是），
 *     调用 IMyDamageable::Execute_ApplyDamage 扣血，然后 Destroy 自己；
 *  4. 6 秒没撞到任何东西也会自动销毁（SetLifeSpan），不会留在场景里。
 *
 * 旧版是手写 Tick + AddActorWorldOffset 自己扫掠，现改用引擎组件；
 * 两种方案的对比见 Docs/CombatLoop/04_ProjectileLaunchMethods.html。
 */
UCLASS()
class DEMO_API AMyEnemyProjectile : public AActor
{
	GENERATED_BODY()

public:
	AMyEnemyProjectile();

	/**
	 * 起飞：设置速度、伤害和伤害来源，并做两样保险（忽略发射者 + 6 秒寿命）。
	 * 生成子弹的人（木桩）在 SpawnActor 之后调用它，且只调用一次。
	 * @param Direction    飞行方向（不用归一化）
	 * @param InSpeed      飞行速度（cm/s）
	 * @param InDamage     命中造成的伤害
	 * @param InInstigator 谁开的火（玩家死亡时的 Killer）
	 */
	void Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator);

protected:
	virtual void BeginPlay() override;

	/** 投射物停止时由 ProjectileMovement 的 OnProjectileStop 回调：扣血（若可受伤）并销毁。 */
	UFUNCTION()
	void OnProjectileStop(const FHitResult& ImpactResult);

	/** 碰撞球（根组件），半径 15cm，负责扫掠命中。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	USphereComponent* CollisionSphere;

	/** 视觉模型，不参与碰撞。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UStaticMeshComponent* MeshComponent;

	/** 投射物移动组件：负责飞行位移、扫掠碰撞、旋转朝向速度方向。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UProjectileMovementComponent* ProjectileMovement;

private:
	/** 命中造成的伤害。 */
	float Damage;

	/** 伤害来源（木桩）。弱引用：子弹不该阻止木桩被销毁。 */
	TWeakObjectPtr<AActor> DamageInstigator;
};
