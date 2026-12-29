# 战斗循环教程 04（扩展学习）：子弹发射的其它方式

> 承接：[03 木桩、飞弹与命中](03_DummyTargetsAndProjectiles.md)
> 引擎：UE 4.27 ｜ 模块：`demo`
> 03 里已经把子弹改成了 `UProjectileMovementComponent`。本篇把常见的几种“子弹怎么飞、怎么命中”方案放在一起对比，方便以后按武器/玩法选型。
> 所有方案最后都遵守同一条约定：目标实现 `IMyDamageable`，用 `IMyDamageable::Execute_ApplyDamage(目标, 伤害, 发起者)` 扣血。

## 目录

- [1. 先看全貌](#1-先看全貌)
- [2. 方式一：`UProjectileMovementComponent`（当前项目采用）](#2-方式一uprojectilemovementcomponent当前项目采用)
- [3. 方式二：手动 `Tick` + `AddActorWorldOffset` 扫掠（旧版实现）](#3-方式二手动-tick--addactorworldoffset-扫掠旧版实现)
- [4. 方式三：物理模拟 + 冲量 / 速度](#4-方式三物理模拟--冲量--速度)
- [5. 方式四：Hitscan 即时命中（射线 / 扫掠）](#5-方式四hitscan-即时命中射线--扫掠)
- [6. 方式五：对象池 / 统一管理器（大量子弹）](#6-方式五对象池--统一管理器大量子弹)
- [7. 方式六：追踪弹 / 曲线弹](#7-方式六追踪弹--曲线弹)
- [8. 怎么选：对比表](#8-怎么选对比表)
- [9. 常见坑](#9-常见坑)
- [10. 小练习](#10-小练习)

---

## 1. 先看全貌

“开一枪”的实现大致分两条路线：

```text
有真实飞行过程（实体子弹）
  ├─ UProjectileMovementComponent  引擎帮你扫掠位移和碰撞（当前项目）
  ├─ 手动 Tick + Sweep            自己算每帧位移（适合学习/高度自定义）
  ├─ 物理模拟 + 冲量/速度         交给 Chaos/PhysX，可翻滚、可被爆炸推动
  └─ 追踪 / 曲线弹                持续修改速度方向或按曲线移动

没有飞行过程（即时命中）
  └─ Hitscan：LineTrace / Sweep，开火瞬间就知道打中了谁
```

另外，不管选哪条路线，当子弹数量很多时就要考虑**对象池**或**统一管理器**，避免频繁 `SpawnActor` / `Destroy`。

---

## 2. 方式一：`UProjectileMovementComponent`（当前项目采用）

特点：**组件自己 Tick**。你只需要把碰撞体设为 `UpdatedComponent`，在 `Launch` 里写 `Velocity`，再处理命中回调。

项目里的关键配置（完整代码见 [03 教程第 2 节](03_DummyTargetsAndProjectiles.md#2-amyenemyprojectile会飞会扣血的子弹)）：

```cpp
ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
ProjectileMovement->UpdatedComponent = CollisionSphere;
ProjectileMovement->Velocity = FVector::ZeroVector;
ProjectileMovement->InitialSpeed = 0.0f;
ProjectileMovement->MaxSpeed = 0.0f;
ProjectileMovement->bInitialVelocityInLocalSpace = false;
ProjectileMovement->ProjectileGravityScale = 0.0f;
ProjectileMovement->bRotationFollowsVelocity = true;
ProjectileMovement->bShouldBounce = false;
ProjectileMovement->bSweepCollision = true;
```

```cpp
// BeginPlay 绑定停止事件
ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMyEnemyProjectile::OnProjectileStop);

// Launch：只写速度
ProjectileMovement->Velocity = Direction.GetSafeNormal() * InSpeed;
```

```cpp
UFUNCTION()
void AMyEnemyProjectile::OnProjectileStop(const FHitResult& ImpactResult)
{
    AActor* HitActor = ImpactResult.GetActor();
    if (HitActor && HitActor->Implements<UMyDamageable>())
    {
        IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
    }
    Destroy();
}
```

常用参数开关：

| 参数 | 作用 |
|---|---|
| `ProjectileGravityScale` | `0` 平飞；`1` 受正常重力；`>1` 更快下坠；`<0` 上飘 |
| `bShouldBounce` | `false` 第一次阻挡就 Stop；`true` 会反弹，弹到速度低于阈值才 Stop |
| `Bounciness` / `Friction` | 仅 `bShouldBounce = true` 生效：反弹系数/摩擦 |
| `MaxSpeed` | `0` 表示不限速；做加速/追踪时通常设为初速度，防止越追越快 |
| `bRotationFollowsVelocity` | 让模型弹头始终朝速度方向 |
| `HomingTargetComponent` | 配合 `bIsHomingProjectile = true`、`HomingAccelerationMagnitude` 做追踪 |
| `OnProjectileStop` | 停下时广播（撞到东西且不反弹，或强制停止） |
| `OnProjectileBounce` | 每次反弹时广播，签名带 `const FVector& ImpactVelocity` |

> 注意：`InitialSpeed > 0` 时引擎会在初始化阶段用“方向 × InitialSpeed”覆盖 `Velocity` 的大小。本项目在 `Launch` 里直接写速度，所以把 `InitialSpeed` 保持为 0。

---

## 3. 方式二：手动 `Tick` + `AddActorWorldOffset` 扫掠（旧版实现）

这是 03 教程改造前的写法，适合理解“扫掠（Sweep）”到底做了什么。注意它不是 `bSweepCollision`，而是 `AddActorWorldOffset` 或其他 Move 接口的 `bSweep` 参数。

在头文件里：

```cpp
// 不要创建 ProjectileMovement，或不要让它参与移动
virtual void Tick(float DeltaSeconds) override;
FVector Velocity = FVector::ZeroVector;
```

```cpp
void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
    Velocity = Direction.GetSafeNormal() * InSpeed;
    Damage = InDamage;
    DamageInstigator = InInstigator;

    if (InInstigator)
    {
        CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
    }

    SetLifeSpan(6.0f);
}

void AMyEnemyProjectile::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);

    if (Velocity.IsNearlyZero())
    {
        return;
    }

    FHitResult Hit;
    AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit); // 第 2 个参数 = 开启扫掠

    if (Hit.bBlockingHit)
    {
        AActor* HitActor = Hit.GetActor();
        if (HitActor && HitActor->Implements<UMyDamageable>())
        {
            IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
        }
        Destroy();
    }
}
```

- 优点：完全可控，想改速度、重力、追踪、每帧特效都直接在 `Tick` 里做。
- 缺点：容易忘开 `bSweep` 导致高速穿透；碰撞、停止、生命周期都要自己维护。
- `PrimaryActorTick.bCanEverTick = true;`，否则 `Tick` 不会执行。

---

## 4. 方式三：物理模拟 + 冲量 / 速度

如果你想让子弹/投掷物受真正的物理影响（翻滚、被爆炸炸飞、碰撞后真实反弹），就不要再让 `UProjectileMovementComponent` 去移动它，而是让碰撞体变成物理刚体。

仍以 `CollisionSphere`（根组件）为例：

```cpp
void AMyEnemyProjectile::BeginPlay()
{
    Super::BeginPlay();

    // QueryAndPhysics + SimulatePhysics 才能产生物理命中事件
    CollisionSphere->SetSimulatePhysics(true);
    CollisionSphere->SetEnableGravity(true);          // 手雷想下坠就 true；平飞就 false
    CollisionSphere->SetNotifyRigidBodyCollision(true);
    CollisionSphere->OnComponentHit.AddDynamic(this, &AMyEnemyProjectile::OnPhysicsHit);
}

void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
    Damage = InDamage;
    DamageInstigator = InInstigator;

    // 直接给速度（不受质量影响）；也可以用 AddImpulse(Direction * Strength, NAME_None, true)
    CollisionSphere->SetPhysicsLinearVelocity(Direction.GetSafeNormal() * InSpeed);
    SetLifeSpan(6.0f);
}

UFUNCTION()
void AMyEnemyProjectile::OnPhysicsHit(
    UPrimitiveComponent* HitComp,
    AActor* OtherActor,
    UPrimitiveComponent* OtherComp,
    FVector NormalImpulse,
    const FHitResult& Hit)
{
    if (OtherActor && OtherActor != this && OtherActor->Implements<UMyDamageable>())
    {
        IMyDamageable::Execute_ApplyDamage(OtherActor, Damage, DamageInstigator.Get());
    }
    Destroy();
}
```

- 头文件里声明 `UFUNCTION() void OnPhysicsHit(UPrimitiveComponent* HitComp, AActor* OtherActor, UPrimitiveComponent* OtherComp, FVector NormalImpulse, const FHitResult& Hit);`。
- `SetPhysicsLinearVelocity` 直接设置速度；`AddImpulse` 的结果取决于质量/冲量大小，更适合爆炸、击退、物理机关。
- `OnComponentHit` 不是 `OnProjectileStop`，不要绑错；物理碰撞也不会自动用 `IgnoreActorWhenMoving` 的扫掠忽略列表，发射者过滤要另外做（生成偏移、自定义碰撞通道等）。
- 缺点：物理模拟更不可控、性能更贵，网络同步也更麻烦；纯直线子弹通常不必用。

---

## 5. 方式四：Hitscan 即时命中（射线 / 扫掠）

步枪、机枪这类“按下开火立刻判定”的武器通常不生成飞行 Actor，直接做一次查询：

```cpp
bool AMyWeapon::FireHitscan(const FVector& Start, const FVector& AimDir, float Range, float InDamage)
{
    FHitResult Hit;
    FCollisionQueryParams QueryParams(TEXT("WeaponTrace"), true, this);
    QueryParams.AddIgnoredActor(this);

    const FVector End = Start + AimDir.GetSafeNormal() * Range;
    const bool bHit = GetWorld()->LineTraceSingleByChannel(
        Hit, Start, End, ECC_Visibility, QueryParams);

    if (bHit)
    {
        if (AActor* HitActor = Hit.GetActor())
        {
            if (HitActor->Implements<UMyDamageable>())
            {
                IMyDamageable::Execute_ApplyDamage(HitActor, InDamage, this);
            }
        }
        // 在 Hit.ImpactPoint / Hit.ImpactNormal 生成命中特效
    }
    return bHit;
}
```

带半径的扫掠（霰弹枪、爆炸范围、容错更高的子弹）：

```cpp
FCollisionShape Shape = FCollisionShape::MakeSphere(5.0f);
GetWorld()->SweepSingleByChannel(Hit, Start, End, FQuat::Identity, ECC_Visibility, Shape, QueryParams);
```

- 优点：没有子弹 Actor、没有飞行延迟，性能好、判定直接，适合远距离精确射击。
- 缺点：没有真实弹道（不能躲、不能反弹）；要做“曳光弹/弹道拖尾”得另外生成纯视觉特效。
- 务必确认目标的碰撞体对所选 `TraceChannel` 是 `Block`；并忽略自己（`AddIgnoredActor`），否则会打到自己。
- 多弹丸（霰弹）就循环多次 Trace，每次给方向加随机散布。

---

## 6. 方式五：对象池 / 统一管理器（大量子弹）

当前木桩每 3 秒发一发，`SpawnActor` + `Destroy` 完全够用。但如果每帧几十上百发，频繁创建/销毁 Actor 和组件会有开销，可以：

### 6.1 对象池（复用一个子弹 Actor）

预先创建一批 `AMyEnemyProjectile` 隐藏并关闭碰撞/移动；开火时取出一个，重新 `Launch`；命中或过期后不 `Destroy`，而是：

```cpp
// 伪代码：回收而不是销毁
SetActorHiddenInGame(true);
SetActorEnableCollision(false);
ProjectileMovement->StopMovementImmediately();
ProjectileMovement->SetComponentTickEnabled(false);
```

再次使用时反向恢复：设置位置、可见、碰撞、`ProjectileMovement->SetUpdatedComponent(CollisionSphere)`、重新激活组件、设置 `Velocity`、重置 `SetLifeSpan`。重点是**重置干净**，否则会带着上一发的速度/伤害/生命周期。

### 6.2 统一管理器（弹幕专用）

更极端的做法是根本不生成子弹 Actor：用一个 `AMyProjectileManager` 保存数组：

```cpp
struct FBulletData
{
    FVector Position;
    FVector Velocity;
    float Damage;
    float Life;
    TWeakObjectPtr<AActor> Instigator;
};
```

管理器在 `Tick` 里遍历数组，自己做 `SweepSingleByChannel` 移动和命中判断；渲染可以用 `UInstancedStaticMeshComponent` 或粒子/特效，命中时生成一次特效即可。这样几十上百发子弹也不会有几十上百个 Actor。

- 优点：性能好、数量上限可控。
- 缺点：生命周期、重置、碰撞、声音/特效全部要自己管理，复杂度比直接 `SpawnActor` 高，先有成规模需求再上。

---

## 7. 方式六：追踪弹 / 曲线弹

### 7.1 用 `UProjectileMovementComponent` 做追踪

它内置了追踪支持：

```cpp
// 在 Launch 或设置目标的函数里（目标必须已存在）
ProjectileMovement->MaxSpeed = InSpeed;                    // 追踪时必须限速，否则会越追越快
ProjectileMovement->bIsHomingProjectile = true;
ProjectileMovement->HomingTargetComponent = TargetActor->GetRootComponent();
ProjectileMovement->HomingAccelerationMagnitude = 2000.0f; // 越大转向越快
```

`HomingTargetComponent` 是弱引用组件指针，目标销毁后会自动失效；停止移动的逻辑仍然走 `OnProjectileStop`。

### 7.2 手动 `Tick` 做曲线/追踪

不用 `ProjectileMovement`，每帧把当前速度朝目标方向插值，再手写扫掠：

```cpp
const FVector Desired = (Target->GetActorLocation() - GetActorLocation()).GetSafeNormal() * Speed;
Velocity = FMath::VInterpTo(Velocity, Desired, DeltaSeconds, TurnRate);

FHitResult Hit;
AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit);
if (Hit.bBlockingHit)
{
    // 扣血 + Destroy
}
```

曲线弹（先向上再落下、螺旋、抛物线）也可以同理：按时间参数计算下一帧位置，或把速度按曲线函数修改后继续扫掠。要保证命中判定仍然准确，扫掠不能省。

---

## 8. 怎么选：对比表

| 方案 | 是否有真实飞行 | 性能/实现成本 | 典型用途 |
|---|---|---|---|
| `UProjectileMovementComponent` | 是 | 中/低，引擎负责扫掠和停止事件 | 直线飞弹、火箭、可配置重力/反弹/追踪 |
| 手动 `Tick` + 扫掠 | 是 | 中/中，碰撞和状态全自己管 | 学习原理、高度自定义弹道 |
| 物理模拟 + 冲量/速度 | 是（真实物理） | 较低/中高，受物理引擎影响 | 手雷、投掷物、可被爆炸推动的物体 |
| Hitscan 射线/扫掠 | 否（瞬时） | 最高/低 | 步枪、机枪、霰弹枪、激光 |
| 对象池/统一管理器 | 是（视觉/逻辑可分离） | 高/高，需自己管理重置 | 弹幕游戏、大量子弹 |
| 追踪/曲线弹 | 是 | 中/中 | 导弹、法术弹、曲线轨迹 |

---

## 9. 常见坑

1. **`ProjectileMovement` 不移动**：没设 `UpdatedComponent`、没写 `Velocity`，或者写了 `InitialSpeed > 0` 又没按它预期给方向。
2. **用 `bShouldBounce = true` 却等 `OnProjectileStop` 第一次命中就扣血**：开了反弹后第一次碰撞触发的是 `OnProjectileBounce`，要等停住才触发 `OnProjectileStop`。
3. **追踪弹越飞越快**：`MaxSpeed` 还是 `0`（不限速）；追踪/加速时应设成期望的最高速度。
4. **物理子弹不触发 `OnComponentHit`**：碰撞体没开 `QueryAndPhysics`、没 `SetSimulatePhysics(true)`、或没 `SetNotifyRigidBodyCollision(true)`。
5. **Hitscan 打到自己/打不到人**：没 `AddIgnoredActor(this)`；目标的碰撞体对所用的 `TraceChannel` 不是 `Block`。
6. **对象池里的子弹行为错乱**：回收时没清速度/伤害/生命周期/碰撞，或复用时没重新设置 `UpdatedComponent`。
7. **手写 `Tick` 穿墙**：`AddActorWorldOffset` 的 `bSweep` 没传 `true`，或移动后没检查 `Hit.bBlockingHit`。
8. **两套移动同时开**：既加了 `UProjectileMovementComponent` 又给碰撞体 `SetSimulatePhysics(true)`，或者还保留了手写 `Tick` 位移，结果会互相打架。选一种就行。

---

## 10. 小练习

1. 把当前子弹的 `ProjectileGravityScale` 改成 `1.0f`，观察下坠；再在 `Launch` 里适当抬高发射仰角，让它还能命中玩家。
2. 打开 `bShouldBounce = true`，绑定 `OnProjectileBounce` 打印反弹次数，并在第 3 次反弹后手动 `Destroy()`。
3. 在 `AMyBaseCharacter` 或一个测试 Actor 里实现一个按键触发的 `LineTraceSingleByChannel`，对木桩扣血（先给木桩加上 `IMyDamageable` 和 `UMyHealthComponent`）。
4. 给子弹加一个 `SetHomingTarget(AActor* Target)`，设置 `bIsHomingProjectile = true`、`MaxSpeed`、`HomingTargetComponent`，看它如何追着移动的玩家飞。
5. 思考：如果让你设计一把“每秒钟 60 发、每发 10 颗弹丸”的霰弹枪，你会选 Hitscan、对象池还是统一管理器？为什么？
