// Fill out your copyright notice in the Description page of Project Settings.


#include "MyHealthComponent.h"

UMyHealthComponent::UMyHealthComponent()
{
	// 纯数据/事件组件，不需要每帧更新
	PrimaryComponentTick.bCanEverTick = false;

	MaxHealth = 100.0f;
	CurrentHealth = MaxHealth;
}

void UMyHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	// 蓝图的 Class Defaults 可能把 MaxHealth 改过，所以在这里再初始化当前值
	MaxHealth = FMath::Max(MaxHealth, 1.0f);
	CurrentHealth = MaxHealth;

	// 让在 BeginPlay 之后才订阅的 UI 也能主动调用 GetHealthPercent 取值；
	// 这里先广播一次，方便早于 UI 创建就订阅的监听者拿到初始状态。
	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

void UMyHealthComponent::ApplyDamage(float DamageAmount, AActor* DamageInstigator)
{
	// 非法伤害或已死亡：直接忽略
	if (DamageAmount <= 0.0f || IsDead())
	{
		return;
	}

	const float OldHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth - DamageAmount, 0.0f, MaxHealth);
	const float ActualDamage = OldHealth - CurrentHealth;

	if (ActualDamage <= 0.0f)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Health] %s took %.1f damage from %s -> %.1f/%.1f"),
		*GetNameSafe(GetOwner()), ActualDamage, *GetNameSafe(DamageInstigator), CurrentHealth, MaxHealth);

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);

	if (IsDead())
	{
		OnDeath.Broadcast(DamageInstigator);
	}
}

void UMyHealthComponent::Heal(float Amount)
{
	if (Amount <= 0.0f || IsDead())
	{
		return;
	}

	const float OldHealth = CurrentHealth;
	CurrentHealth = FMath::Clamp(CurrentHealth + Amount, 0.0f, MaxHealth);
	if (CurrentHealth == OldHealth)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[Health] %s healed %.1f -> %.1f/%.1f"),
		*GetNameSafe(GetOwner()), CurrentHealth - OldHealth, CurrentHealth, MaxHealth);

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}

bool UMyHealthComponent::IsDead() const
{
	return CurrentHealth <= 0.0f;
}

float UMyHealthComponent::GetHealthPercent() const
{
	return (MaxHealth > 0.0f) ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
}
