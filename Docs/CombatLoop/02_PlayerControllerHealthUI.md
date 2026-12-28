# 战斗循环教程 02：PlayerController 订阅生命值、驱动 UI 与死亡处理

> 承接教程：[01_HealthComponent.md](01_HealthComponent.md)
> 引擎版本：Unreal Engine 4.27
> 模块：`demo`（`demoEditor` 目标）
> 相关文件：
> - `Source/demo/MyPlayerController.h`
> - `Source/demo/MyPlayerController.cpp`
> - `Source/demo/MyHealthComponent.h`
> - `Source/demo/MyHealthComponent.cpp`
> - `Source/demo/MyBaseCharacter.h`
> - `Source/demo/MyUIBase.h`

## 目录

- [1. 本节目标与整体结构](#1-本节目标与整体结构)
- [2. 为什么要由 PlayerController 来做这些事](#2-为什么要由-playercontroller-来做这些事)
- [3. 在 PlayerController 里拿到角色：`GetMyBaseCharacter`](#3-在-playercontroller-里拿到角色getmybasecharacter)
- [4. 订阅生命值事件：签名、`UFUNCTION` 与绑定位置](#4-订阅生命值事件签名ufunction-与绑定位置)
- [5. `OnHealthChanged`：把血量推给 UI](#5-onhealthchanged把血量推给-ui)
- [6. `OnDeath(AActor* Killer)`：死亡只处理一次](#6-ondeathaaactor-killer死亡只处理一次)
- [7. 完整流程串讲](#7-完整流程串讲)
- [8. 完整代码（关键部分）](#8-完整代码关键部分)
- [9. 编译与验证](#9-编译与验证)
- [10. 常见坑清单（本节真实踩过的坑）](#10-常见坑清单本节真实踩过的坑)
- [11. 小练习](#11-小练习)
- [12. 下一步](#12-下一步)

---

## 1. 本节目标与整体结构

教程 01 完成了“能受伤、能扣血、能广播事件”的生命值组件，但那时还没有任何对象去**订阅**这些事件。本节把生命值组件接到玩家控制器和 UI 上：

1. `AMyPlayerController` 如何拿到当前被控制的 `AMyBaseCharacter`？
2. 如何订阅 `UMyHealthComponent::OnHealthChanged`，把血量实时显示到 `bp_ui` 的血条上？
3. 血量归零后如何只执行一次死亡处理（这里实现为退出游戏）？
4. 切换 Pawn / 死亡 / 重进关卡时，事件绑定如何正确建立与解除，避免重复回调或悬空回调？

本节完成后的调用链：

```text
玩家受到伤害（例如 IMyDamageable::Execute_ApplyDamage(...)）
   ▼
UMyHealthComponent::ApplyDamage(...)
   ├─ CurrentHealth 变化 → OnHealthChanged(NewHealth, MaxHealth)
   │        ▼
   │   AMyPlayerController::OnHealthChanged(...)   （OnPossess 时绑定）
   │        ▼
   │   UI->SetHealthPercent(NewHealth / MaxHealth)  → bp_ui 的 m_pbar 血条更新
   │
   └─ 第一次降到 0 → OnDeath(Killer)
            ▼
        AMyPlayerController::OnDeath(AActor* Killer)（OnPossess 时绑定）
            ▼
        UE_LOG 记录击杀者 + QuitGame 退出游戏
```

控制器与角色、UI 的关系：

| 对象 | 生命周期 | 本节职责 |
|---|---|---|
| `AMyPlayerController` | 整个玩家会话内长期存在（比 Pawn 活得久） | 持有 UI、在附身时订阅生命值事件、把数值推给 UI、处理死亡 |
| `AMyBaseCharacter` | 当前被控制的角色（可能死亡/重生/被替换） | 拥有 `UMyHealthComponent`，通过 `GetHealthComponent()` 暴露给外部 |
| `UMyHealthComponent` | 属于某个角色，随角色销毁 | 只负责血量数据与规则，通过委托通知变化 |
| `UMyUIBase`（`bp_ui`） | 由控制器在 `BeginPlay` 创建 | 只负责显示：`SetHealthPercent(float P)` 设置血条百分比 |

> 说明：教程 01 第 8 节的伪代码里回调叫 `HandleHealthChanged` / `HandleDeath`，本节最终实现命名为 `OnHealthChanged` / `OnDeath`，两者含义相同，以本节代码为准。

---

## 2. 为什么要由 PlayerController 来做这些事

一个很自然的想法是：让 `AMyBaseCharacter` 自己订阅自己的 `HealthComponent`，然后直接改 UI。项目没有这样做的原因：

1. **控制器比角色活得久**：角色死亡、重生、被替换时，`PlayerController` 仍存在。UI 和事件订阅放在控制器上，不需要随角色销毁重建。
2. **UI 是按“玩家”而不是按“角色”存在的**：`CreateWidget` 需要 `OwningPlayer`，控制器天然代表一个玩家；多人游戏里每个客户端各有自己的控制器与 UI。
3. **输入模式、退出游戏等会话级操作属于控制器**：`QuitGame`、`SetInputMode` 这类调用放在控制器上语义正确。
4. **角色保持“纯粹”**：`AMyBaseCharacter` 只管移动、攻击、生命值；它不知道 UI 长什么样，也不负责退出游戏。这样敌人也能直接复用 `UMyHealthComponent`。

所以分工是：

- `UMyHealthComponent`：**数据 + 规则 + 事件**
- `AMyPlayerController`：**订阅事件 + 把数据推给 UI + 死亡后的会话处理**
- `UMyUIBase`：**只显示，不保存业务状态**

---

## 3. 在 PlayerController 里拿到角色：`GetMyBaseCharacter`

### 3.1 正确写法：`Cast<AMyBaseCharacter>(GetPawn())`

控制器当前附身的 Pawn 通过 `APlayerController::GetPawn()`（继承自 `AController`）获取。它返回 `APawn*`，在本项目里通常就是 Blueprint `BP_MyBaseCharacter` 的实例，而 `BP_MyBaseCharacter` 的父类是 C++ 类 `AMyBaseCharacter`。

在 `MyPlayerController.h` 中前置声明并声明一个辅助函数：

```cpp
// 前置声明（实现文件里再包含对应头文件）
class UMyUIBase;
class AMyBaseCharacter;
```

```cpp
public:
	/** 获取当前被本控制器附身的玩家角色；尚未附身或 Pawn 不是 AMyBaseCharacter 时返回 nullptr。 */
	AMyBaseCharacter* GetMyBaseCharacter() const;
```

在 `MyPlayerController.cpp`（已 `#include "MyBaseCharacter.h"`）中实现：

```cpp
AMyBaseCharacter* AMyPlayerController::GetMyBaseCharacter() const
{
	// GetPawn() 返回当前被附身的 Pawn（蓝图里是 BP_MyBaseCharacter）；
	// 用 Cast 做类型安全检查，失败返回 nullptr，不要用 C 风格强转。
	return Cast<AMyBaseCharacter>(GetPawn());
}
```

要点：

- **类名带 `A` 前缀**：`AMyBaseCharacter` 是 C++ 类名，`MyBaseCharacter` 只是资产/蓝图里的名字。
- **用 `Cast<T>` 而不是 C 风格强转**：如果当前 Pawn 不是 `AMyBaseCharacter`（比如观战、载具、被 AI 控制的其它 Pawn），`Cast` 会安全返回 `nullptr`，C 风格强转则会得到错误指针并在访问成员时崩溃。
- **必须判空**：调用处一律写成 `if (AMyBaseCharacter* MyChar = GetMyBaseCharacter()) { ... }`。

### 3.2 为什么不能在构造函数里调用

控制器对象的构造发生在 CDO（Class Default Object）创建、关卡加载等阶段；此时控制器还没有附身任何 Pawn，**`GetPawn()` 永远是 `nullptr`**。同样，`PlayerCameraManager` 也是在 `PostInitializeComponents` 之后才创建的，构造函数里也不能用。

一个常见的错误写法是：

```cpp
AMyPlayerController::AMyPlayerController()
{
	// ❌ 错误：构造函数里 GetPawn() 是 nullptr，这段代码永远不会生效
	AMyBaseCharacter* Char = Cast<AMyBaseCharacter>(GetPawn());
	if (Char) { /* ... 绑定事件 ... */ }
}
```

正确的位置是运行时、附身之后：`OnPossess(APawn* InPawn)`（推荐，作为绑定入口）、`BeginPlay()`、输入回调、定时器等。

### 3.3 `OnPossess` 与 `BeginPlay` 的顺序

对本地玩家来说，常见顺序是先 `OnPossess`，再 `BeginPlay`；但引擎并不保证所有流程（如无缝切换、运行时生成控制器、不同网络模式）都严格如此。所以本节的做法是：

- **事件绑定**放在 `OnPossess`（每次附身/换角色都会调用，是唯一可靠的绑定时机）。
- **UI 创建**仍在 `BeginPlay`。
- **初始血量同步**两处都做：`OnPossess` 里绑定后主动同步一次（`OnHealthChanged` 内已对 `UI` 判空），`BeginPlay` 创建 UI 后再从角色读取当前血量设置一次。

这样无论两者谁先谁后，血条最终都能显示正确的初始值。

### 3.4 其它获取角色的方式（了解即可）

```cpp
// 1. 通过 GameplayStatics 获取 0 号玩家的 Pawn（控制器里一般不需要这样绕）
APawn* Pawn = UGameplayStatics::GetPlayerPawn(GetWorld(), 0);
AMyBaseCharacter* Char = Cast<AMyBaseCharacter>(Pawn);

// 2. 反方向：在角色里拿控制器
AMyPlayerController* PC = Cast<AMyPlayerController>(GetController());
```

控制器自己拿角色，首选 `GetMyBaseCharacter()`（内部就是 `Cast<AMyBaseCharacter>(GetPawn())`）。不要用遍历 Actor 的方式找角色。

---

## 4. 订阅生命值事件：签名、`UFUNCTION` 与绑定位置

### 4.1 回顾两个委托

`MyHealthComponent.h` 中定义了两个动态多播委托：

```cpp
/** 生命值变化事件：参数为 (当前生命值, 最大生命值) */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FMyHealthChangedEvent, float, NewHealth, float, MaxHealth);

/** 死亡事件：参数为击杀者（可为空）。只在生命值第一次降到 0 时广播一次。 */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FMyDeathEvent, AActor*, Killer);
```

对应的成员：

```cpp
UPROPERTY(BlueprintAssignable, Category = "Health")
FMyHealthChangedEvent OnHealthChanged;

UPROPERTY(BlueprintAssignable, Category = "Health")
FMyDeathEvent OnDeath;
```

### 4.2 回调签名必须与委托完全一致

绑定到动态多播委托的函数，**参数个数、顺序、类型必须与委托声明一字不差**（只有 `const`/引用这类修饰不能随意加）：

| 委托 | 正确回调签名 |
|---|---|
| `FMyHealthChangedEvent` | `void OnHealthChanged(float NewHealth, float MaxHealth);` |
| `FMyDeathEvent` | `void OnDeath(AActor* Killer);` |

本节中实际遇到并修正过的错误签名：

```cpp
// ❌ 错误 1：三个参数，且带了“角色”和“血量变化量”，与两参数的委托不匹配
void OnHealthChanged(AMyBaseCharacter* character, float health, float healthDelta);

// ❌ 错误 2：少了 return 类型（编译器同样报错）
AMyPlayerController::OnHealthChanged(float NewHealth, float MaxHealth) { ... }

// ❌ 错误 3：OnDeath 委托带一个 AActor* Killer 参数，不能写成无参
void OnDeath();

// ❌ 错误 4：OnDeath 不是“血量变化事件”，不能像 OnHealthChanged 一样手动传血量调用
OnDeath(Health->CurrentHealth, Health->MaxHealth);
```

如果确实需要“谁掉的血、掉了多少血”这类信息，有两条路：

1. 不改委托：在 `OnHealthChanged` 里通过 `ControlledCharacter` / `GetMyBaseCharacter()` 拿角色，用上一次的 `CurrentHealth` 自己算差值；
2. 改委托：新增一个三参数的委托（或修改 `FMyHealthChangedEvent` 的参数），但所有绑定该委托的蓝图/C++ 都要跟着改，代价更大。

`healthDelta` 属于“变化量”，而当前 `FMyHealthChangedEvent` 的设计是“变化后的快照 `(NewHealth, MaxHealth)`”，对 UI 而言直接算百分比已经足够。

### 4.3 `UFUNCTION()` 不能省

`AddDynamic` / `AddUniqueDynamic` / `RemoveDynamic` 是通过函数名在运行时查找 `UFunction` 来绑定和调用的：

```cpp
UFUNCTION()
void OnHealthChanged(float NewHealth, float MaxHealth);

UFUNCTION()
void OnDeath(AActor* Killer);
```

没有 `UFUNCTION()` 宏，这两个函数不会注册进反射系统，`AddDynamic` 无法绑定（编译期或运行期报错）。注意 `UFUNCTION()` 要写在 `public:`/`protected:` 区域中类声明的函数前面。

### 4.4 在 `OnPossess` 中绑定，并缓存角色

```cpp
void AMyPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 每次附身新 Pawn 都重新应用一次，保证相机管理器上是本控制器配置的俯仰区间
	ApplyViewPitchLimits();

	// 防御：如果还残留上一任角色的绑定，先解绑（正常流程 OnUnPossess 已经解过）
	if (ControlledCharacter && ControlledCharacter != InPawn)
	{
		if (UMyHealthComponent* OldHealth = ControlledCharacter->GetHealthComponent())
		{
			OldHealth->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			OldHealth->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
	}

	// 缓存当前角色并绑定生命值事件
	ControlledCharacter = Cast<AMyBaseCharacter>(InPawn);
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.AddUniqueDynamic(this, &AMyPlayerController::OnHealthChanged);

			// 绑定后立即同步一次当前血量（此时 UI 可能还没创建，OnHealthChanged 内部已对 UI 判空）
			OnHealthChanged(Health->CurrentHealth, Health->MaxHealth);

			// OnDeath 只在生命值第一次降到 0 时广播，不需要也不应该手动调用
			Health->OnDeath.AddUniqueDynamic(this, &AMyPlayerController::OnDeath);
		}
	}
}
```

几个细节：

- **为什么用 `InPawn` 而不是 `GetPawn()`**：`OnPossess` 被调用时 `InPawn` 就是即将附身的 Pawn，语义最直接；`Super::OnPossess` 之后 `GetPawn()` 也已经是 `InPawn`，两者等价。
- **`AddUniqueDynamic` 与 `AddDynamic`**：`AddDynamic` 重复绑定同一个对象+函数会触发断言；`AddUniqueDynamic` 会自动去重，在可能重复进入的流程（重生、换 Pawn）里更安全。单选绑定用 `AddDynamic` 也可以，但本项目统一用 `AddUniqueDynamic`。
- **同样的方式也可以绑定 `OnHealthChanged` 到角色**：`ControlledCharacter->GetHealthComponent()` 返回的指针已经是 `UMyHealthComponent*`，直接使用即可，无需再次 Cast。
- **`ControlledCharacter` 为什么要缓存**：`OnUnPossess` 被调用时 `GetPawn()` 已经是 `nullptr`，没法再从 `GetPawn()` 拿到旧角色去解绑（见下一节）。
- **`ControlledCharacter` 的声明**：

```cpp
/** 当前已绑定生命值事件的玩家角色（OnUnPossess 时 GetPawn() 已经为 null，所以需要缓存一份用于解绑）。 */
UPROPERTY(Transient)
AMyBaseCharacter* ControlledCharacter;
```

 `UPROPERTY(Transient)` 让 GC 认识这个引用但不参与序列化；虽然被附身的 Pawn 本身由控制器引用着，但显式标上更稳妥，和 `UI` 成员的写法保持一致。

### 4.5 在 `OnUnPossess` 中解绑

```cpp
void AMyPlayerController::OnUnPossess()
{
	// OnUnPossess 时 GetPawn() 已经是 nullptr，所以用缓存的 ControlledCharacter 解绑
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			Health->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
		ControlledCharacter = nullptr;
	}

	Super::OnUnPossess();
}
```

如果不解绑：控制器死亡/切换 Pawn 后，旧角色的 `HealthComponent` 事件仍然绑定着本控制器；旧角色再受伤、死亡时会继续调用本控制器的 `OnHealthChanged` / `OnDeath`，轻则 UI 被旧角色数据覆盖，重则旧角色先于控制器销毁导致悬空回调。

> 注意 `OnUnPossess` 的调用时机：`AController::UnPossess` 会先清空 `Pawn` 成员，再调用 `OnUnPossess`，所以这里不能再用 `GetPawn()`/`GetMyBaseCharacter()`，必须用缓存的 `ControlledCharacter`。

### 4.6 绑定后立即同步初始值

教程 01 已经说明：`UMyHealthComponent::BeginPlay` 会广播一次初始血量，但那时控制器和 UI 往往还没有创建/绑定，订阅者收不到这次广播。所以规则是：

> **事件只负责“绑定之后的变化”；订阅者在完成绑定后，必须主动读取一次当前值。**

`OnPossess` 里绑定后立即调用一次 `OnHealthChanged(Health->CurrentHealth, Health->MaxHealth)`；`BeginPlay` 创建 UI 后也读取一次 `Health->GetHealthPercent()` 设置初始血条。这样即使 `OnPossess` 先于 `BeginPlay`（此时 `UI` 还是 `nullptr`），`BeginPlay` 里也会补上初始值。

---

## 5. `OnHealthChanged`：把血量推给 UI

```cpp
void AMyPlayerController::OnHealthChanged(float NewHealth, float MaxHealth)
{
	// 只负责把最新血量推给 UI（UI 只负责显示）。
	// 血量归零的处理放在 OnDeath 里：生命值组件保证 OnDeath 只在第一次降到 0 时广播一次。
	if (UI)
	{
		const float Percent = (MaxHealth > 0.0f) ? (NewHealth / MaxHealth) : 0.0f;
		UI->SetHealthPercent(Percent);
	}
}
```

- `UMyUIBase::SetHealthPercent(float P)` 内部做了 `FMath::Clamp(P, 0.0f, 1.0f)` 并调用 `m_pbar->SetPercent`，同时 `if (m_pbar)` 判空，所以这里直接传百分比即可。
- `MaxHealth > 0.0f` 的保护避免除零（虽然后端 `UMyHealthComponent::BeginPlay` 已经把 `MaxHealth` 下限保护为 1，但这里作为通用回调多一层保护不亏）。
- **为什么不在 `OnHealthChanged` 里判断 `NewHealth <= 0` 然后退出游戏？** 因为 `OnHealthChanged` 在血量归零时**也会**广播（`ApplyDamage` 先广播 `OnHealthChanged(0, MaxHealth)`，再广播 `OnDeath`）。如果这里也退出游戏，就会和 `OnDeath` 的退出逻辑重复，且职责不清。正确的分工是：
  - `OnHealthChanged`：更新显示，包括显示成 0%；
  - `OnDeath`：死亡后的处理，只在血量第一次归零时触发一次。

---

## 6. `OnDeath(AActor* Killer)`：死亡只处理一次

```cpp
void AMyPlayerController::OnDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("[Combat] Player killed by %s"), *GetNameSafe(Killer));

	// 死亡：退出游戏（走引擎正常退出流程，与 Quit 按键一致）
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}
```

- 参数 `AActor* Killer` 就是造成致命伤害的 `DamageInstigator`，可能为 `nullptr`（例如环境伤害、测试代码传空），所以日志里用 `GetNameSafe(Killer)`，空指针时输出 `None`，不会崩。
- `UMyHealthComponent::ApplyDamage` 入口有 `IsDead()` 守卫，死亡后再次受伤直接返回；所以 `OnDeath` 只会连续触发一次。死亡后 `Heal` 也会被忽略，不会“死而复生”再触发第二次 `OnDeath`。
- **不要手动调用 `OnDeath(...)`**：它由组件广播调用；手动调用等于绕过了“只在第一次归零时触发”的保护。
- `QuitGame` 只是本 demo 对“死亡”的临时表现（直接退出）。以后要做死亡动画、重生、结算界面时，把这里替换成相应逻辑即可，`UMyHealthComponent` 和绑定代码都不用动。

---

## 7. 完整流程串讲

以“玩家受到 30 点伤害”为例：

1. 游戏开始，控制器 `OnPossess(BP_MyBaseCharacter)`：
   - `ApplyViewPitchLimits()` 设置相机俯仰范围；
   - `ControlledCharacter = Cast<AMyBaseCharacter>(InPawn)`；
   - 从角色取 `Health`（即 `UMyHealthComponent*`）；
   - `Health->OnHealthChanged.AddUniqueDynamic(this, &AMyPlayerController::OnHealthChanged)`；
   - `Health->OnDeath.AddUniqueDynamic(this, &AMyPlayerController::OnDeath)`；
   - 主动调用 `OnHealthChanged(100, 100)`（此时 `UI` 可能为空，判空跳过）。
2. 控制器 `BeginPlay()`：
   - 加载 `WidgetClass`、`CreateWidget<UMyUIBase>`、`AddToViewport`；
   - `UI->SetScore(0)`；
   - 从 `GetMyBaseCharacter()->GetHealthComponent()->GetHealthPercent()` 读取初始血量并 `UI->SetHealthPercent(...)`。
3. 角色受到 30 伤害（`IMyDamageable::Execute_ApplyDamage(Char, 30, Attacker)` → `ApplyDamage(30, Attacker)`）：
   - `CurrentHealth` 由 100 变 70；
   - 广播 `OnHealthChanged(70, 100)`；
   - 控制器回调 → `UI->SetHealthPercent(0.7f)` → 血条缩到 70%。
4. 角色再受 100 伤害：
   - `CurrentHealth` 被夹到 0；
   - 广播 `OnHealthChanged(0, 100)` → 血条归零；
   - `IsDead()` 为 true → 广播 `OnDeath(Attacker)` → 控制器 `OnDeath` 打印日志并退出游戏。
5. 若中途切换 Pawn：先 `OnUnPossess()` 从旧角色 `RemoveDynamic` 解绑两个事件并清空 `ControlledCharacter`，再 `OnPossess(NewPawn)` 对新角色重新绑定。

---

## 8. 完整代码（关键部分）

### 8.1 `Source/demo/MyPlayerController.h`

```cpp
// 前置声明（实现文件里再包含对应头文件）
class UMyUIBase;
class AMyBaseCharacter;
```

```cpp
public:
	// 构造函数：设置俯仰限制与默认 UI 蓝图类
	AMyPlayerController();

	/**
	 * 生命值变化回调：绑定到 UMyHealthComponent::OnHealthChanged。
	 * 动态多播委托要求：必须是 UFUNCTION()，参数必须与 FMyHealthChangedEvent 完全一致（float NewHealth, float MaxHealth）。
	 */
	UFUNCTION()
	void OnHealthChanged(float NewHealth, float MaxHealth);

	/**
	 * 死亡回调：绑定到 UMyHealthComponent::OnDeath。
	 * 参数必须与 FMyDeathEvent 一致（AActor* Killer），且必须是 UFUNCTION()。
	 */
	UFUNCTION()
	void OnDeath(AActor* Killer);

protected:
	// 关卡开始：创建 bp_ui 并加入视口
	virtual void BeginPlay() override;

	// 附身到新 Pawn 时调用：重新应用相机俯仰限制，并绑定新角色的生命值事件
	virtual void OnPossess(APawn* InPawn) override;

	// 解除附身时调用：从旧角色解绑生命值事件
	virtual void OnUnPossess() override;

	/** 当前已绑定生命值事件的玩家角色（OnUnPossess 时 GetPawn() 已经为 null，所以需要缓存一份用于解绑）。 */
	UPROPERTY(Transient)
	AMyBaseCharacter* ControlledCharacter;

	// ...（MinViewPitch / MaxViewPitch / WidgetClass / UI 等成员保持不变）

public:
	/** 获取当前被本控制器附身的玩家角色；尚未附身或 Pawn 不是 AMyBaseCharacter 时返回 nullptr。 */
	AMyBaseCharacter* GetMyBaseCharacter() const;

	virtual void SetupInputComponent() override;

	UFUNCTION()
	void OnQuitPressed();
```

### 8.2 `Source/demo/MyPlayerController.cpp`

```cpp
#include "MyPlayerController.h"
#include "MyUIBase.h"
#include "MyBaseCharacter.h"
#include "Blueprint/UserWidget.h"                 // CreateWidget 模板函数
#include "Camera/PlayerCameraManager.h"          // ViewPitchMin / ViewPitchMax 所在处
#include "Kismet/KismetSystemLibrary.h"          // QuitGame（走引擎正常退出流程）
#include "UObject/SoftObjectPath.h"              // FSoftObjectPath

AMyPlayerController::AMyPlayerController()
{
	MinViewPitch = -45.0f;
	MaxViewPitch = 45.0f;

	WidgetClass = TSoftClassPtr<UMyUIBase>(FSoftObjectPath(TEXT("/Game/BluePrints/bp_ui.bp_ui_C")));

	ControlledCharacter = nullptr;
	// 注意：构造函数里还没有附身任何 Pawn，GetPawn() 是 nullptr，不能在这里绑定事件。
	// 事件绑定放在 OnPossess 里，解绑放在 OnUnPossess 里。
}

AMyBaseCharacter* AMyPlayerController::GetMyBaseCharacter() const
{
	return Cast<AMyBaseCharacter>(GetPawn());
}

void AMyPlayerController::OnHealthChanged(float NewHealth, float MaxHealth)
{
	if (UI)
	{
		const float Percent = (MaxHealth > 0.0f) ? (NewHealth / MaxHealth) : 0.0f;
		UI->SetHealthPercent(Percent);
	}
}

void AMyPlayerController::OnDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("[Combat] Player killed by %s"), *GetNameSafe(Killer));
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AMyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	ApplyViewPitchLimits();

	UClass* LoadedWidgetClass = WidgetClass.LoadSynchronous();
	if (!LoadedWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("MyPlayerController: failed to load WidgetClass '%s'"), *WidgetClass.ToString());
		return;
	}

	UI = CreateWidget<UMyUIBase>(this, LoadedWidgetClass);
	if (UI)
	{
		UI->AddToViewport();
		UI->SetScore(0);

		// 初始血量：从当前角色身上读取；取不到时退回满血显示
		float InitialHealthPercent = 1.0f;
		if (AMyBaseCharacter* MyChar = GetMyBaseCharacter())
		{
			if (UMyHealthComponent* Health = MyChar->GetHealthComponent())
			{
				InitialHealthPercent = Health->GetHealthPercent();
			}
		}
		UI->SetHealthPercent(InitialHealthPercent);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("MyPlayerController: failed to create bp_ui (set its Parent Class to MyUIBase?)"));
	}
}

void AMyPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	ApplyViewPitchLimits();

	// 防御：如果还残留上一任角色的绑定，先解绑（正常流程 OnUnPossess 已经解过）
	if (ControlledCharacter && ControlledCharacter != InPawn)
	{
		if (UMyHealthComponent* OldHealth = ControlledCharacter->GetHealthComponent())
		{
			OldHealth->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			OldHealth->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
	}

	ControlledCharacter = Cast<AMyBaseCharacter>(InPawn);
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.AddUniqueDynamic(this, &AMyPlayerController::OnHealthChanged);
			OnHealthChanged(Health->CurrentHealth, Health->MaxHealth);

			Health->OnDeath.AddUniqueDynamic(this, &AMyPlayerController::OnDeath);
		}
	}
}

void AMyPlayerController::OnUnPossess()
{
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			Health->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
		ControlledCharacter = nullptr;
	}

	Super::OnUnPossess();
}
```

> `ApplyViewPitchLimits()`、`SetupInputComponent()`、`OnQuitPressed()` 与本节无关，保持原样即可。

---

## 9. 编译与验证

### 9.1 编译

```powershell
& 'D:\Program Files\UE_4.27\Engine\Build\BatchFiles\Build.bat' demoEditor Win64 Development 'E:\UE_PROJECTS\UE_Demo\demo.uproject' -waitmutex
```

编译成功后会生成新的 `Binaries\Win64\UE4Editor-demo-XXXX.dll` 并更新 `UE4Editor.modules`。

如果构建一直停在 `Running UnrealHeaderTool ...`：不是卡死，这台机器上 UHT 首次解析需要几十秒，完整增量编译可能需要数分钟，等它跑完即可。

### 9.2 编辑器内验证步骤

1. 打开 `UE_Demo\demo.uproject`，进入关卡 `NewMap` 运行游戏。
2. 确认屏幕上出现 `bp_ui`，血条为满血（`MaxHealth = 100` 时显示 100%）。
3. 触发一次扣血。可以在 PIE 里用控制台/测试蓝图让角色调用：
   - 通过接口：`IMyDamageable::Execute_ApplyDamage(Char, 30.0f, Attacker)`；或在蓝图中对实现了 `MyDamageable` 的角色调用 `ApplyDamage`；
   - 或直接对 `HealthComponent` 调用 `ApplyDamage(30, nullptr)`。
4. 观察结果：

| 操作 | 预期血条 | 预期日志/行为 |
|---|---|---|
| 进入游戏 | 100% | 无错误日志（若 `WidgetClass` 或 `bp_ui` 父类不对，会打印 `failed to load WidgetClass` / `failed to create bp_ui` 警告） |
| `ApplyDamage(30, ...)` | 70% | 无 `OnDeath` 日志 |
| `Heal(20)` | 90% | 血条回升 |
| `ApplyDamage(100, Killer)` | 0% | `[Combat] Player killed by <Killer>`，随后 `QuitGame` 退出 PIE |
| 死亡后再调用 `ApplyDamage` / `Heal` | 保持 0% | 不再触发 `OnDeath` |

5. 可选：把 `BP_MyBaseCharacter` 的 `MaxHealth` 在 Class Defaults 里改为 250，重新进入游戏，血条应为满格；扣 50 后为 `(250-50)/250 = 80%`，说明 `OnHealthChanged` 使用的是委托传来的 `NewHealth / MaxHealth` 而不是写死 100。

---

## 10. 常见坑清单（本节真实踩过的坑）

1. **C++ 类名漏了 `A` 前缀**：写成 `MyBaseCharacter` / `UMyHEALTHComponent` 这类拼写错误会导致 `C2143 / C4430 / C2238` 等语法或未定义类型错误。类名以 `MyHealthComponent.h` / `MyBaseCharacter.h` 中的声明为准，IDE 自动补全可以避免。
2. **在构造函数里 `GetPawn()` 或访问 `PlayerCameraManager`**：构造时还没有附身 Pawn、相机管理器也还没创建，`GetPawn()` 恒为 `nullptr`。事件绑定放 `OnPossess`，相机设置放 `BeginPlay` / `OnPossess`。
3. **C 风格强转 `(MyBaseCharacter*)GetPawn()`**：Pawn 不是该类型时得到错误指针；一律用 `Cast<AMyBaseCharacter>(GetPawn())`。
4. **回调签名与委托不匹配**：`OnHealthChanged` 必须是 `(float NewHealth, float MaxHealth)` 两个参数；写成三参数、少 `void` 返回类型都无法通过编译。`OnDeath` 必须是 `(AActor* Killer)`，不能无参。
5. **忘记 `UFUNCTION()`**：`AddUniqueDynamic` / `AddDynamic` / `RemoveDynamic` 只能用于反射注册过的 `UFUNCTION`。声明回调时一定加上 `UFUNCTION()`。
6. **手动调用 `OnDeath(...)` 来“同步初始状态”**：`OnDeath` 是死亡事件，不应该手动调用；初始状态同步只对 `OnHealthChanged(CurrentHealth, MaxHealth)` 或直接 `UI->SetHealthPercent(...)` 做。
7. **在 `OnUnPossess` 里用 `GetPawn()` 取旧角色**：此时 `GetPawn()` 已经是 `nullptr`，必须先缓存 `ControlledCharacter` 再解绑。
8. **只绑 `OnHealthChanged` 不解绑**：旧角色的事件仍指向控制器，切换 Pawn 后旧角色掉血也会改当前 UI，甚至悬空回调。绑定和解绑必须成对出现。
9. **只等事件、不做初始同步**：`UMyHealthComponent::BeginPlay` 的首次广播早于控制器绑定/UI 创建，必须自己主动读一次当前血量。
10. **在 `OnHealthChanged` 里再判 `NewHealth <= 0` 退出游戏**：会与 `OnDeath` 重复；“血量归零”的处理统一放 `OnDeath`，`OnHealthChanged` 只管把百分比推给 UI（0% 也应该照常显示）。
11. **一个隐藏的工程问题**：如果 VS Code 任务/UBT 正在编译 `MyPlayerController.cpp`，`cl.exe` 会占用该源文件导致其他程序无法写入，报“文件正由另一进程使用”。修改代码前先确认没有正在运行的构建；如果构建编译的是已经确定有错的代码，可以直接终止那次构建（对应任务会显示被终止），修改后再重新构建。

---

## 11. 小练习

1. 思考：`OnPossess` 的防御性解绑分支里为什么必须把 `OnHealthChanged` 和 `OnDeath` 两个委托都 `RemoveDynamic`？在什么情况下会走到这个分支而 `OnUnPossess` 没有先执行？如果漏掉其中一个会造成什么后果？
2. 给 `OnHealthChanged` 加一条日志：`UE_LOG(LogTemp, Log, TEXT("[Combat] Health %.0f / %.0f"), NewHealth, MaxHealth);`，观察绑定后初始同步、受击、回血、死亡时各打印了什么、顺序如何（注意 `OnHealthChanged(0)` 与 `OnDeath` 的先后）。
3. 想让血条在 30% 以下变红：应该改 `UMyUIBase::SetHealthPercent`，还是在 `AMyPlayerController::OnHealthChanged` 里改颜色？说明理由（提示：UI 只负责显示）。
4. 角色死亡后不直接退出，而是 2 秒后在原地按 `MaxHealth` 复活（提示：可调用 `Heal(MaxHealth)` 或重置血量；注意 `UMyHealthComponent` 目前对已死亡对象忽略 `Heal`，需要先决定复活规则放在组件还是控制器）。
5. 如果以后一个关卡里有“切换角色”的功能（比如附身到炮塔或另一个角色上），验证一下：切换后旧角色的血条变化不会再影响当前 UI，新角色受伤会正常更新 UI。

---

## 12. 下一步

到这里，“受伤 → 扣血 → 事件通知 → UI 显示 → 死亡处理”的闭环已经完整。接下来可以在此之上继续做：

- 攻击命中检测：把 `IMyDamageable::Execute_ApplyDamage(HitActor, Damage, Attacker)` 接到玩家的攻击动画通知或射线检测上（教程 01 已给出接口调用方式）。
- 敌人的生命值表现：让敌人蓝图（或另一个 UI）也订阅同一个 `UMyHealthComponent::OnHealthChanged` / `OnDeath`，不需要改组件。
- 死亡表现扩展：在 `AMyPlayerController::OnDeath` 里改为播放死亡动画、弹出结算界面、重新开始关卡等。
