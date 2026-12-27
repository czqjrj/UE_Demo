// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "MyHealthComponent.generated.h"

/**
 * 生命值变化事件：参数为 (当前生命值, 最大生命值)。
 * 适合 UI 直接订阅：NewHealth / MaxHealth 可以当场算出百分比或文本。
 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyHealthChangedEvent, float, NewHealth, float, MaxHealth);

/** 死亡事件：参数为击杀者（可为空）。只在生命值第一次降到 0 时广播一次。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyDeathEvent, AActor*, Killer);

/**
 * 生命值组件：挂在任意 Actor 上即可获得“受伤 / 回血 / 死亡通知”能力。
 *
 * 设计要点：
 *  - 只负责数据与规则（扣血、夹取、死亡判定），不负责 UI、动画或销毁 Actor；
 *  - 数值变化通过 OnHealthChanged / OnDeath 广播，UI 和表现层订阅，避免轮询；
 *  - 默认 MaxHealth = 100，可在蓝图 Class Defaults 的 Health 分类或 C++ 里改。
 */
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class DEMO_API UMyHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// 构造函数：关闭 Tick，设置默认生命值
	UMyHealthComponent();

protected:
	// 关卡开始时把当前生命值初始化为最大值
	virtual void BeginPlay() override;

public:
	/** 最大生命值。可在蓝图里调整；BeginPlay 时会把 CurrentHealth 重置为该值。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
	float MaxHealth;

	/** 当前生命值（只读，修改请走 ApplyDamage / Heal）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health")
	float CurrentHealth;

	/** 生命值发生变化时广播（扣血、回血都会触发）。 */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMyHealthChangedEvent OnHealthChanged;

	/** 生命值降到 0 时广播一次。 */
	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMyDeathEvent OnDeath;

	/**
	 * 受到伤害：扣减 CurrentHealth 并广播事件。
	 * 伤害 <= 0 或已经死亡时忽略；数值会被夹在 [0, MaxHealth] 内。
	 * @param DamageAmount     伤害数值（正数）
	 * @param DamageInstigator 造成伤害的 Actor（可为空）
	 */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void ApplyDamage(float DamageAmount, AActor* DamageInstigator);

	/**
	 * 回血：增加 CurrentHealth 并广播事件。已死亡或 Amount <= 0 时忽略。
	 */
	UFUNCTION(BlueprintCallable, Category = "Health")
	void Heal(float Amount);

	/** 是否已死亡（CurrentHealth <= 0）。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const;

	/** 当前生命值百分比：0.0～1.0，可直接传给进度条。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const;
};
