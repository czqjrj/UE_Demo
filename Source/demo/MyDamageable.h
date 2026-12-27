// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "MyDamageable.generated.h"

// UINTERFACE 本身不是游戏逻辑，只用于让 UHT 生成反射信息
UINTERFACE(MinimalAPI, BlueprintType)
class UMyDamageable : public UInterface
{
	GENERATED_BODY()
};

/**
 * “可受伤”接口：任何想被攻击命中的对象（玩家角色、敌人、可破坏物）实现它，
 * 攻击方只依赖本接口，不需要知道对方具体是哪个类。
 *
 * C++ 实现方式：继承 public IMyDamageable，并重写 ApplyDamage_Implementation(...)。
 * 蓝图实现方式：在 Class Settings → Interfaces 里添加 MyDamageable，实现 ApplyDamage 事件。
 */
class DEMO_API IMyDamageable
{
	// 注意：UE4.27 中含 BlueprintNativeEvent 的接口必须用 GENERATED_IINTERFACE_BODY()，
	// 否则生成代码不会声明 ApplyDamage_Implementation 虚函数，派生类无法 override。
	GENERATED_IINTERFACE_BODY()

public:
	/**
	 * 受到伤害。
	 * @param DamageAmount     伤害数值（正数）
	 * @param DamageInstigator 造成伤害的 Actor（可为空，例如环境伤害）
	 */
	UFUNCTION(BlueprintCallable, BlueprintNativeEvent, Category = "Combat")
	void ApplyDamage(float DamageAmount, AActor* DamageInstigator);
};
