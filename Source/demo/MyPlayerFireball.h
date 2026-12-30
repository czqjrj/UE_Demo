// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "MyPlayerFireball.generated.h"

class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UProjectileMovementComponent;

/**
 * 玩家发射的火球：按 F（或鼠标右键）从角色身前飞出，命中可受伤目标后结算伤害。
 *
 * 组件（4 个）：
 *  - CollisionSphere：根组件，负责扫掠碰撞；只 Block Pawn 与 WorldStatic；
 *  - MeshComponent：先用引擎自带球体 + 橙色动态材质做占位外观（沿 +X 拉长），不参与碰撞；
 *  - PointLight：橙色点光源，让火球在场景里看起来会发光（不投影，省性能）；
 *  - ProjectileMovement：UProjectileMovementComponent，负责匀速直线飞行与扫掠停止。
 *
 * 命中规则和木桩子弹一样：只认 IMyDamageable 接口，不关心对方是木桩还是别的目标；
 * 伤害发起者传玩家，所以木桩的友军保护不会拦它，击杀也会正确记在玩家头上。
 */
UCLASS()
class DEMO_API AMyPlayerFireball : public AActor
{
	GENERATED_BODY()

public:
	AMyPlayerFireball();

	/**
	 * 发射：设置速度、伤害和伤害来源，并做两样保险（忽略发射者 + 4 秒寿命）。
	 * 由 AMyBaseCharacter::CastFireball 在 SpawnActor 之后立刻调用一次。
	 * @param Direction    飞行方向（不用归一化）
	 * @param InSpeed      飞行速度（cm/s）
	 * @param InDamage     命中造成的伤害
	 * @param InInstigator 谁放的火球（玩家角色）
	 */
	void Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator);

protected:
	virtual void BeginPlay() override;

	/** 投射物停止时由 ProjectileMovement 的 OnProjectileStop 回调：扣血（若可受伤）并销毁。 */
	UFUNCTION()
	void OnProjectileStop(const FHitResult& ImpactResult);

	/** 碰撞球（根组件），半径 22cm，负责扫掠命中。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	USphereComponent* CollisionSphere;

	/** 占位外观：引擎基础球体，不参与碰撞。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	UStaticMeshComponent* MeshComponent;

	/** 火球发光：橙色点光源，不参与碰撞。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	UPointLightComponent* PointLight;

	/** 投射物移动组件：负责飞行位移、扫掠碰撞、朝向跟随速度方向。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fireball")
	UProjectileMovementComponent* ProjectileMovement;

private:
	/** 命中造成的伤害。 */
	float Damage;

	/** 伤害来源（玩家角色）。弱引用：火球不该阻止玩家被销毁。 */
	TWeakObjectPtr<AActor> DamageInstigator;
};
