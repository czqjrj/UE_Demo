// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "MyEnemyProjectile.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;

/**
 * 木桩敌人发射的子弹。
 *
 * 行为：
 *  - 由 AMyDummyTarget::FireAtPlayer 生成，并调用 Launch(...) 赋予方向与速度；
 *  - 每帧按 Velocity 做带扫掠的位移（AddActorWorldOffset），碰到 Pawn / WorldStatic 时停止；
 *  - 如果命中的 Actor 实现了 IMyDamageable（例如玩家角色 AMyBaseCharacter），
 *    调用 IMyDamageable::Execute_ApplyDamage 扣血，然后销毁自己；
 *  - 超过 LifeSeconds 秒未命中则自动销毁，避免飞出地图后永久残留。
 *
 * 碰撞设置：只对 Pawn 与 WorldStatic 产生阻挡，其余通道忽略；
 * 发射者（木桩）通过 UPrimitiveComponent::IgnoreActorWhenMoving(this, true) 加入忽略列表，避免刚出膛就撞到自己。
 */
UCLASS()
class DEMO_API AMyEnemyProjectile : public AActor
{
	GENERATED_BODY()

public:
	AMyEnemyProjectile();

	/**
	 * 赋予初速度与伤害，并记录伤害来源（木桩）。由生成者在 SpawnActor 之后调用。
	 * @param Direction     飞行方向（无需归一化）
	 * @param InSpeed       飞行速度（cm/s）
	 * @param InDamage      命中后造成的伤害
	 * @param InInstigator  造成伤害的 Actor（可为空）
	 */
	void Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator);

	virtual void Tick(float DeltaSeconds) override;

protected:
	/** 碰撞球：作为根组件，负责扫掠命中检测（半径 15cm，略大于弹体，容错更好）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	USphereComponent* CollisionSphere;

	/** 视觉模型（/Game/Meshes/EnemyProjectile/SM_EnemyProjectile，Blender 制作的飞弹，弹头朝 +X），不参与碰撞。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UStaticMeshComponent* MeshComponent;

	/** 红色点光源：让子弹在森林场景里更容易被看见。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UPointLightComponent* GlowLight;

	/** 最长存活时间（秒），超时自动销毁。 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.5"))
	float LifeSeconds;

private:
	/** 当前飞行速度向量（cm/s），未发射前为零向量。 */
	FVector Velocity;

	/** 命中后造成的伤害值。 */
	float Damage;

	/** 伤害来源（生成子弹的木桩），用弱引用避免阻碍其销毁。 */
	TWeakObjectPtr<AActor> DamageInstigator;

	/** 是否已经调用过 Launch；未发射前 Tick 直接返回。 */
	bool bLaunched;
};
