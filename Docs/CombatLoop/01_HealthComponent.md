# 战斗循环教程 01：伤害接口与生命值组件

> 对应代码提交：`08d1a34 feat(combat): add damage interface and health component`  
> 引擎版本：Unreal Engine 4.27  
> 模块：`demo`（`demoEditor` 目标）  
> 相关文件：
> - `Source/demo/MyDamageable.h`
> - `Source/demo/MyHealthComponent.h`
> - `Source/demo/MyHealthComponent.cpp`
> - `Source/demo/MyBaseCharacter.h`
> - `Source/demo/MyBaseCharacter.cpp`

## 目录

- [1. 本节目标与整体结构](#1-本节目标与整体结构)
- [2. 为什么这样设计](#2-为什么这样设计)
- [3. `MyDamageable.h`：伤害接口逐段讲解](#3-mydamageableh伤害接口逐段讲解)
- [4. `MyHealthComponent.h`：组件接口与委托](#4-myhealthcomponenth组件接口与委托)
- [5. `MyHealthComponent.cpp`：逐段看运行逻辑](#5-myhealthcomponentcpp逐段看运行逻辑)
- [6. 接入 `AMyBaseCharacter`](#6-接入-amybasecharacter)
- [7. 编译与验证](#7-编译与验证)
- [8. 第 2 步如何接上这一节](#8-第-2-步如何接上这一节)
- [9. 常见坑清单](#9-常见坑清单)
- [10. 小练习](#10-小练习)

---

## 1. 本节目标与整体结构

在制作战斗循环之前，先解决最基本的问题：

1. 攻击命中目标后，**如何扣血**？
2. 生命值变化后，**如何通知 UI 或其他系统**？
3. 生命值归零后，**如何只触发一次死亡**？
4. 以后做敌人、可破坏物时，如何**复用同一套逻辑**？

本节最终形成的调用链：

```text
攻击者（玩家、AI、陷阱、投射物……）
   │  只依赖接口 IMyDamageable，不知道对方具体是什么类
   ▼
IMyDamageable::Execute_ApplyDamage(Target, Damage, Instigator)
   ▼
AMyBaseCharacter::ApplyDamage_Implementation(...)   ← 角色只做转发
   ▼
UMyHealthComponent                                 ← 负责数据与规则
   ├─ CurrentHealth 变化 → OnHealthChanged(NewHealth, MaxHealth)
   └─ 第一次降到 0       → OnDeath(Killer)
          │
          ▼
   UI / 死亡动画 / 音效 / 后续逻辑（订阅者）
```

引入两个概念：

| 概念 | 作用 | 本项目文件 |
|---|---|---|
| 接口 `IMyDamageable` | 约定“这个对象可以受伤” | `Source/demo/MyDamageable.h` |
| 组件 `UMyHealthComponent` | 存放生命值数据，负责扣血、回血、死亡规则，并广播事件 | `Source/demo/MyHealthComponent.h/.cpp` |
| 角色 `AMyBaseCharacter` | 实现接口，把伤害转发给组件 | `Source/demo/MyBaseCharacter.h/.cpp` |

---

## 2. 为什么这样设计

### 2.1 为什么用接口，而不是直接 `Cast<AMyBaseCharacter>`？

如果攻击代码这样写：

```cpp
if (AMyBaseCharacter* Player = Cast<AMyBaseCharacter>(HitActor))
{
    Player->TakeDamage(...);
}
```

那么攻击方就必须知道受击对象是 `AMyBaseCharacter`。以后出现敌人 `AMyEnemy`、木桶、可破坏墙壁时，攻击代码要写很多分支。

使用接口后，攻击方只判断对方是否实现了 `IMyDamageable`：

```cpp
if (TargetActor && TargetActor->Implements<UMyDamageable>())
{
    IMyDamageable::Execute_ApplyDamage(TargetActor, Damage, this);
}
```

无论目标是主角、敌人还是木桶，只要实现了 `IMyDamageable`，攻击代码都不需要修改。

### 2.2 为什么把生命值放进组件，而不是直接放在 Character 里？

组件的好处：

- **可复用**：敌人蓝图可以直接加同一个 `UMyHealthComponent`。
- **职责单一**：组件只负责数值规则，不涉及 UI、动画、销毁 Actor。
- **可组合**：以后可以给带护盾的单位再加一个 `UShieldComponent`。
- **测试方便**：本节直接对组件调用 `ApplyDamage` 和 `Heal` 完成了验证。

角色类负责“我是可受伤对象”并把调用转给组件；组件负责具体的生命值逻辑。

---

## 3. `MyDamageable.h`：伤害接口逐段讲解

完整代码：

```cpp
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
```

### 3.1 为什么有两个类：`UMyDamageable` 和 `IMyDamageable`？

Unreal 的接口必须成对出现：

- `UMyDamageable`：继承 `UInterface`，是一个 `UObject`，用于反射和类型系统。
- `IMyDamageable`：真正的 C++ 接口类，业务代码继承它，并实现接口函数。

命名惯例是 `U` 前缀给 `UInterface`，`I` 前缀给实际接口。

### 3.2 头文件顺序

```cpp
#include "MyDamageable.generated.h"
```

`.generated.h` 必须放在所有 `#include` 的最后。UHT（Unreal Header Tool）会在构建前扫描带有 `UCLASS`、`UINTERFACE`、`UFUNCTION` 等标记的头文件，生成反射和胶水代码；如果它前面还有普通头文件，编译会报错。

同理，`MyHealthComponent.h` 中的 `MyHealthComponent.generated.h` 也必须最后包含。

### 3.3 `UINTERFACE(MinimalAPI, BlueprintType)`

- `MinimalAPI`：由 UHT 按需导出反射相关符号，避免整个类完全导出。
- `BlueprintType`：允许把该接口作为蓝图变量或参数类型使用。
- 接口没有标记 `CannotImplementInterfaceInBlueprint`，所以后续敌人蓝图也可以在 `Class Settings → Interfaces` 里实现 `MyDamageable`。

### 3.4 `UFUNCTION(BlueprintCallable, BlueprintNativeEvent)`

这两个说明符各管一件事：

- `BlueprintCallable`：蓝图里可以调用这个函数。
- `BlueprintNativeEvent`：这是“C++ 提供默认实现、蓝图可以重写”的事件。

对应的实现规则：

| 位置 | 函数名 |
|---|---|
| 接口声明 | `ApplyDamage` |
| C++ 类重写 | `ApplyDamage_Implementation` |
| 蓝图中重写 | 事件节点 `ApplyDamage` |

因此 `AMyBaseCharacter` 中写的是：

```cpp
virtual void ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator) override;
```

而不是直接重写 `ApplyDamage`。

### 3.5 坑一：`GENERATED_IINTERFACE_BODY()`

最开始 `IMyDamageable` 里写的是：

```cpp
GENERATED_BODY()
```

编译时出现：

```text
error C2039: "ApplyDamage_Implementation": 不是 "IMyDamageable" 的成员
```

原因是：在 UE 4.27 中，含有 `BlueprintNativeEvent` 的接口，如果 `IMyDamageable` 用 `GENERATED_BODY()`，UHT 生成的 thunk 仍然会调用 `P_THIS->ApplyDamage_Implementation(...)`，但不会在接口类里声明这个虚函数。

把接口类 `IMyDamageable` 改成：

```cpp
GENERATED_IINTERFACE_BODY()
```

之后，UHT 生成的代码才会包含：

```cpp
virtual void ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator) {};
```

`UINTERFACE` 类 `UMyDamageable` 保持 `GENERATED_BODY()` 即可。

> 记忆方式：**普通 UObject 类用 `GENERATED_BODY()`；带 `BlueprintNativeEvent` 函数的接口，实际接口类 `IMyXxx` 用 `GENERATED_IINTERFACE_BODY()`。**

### 3.6 坑二：必须通过 `Execute_` 调用接口事件

接口生成代码中，`IMyDamageable::ApplyDamage` 的函数体是：

```cpp
check(0 && "Do not directly call Event functions in Interfaces. Call Execute_ApplyDamage instead.");
```

也就是说，以下写法是错误的：

```cpp
// 错误：运行时会触发 check
Damageable->ApplyDamage(10.f, this);
```

正确的调用方式是：

```cpp
IMyDamageable::Execute_ApplyDamage(TargetActor, 10.f, this);
```

UHT 生成的 `Execute_ApplyDamage` 会处理“目标类是在 C++ 中实现还是在蓝图中实现”的情况。

未来攻击命中检测的代码可以写成：

```cpp
void AMyProjectile::OnHit(AActor* OtherActor)
{
    if (OtherActor && OtherActor != GetOwner() && OtherActor->Implements<UMyDamageable>())
    {
        IMyDamageable::Execute_ApplyDamage(OtherActor, Damage, GetOwner());
    }
}
```

同时注意：攻击方应通过 `Execute_ApplyDamage` 调用；如果直接调用 `_Implementation`，会绕过蓝图对接口事件的重写。

---

## 4. `MyHealthComponent.h`：组件接口与委托

### 4.1 两个动态委托

```cpp
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyHealthChangedEvent, float, NewHealth, float, MaxHealth);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyDeathEvent, AActor*, Killer);
```

拆开理解：

- `DECLARE_DYNAMIC_MULTICAST_DELEGATE_*`：声明一个动态多播委托。
  - `DYNAMIC`：可以被蓝图使用，可以用 `AddDynamic`，也可以在蓝图里 `Bind Event`。
  - `MULTICAST`：可以有多个监听者，广播时全部调用，函数没有返回值。
  - `TwoParams` / `OneParam`：参数个数；参数类型和名字写在后面。
- `FMyHealthChangedEvent`：事件类型名，`F` 前缀。
- `NewHealth`、`MaxHealth`：参数名会影响蓝图节点上的显示名称。

为什么生命值变化事件传 `(NewHealth, MaxHealth)` 而不是只传百分比？

- 进度条用 `NewHealth / MaxHealth` 或 `GetHealthPercent()`。
- 文本 UI 可能显示 `70 / 100`。
- 以后做血条拖尾、低血量闪烁，也可能需要原始数值。

一次广播把两项都给出，订阅者不需要再回头查询组件。

### 4.2 组件声明与成员

```cpp
UCLASS(ClassGroup = (Custom), meta = (BlueprintSpawnableComponent))
class DEMO_API UMyHealthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UMyHealthComponent();

protected:
	virtual void BeginPlay() override;

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Health")
	float MaxHealth;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Health")
	float CurrentHealth;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMyHealthChangedEvent OnHealthChanged;

	UPROPERTY(BlueprintAssignable, Category = "Health")
	FMyDeathEvent OnDeath;

	UFUNCTION(BlueprintCallable, Category = "Health")
	void ApplyDamage(float DamageAmount, AActor* DamageInstigator);

	UFUNCTION(BlueprintCallable, Category = "Health")
	void Heal(float Amount);

	UFUNCTION(BlueprintPure, Category = "Health")
	bool IsDead() const;

	UFUNCTION(BlueprintPure, Category = "Health")
	float GetHealthPercent() const;
};
```

- 继承 `UActorComponent`，而不是 `USceneComponent`：它没有位置、旋转、缩放，只是挂在 Actor 上的数据与逻辑。
- `BlueprintSpawnableComponent`：允许在蓝图里手动添加该组件。不过本项目是在 C++ 构造函数里创建，所以 `BP_MyBaseCharacter` 会自动继承它。
- `MaxHealth`：`EditAnywhere`，可以在蓝图 Class Defaults 或实例的 Details 中修改。
- `CurrentHealth`：`VisibleAnywhere`，只能看不能直接改，防止有人在蓝图里直接把它改成 999 或 -50，破坏规则；修改必须走 `ApplyDamage()` 和 `Heal()`。
- `UPROPERTY` 不只是给编辑器看，也保证成员被反射系统识别，并且能用于蓝图读写。
- `OnHealthChanged` / `OnDeath`：`BlueprintAssignable` 把委托暴露到蓝图中，可以在 Event Graph 里用 `Bind Event` 绑定；C++ 里用 `AddDynamic` / `RemoveDynamic` 绑定和解绑。

### 4.3 对外函数

| 函数 | 标记 | 作用 |
|---|---|---|
| `ApplyDamage` | `BlueprintCallable` | 扣血，广播变化和死亡 |
| `Heal` | `BlueprintCallable` | 回血，广播变化 |
| `IsDead` | `BlueprintPure` | 查询是否死亡 |
| `GetHealthPercent` | `BlueprintPure` | 查询 0～1 百分比 |

`BlueprintPure` 表示无副作用，蓝图中表现为没有执行引脚的纯函数节点，并且函数本身是 `const`。

---

## 5. `MyHealthComponent.cpp`：逐段看运行逻辑

### 5.1 构造函数

```cpp
UMyHealthComponent::UMyHealthComponent()
{
	// 纯数据/事件组件，不需要每帧更新
	PrimaryComponentTick.bCanEverTick = false;

	MaxHealth = 100.0f;
	CurrentHealth = MaxHealth;
}
```

- 关闭 Tick：生命值只在受到伤害或治疗时变化，不需要每帧更新。
- 默认 100 血。

这里在构造函数里设置 `CurrentHealth = MaxHealth` 只是给对象一个合理的初始值，**真正初始化放在 BeginPlay**。

### 5.2 为什么必须在 `BeginPlay` 重新初始化？

```cpp
void UMyHealthComponent::BeginPlay()
{
	Super::BeginPlay();

	// 蓝图的 Class Defaults 可能把 MaxHealth 改过，所以在这里再初始化当前值
	MaxHealth = FMath::Max(MaxHealth, 1.0f);
	CurrentHealth = MaxHealth;

	OnHealthChanged.Broadcast(CurrentHealth, MaxHealth);
}
```

假设在蓝图 `BP_MyBaseCharacter` 的 Class Defaults 中把 `MaxHealth` 从 100 改成了 200：

- 原生构造函数先执行，先把 `MaxHealth` 设为 100，再令 `CurrentHealth = 100`。
- 随后蓝图类默认值覆盖 `MaxHealth = 200`。
- 如果此时不重新初始化，`CurrentHealth` 仍然是 100，就会出现“满血 200 却只有 100”的不一致。

因此在 `BeginPlay` 中：

1. 将 `MaxHealth` 下限保护为 1，防止 0 或负数导致百分比计算出问题。
2. 令 `CurrentHealth = MaxHealth`，保证运行时从满血开始。
3. 广播一次初始状态。

关于这次广播：

- 如果监听者在组件 `BeginPlay` 之前已经绑定，可以收到初始值。
- 但很多监听者是在之后才创建的（例如第 2 步中 PlayerController 创建 UI 后再绑定），它们收不到这次广播。

所以规则是：**事件只负责通知“之后的变化”，任何订阅者在完成绑定后，都应该主动读取一次当前状态。** 第 2 步中 PlayerController 绑定完事件后也会调用一次 `SetHealthPercent()` 做初始同步。

### 5.3 `ApplyDamage`：扣血流程

```cpp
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
```

逐步看：

1. **前置检查**
   - `DamageAmount <= 0`：0 或负数伤害直接忽略，避免“负数伤害变成回血”。
   - `IsDead()`：已经死亡后再次受到伤害直接忽略，保证死亡事件不会重复广播。

2. **记录旧生命值**
   - `OldHealth` 用于计算实际扣除了多少血。

3. **写回并夹取**
   - 使用 `FMath::Clamp` 将结果限制在 `[0, MaxHealth]`。
   - 例如 80 血受到 100 伤害，结果被限制为 0，而不是 -20。

4. **计算实际伤害**
   - `ActualDamage = OldHealth - CurrentHealth`。
   - 例如 80 血受到 100 伤害，`ActualDamage` 是 80。
   - 这个值以后可以用于吸血、伤害统计、日志。

5. **写日志**
   - 用 `GetNameSafe()` 避免空指针。

6. **先广播 `OnHealthChanged`**
   - UI 先收到 `0 / 100`，把血条更新到零。

7. **再判断并广播 `OnDeath`**
   - 先让 UI 归零，再触发死亡表现（播放死亡动画、销毁 Actor、结算分数等）。
   - 如果在 `OnDeath` 里直接销毁 Actor，前面已经广播的变化事件不会受到影响。

`OnDeath` 只会广播一次，因为下一次调用 `ApplyDamage` 时会在第一行的 `IsDead()` 直接返回。

### 5.4 `Heal`：回血流程

```cpp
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
```

设计决定：

- 已死亡时 `Heal` 不生效。复活是另一套语义，以后如果需要，应增加独立的 `Revive()` 或 `ResetHealth()`，不要用 `Heal` 隐式复活。
- 满血时再治疗，数值没有变化，不广播事件，避免 UI 收到无效刷新。
- 回血超过上限时限制到 `MaxHealth`。

### 5.5 两个查询函数

```cpp
bool UMyHealthComponent::IsDead() const
{
	return CurrentHealth <= 0.0f;
}

float UMyHealthComponent::GetHealthPercent() const
{
	return (MaxHealth > 0.0f) ? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f) : 0.0f;
}
```

`GetHealthPercent()` 返回 0～1，可以直接传给 `UMyUIBase::SetHealthPercent()`。

---

## 6. 接入 `AMyBaseCharacter`

### 6.1 头文件

```cpp
#include "GameFramework/Character.h"
#include "MyDamageable.h"
#include "MyBaseCharacter.generated.h"

class USpringArmComponent;
class UAnimSequenceBase;
class UMyHealthComponent;

UCLASS()
class DEMO_API AMyBaseCharacter : public ACharacter, public IMyDamageable
{
	GENERATED_BODY()
```

要点：

- 多重继承里，Unreal 类放在第一个，接口放后面。
- `UMyHealthComponent` 在头文件里只用前置声明，减少头文件依赖；实现需要的函数时在 `.cpp` 中包含 `MyHealthComponent.h`。

角色类里新增：

```cpp
public:
	virtual void ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator) override;

	UFUNCTION(BlueprintPure, Category = "Health")
	UMyHealthComponent* GetHealthComponent() const { return HealthComponent; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UMyHealthComponent* HealthComponent;
```

- `GetHealthComponent()` 返回 `UMyHealthComponent*`，蓝图里也能调用，绑定事件时会用到。
- `HealthComponent` 的 `UPROPERTY` 有三个作用：防止被 GC、显示在细节面板、在蓝图里只读可见。
- 放在 `protected` 而不是 `private`，以便蓝图只读访问和后续子类扩展。

### 6.2 构造函数创建组件

```cpp
AMyBaseCharacter::AMyBaseCharacter()
{
	PrimaryActorTick.bCanEverTick = false;

	// 生命值组件：挂在角色身上，默认 100 血；蓝图 BP_MyBaseCharacter 自动继承该组件
	HealthComponent = CreateDefaultSubobject<UMyHealthComponent>(TEXT("HealthComponent"));

	// ... 其他初始化
}
```

`CreateDefaultSubobject` 会把组件作为原生默认子对象创建。好处是：

- `BP_MyBaseCharacter` 自动继承，不需要在蓝图里手动再加一次。
- 原生代码一定拿得到这个组件。
- 实际验证时，蓝图 CDO 上可以看到：

```text
/Game/Character/BP_MyBaseCharacter.Default__BP_MyBaseCharacter_C:HealthComponent
Class 'MyHealthComponent'
```

### 6.3 实现接口函数

```cpp
void AMyBaseCharacter::ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator)
{
	if (HealthComponent)
	{
		HealthComponent->ApplyDamage(DamageAmount, DamageInstigator);
	}
}
```

这里：

- 角色只负责实现接口约定。
- 真正的规则在组件里。
- `HealthComponent->ApplyDamage(...)` 是普通的 `BlueprintCallable` 成员函数调用，不是接口事件，所以可以直接调用。
- 判空只是防御性写法，组件在构造函数中已经保证存在。

区分两个同名调用很重要：

| 调用 | 场景 | 方式 |
|---|---|---|
| 接口事件 | 外部攻击者调用可受伤对象 | `IMyDamageable::Execute_ApplyDamage(Target, ...)` |
| 组件方法 | 角色转发给生命值组件 | `HealthComponent->ApplyDamage(...)` |

---

## 7. 编译与验证

### 7.1 编译命令

```powershell
& 'F:\Program Files\Epic Games\UE_4.27\Engine\Build\BatchFiles\Build.bat' demoEditor Win64 Development -Project='E:\UE_PROJECTS\demo\demo.uproject' -WaitMutex -FromMsBuild
```

最终结果：UHT 生成成功，`MyDamageable.gen.cpp`、`MyBaseCharacter.gen.cpp`、`MyBaseCharacter.cpp` 以及 DLL 链接全部通过。

### 7.2 蓝图编译

使用 `CompileAllBlueprints` 命令验证：

- `BP_MyBaseCharacter` 编译成功
- `bp_ui` 编译成功
- `bp_player_anim` 编译成功

日志里会看到一条引擎自带教程资产 `IWBE_Blutility` 的错误，与本项目无关，基线阶段就存在。

### 7.3 运行时逻辑验证

Python 命令加载 `/Game/NewMap`，找到关卡中的 `BP_MyBaseCharacter_C` 实例，取得其 `HealthComponent`，依次调用方法：

| 操作 | 预期 | 实际结果 |
|---|---|---|
| 初始生命值 | 100 | `100.0` |
| `ApplyDamage(30)` | 100 → 70 | `70.0` |
| `Heal(10)` | 70 → 80 | `80.0` |
| `ApplyDamage(100)` | 80 → 0（夹取） | `0.0` |
| `IsDead()` | True | `True` |
| 死亡后 `Heal(50)` | 忽略，保持 0 | `0.0` |
| 死亡后 `ApplyDamage(10)` | 忽略，保持 0 | `0.0` |

日志输出：

```text
[Health] MyMyBaseCharacter_2 took 30.0 damage from MyMyBaseCharacter_2 -> 70.0/100.0
[Health] MyMyBaseCharacter_2 healed 10.0 -> 80.0/100.0
[Health] MyMyBaseCharacter_2 took 80.0 damage from MyMyBaseCharacter_2 -> 0.0/100.0
```

注意第三次日志中实际伤害是 `80.0`：角色当时只有 80 血，100 点伤害被限制到 0，这也验证了 `ActualDamage` 的计算正确。

验证时还遇到一个现象：Python 中对蓝图的 CDO 执行 `hasattr(cdo, 'apply_damage')` 返回 `False`。这表示 Python 绑定不会把接口事件直接镜像成对象上的同名属性，并不表示接口没有生效。接口调用应按 Unreal 的接口消息机制处理；生命值组件的 `apply_damage` 是普通 UFUNCTION，可以在 Python 中直接调用，所以用它完成了运行时验证。

---

## 8. 第 2 步如何接上这一节

下一步需要让 `AMyPlayerController` 订阅生命值事件：

```cpp
// 伪代码示意
UMyHealthComponent* HealthComp = Char->GetHealthComponent();

HealthComp->OnHealthChanged.AddDynamic(this, &AMyPlayerController::HandleHealthChanged);
HealthComp->OnDeath.AddDynamic(this, &AMyPlayerController::HandleDeath);

// 绑定后立刻同步一次初始值，不能只等事件
UIWidget->SetHealthPercent(HealthComp->GetHealthPercent());
```

对应的处理函数必须带 `UFUNCTION()`，并且参数要和委托完全一致：

```cpp
UFUNCTION()
void HandleHealthChanged(float NewHealth, float MaxHealth);

UFUNCTION()
void HandleDeath(AActor* Killer);
```

届时 `AMyPlayerController` 需要处理：

- **在 `OnPossess` 时绑定**新角色的事件。
- **解绑旧角色的事件**：使用 `RemoveDynamic`，避免旧 Pawn 的事件还调用到 Controller 或 UI。
- **绑定后立即同步初始值**，不能只依赖事件，因为 UI 通常是在组件 `BeginPlay` 广播之后才创建的。
- 事件触发后把 `NewHealth / MaxHealth` 或 `GetHealthPercent()` 推给 `bp_ui` 的 `SetHealthPercent()`。

之后再做攻击命中检测时，命中代码只需要：

```cpp
IMyDamageable::Execute_ApplyDamage(HitActor, Damage, Attacker);
```

健康值组件和接口这一层就不需要再改动了。

---

## 9. 常见坑清单

1. **`.generated.h` 必须是头文件最后一个 `#include`。**
2. **UE 4.27 中含 `BlueprintNativeEvent` 的接口，`IMyXxx` 要使用 `GENERATED_IINTERFACE_BODY()`。**
3. **不要直接调用接口事件 `IMyDamageable::ApplyDamage`，要使用 `Execute_ApplyDamage`；也不要从攻击方直接调用 `_Implementation`，否则会绕过蓝图实现。**
4. **`CurrentHealth = MaxHealth` 不能只写在构造函数里**，因为蓝图 Class Defaults 会在之后覆盖 `MaxHealth`，所以要在 `BeginPlay` 里同步。
5. **事件只通知变化，不负责完整的初始值同步**：订阅者绑定后必须主动读取一次当前值。
6. **组件不要越界**：不要在里面操作 UI、播放动画、销毁 Actor；这些交给订阅者处理。
7. **死亡只广播一次**：入口处的 `IsDead()` 守卫保证了这一点。
8. **先广播生命值变化，再广播死亡**，保证 UI 先归零，再执行死亡表现。
9. **`AddDynamic` 绑定的函数必须是 `UFUNCTION()`**，参数签名必须一致；换绑或销毁前记得 `RemoveDynamic`。
10. **动态多播委托适合低频事件**：生命值变化频率低，适合事件驱动，不要放在 Tick 里每帧广播。

---

## 10. 小练习

1. 在 `BP_MyBaseCharacter` 的 Class Defaults 里把 `MaxHealth` 临时改成 250，观察实际生命值是否从 `250 / 250` 开始。想清楚为什么必须依赖 `BeginPlay` 的初始化才能实现。
2. 思考：如果以后要加一个 `Revive()` 复活接口，应该怎样处理“复活后还能再次正常触发 `OnDeath`”？提示：需要重置 `CurrentHealth`，并考虑是否需要单独的“复活事件”。
3. 思考：如果敌人想要另一种受伤规则，例如先扣护盾再扣血，是修改 `UMyHealthComponent`，还是给敌人组合一个护盾组件？为什么？
4. 自己写一段代码：找到一个实现了 `IMyDamageable` 的 Actor，并调用接口造成 25 点伤害，体会 `Execute_ApplyDamage` 的写法。
