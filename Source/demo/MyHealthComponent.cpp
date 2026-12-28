// Fill out your copyright notice in the Description page of Project Settings.


#include "MyHealthComponent.h"

/**
 * 自定义健康组件的构造函数
 * 该组件用于管理游戏实体的生命值系统
 */
UMyHealthComponent::UMyHealthComponent()
{
	// 纯数据/事件组件，不需要每帧更新
    // 设置PrimaryComponentTick.bCanEverTick为false表示该组件不需要每帧 Tick
	PrimaryComponentTick.bCanEverTick = false;

    // 设置最大生命值
	MaxHealth = 100.0f;
    // 初始化当前生命值为最大生命值
	CurrentHealth = MaxHealth;
}

/**
 * 组件开始播放时调用的函数，用于初始化生命值并广播初始状态
 */
void UMyHealthComponent::BeginPlay()
{
    // 调用父类的 BeginPlay 函数，确保父类的初始化逻辑得以执行
	Super::BeginPlay();

	// 蓝图的 Class Defaults 可能把 MaxHealth 改过，所以在这里再初始化当前值
	MaxHealth = FMath::Max(MaxHealth, 1.0f);
	CurrentHealth = MaxHealth;

	// 让在 BeginPlay 之后才订阅的 UI 也能主动调用 GetHealthPercent 取值；
	// 这里先广播一次，方便早于 UI 创建就订阅的监听者拿到初始状态。
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

/**
 * 应用伤害到健康组件
 * @param DamageAmount 伤害值
 * @param DamageInstigator 造成伤害的执行者
 */
void UMyHealthComponent::ApplyDamage(float DamageAmount, AActor* DamageInstigator)
{
	// 非法伤害或已死亡：直接忽略
	if (DamageAmount <= 0.0f || IsDead())
	{
		return;
	}

	const float OldHealth = CurrentHealth;  // 保存受伤前的生命值
	// 计算新的生命值，确保在0到最大值之间
	CurrentHealth = FMath::Clamp(CurrentHealth - DamageAmount, 0.0f, MaxHealth);
	const float ActualDamage = OldHealth - CurrentHealth;  // 计算实际造成的伤害

	// 如果没有实际伤害，直接返回
	if (ActualDamage <= 0.0f)
	{
		return;
	}

	// 记录伤害日志
	UE_LOG(LogTemp, Log, TEXT("[Health] %s took %.1f damage from %s -> %.1f/%.1f"),
		*GetNameSafe(GetOwner()), ActualDamage, *GetNameSafe(DamageInstigator), CurrentHealth, MaxHealth);

	// 广播生命值变化事件
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);

	// 检查是否死亡
	if (IsDead())
	{
		// 广播死亡事件
		OnDeath.Broadcast(DamageInstigator);
	}
}

/**
 * 治疗方法，增加角色的生命值
 * @param Amount 治疗量，必须为正数
 */
void UMyHealthComponent::Heal(float Amount)
{
    // 检查治疗量是否有效（大于0）且角色是否存活
	if (Amount <= 0.0f || IsDead())
	{
		return;
	}

    // 保存治疗前的生命值
	const float OldHealth = CurrentHealth;
    // 计算新的生命值，确保不超过最大生命值且不低于0
	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.0f, MaxHealth);
    // 如果生命值没有变化，直接返回
	if (CurrentHealth == OldHealth)
	{
		return;
	}

    // 记录治疗日志，显示治疗量和当前生命值状态
	UE_LOG(LogTemp, Log, TEXT("[Health] %s healed %.1f -> %.1f/%.1f"),
		*GetNameSafe(GetOwner()), CurrentHealth - OldHealth, CurrentHealth, MaxHealth);

    // 广播生命值变化事件，通知其他系统生命值已更新
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

/**
 * 检查角色是否死亡
 * @return 如果当前生命值小于等于0，返回true表示死亡；否则返回false表示存活
 */
bool UMyHealthComponent::IsDead() const
{
	// 比较当前生命值是否小于等于0
	return CurrentHealth <= 0.0f;
}

/**
 * 获取当前健康值的百分比
 * @return 返回当前健康值占最大健康值的百分比，范围在0.0到1.0之间
 */
float UMyHealthComponent::GetHealthPercent() const
{
    // 使用三元运算符计算健康百分比
    // 如果最大健康值大于0，则返回当前健康值除以最大健康值的百分比，并限制在0.0到1.0之间
    // 如果最大健康值小于等于0，则直接返回0.0
	return (MaxHealth > 0.0f) ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
}
