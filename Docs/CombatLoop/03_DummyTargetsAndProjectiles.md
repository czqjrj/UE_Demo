# 战斗循环教程 03（精简版）：木桩定时开火 → 子弹命中 → 玩家掉血到死亡

> 承接：[01 生命值组件](01_HealthComponent.md)、[02 玩家控制器与血条 UI](02_PlayerControllerHealthUI.md)
> 扩展阅读：[04 子弹发射的其它方式](04_ProjectileLaunchMethods.md)
> 引擎：UE 4.27 ｜ 模块：`demo`
> 本篇只讲**一条链路**：木桩隔几秒打一发子弹 → 子弹飞到玩家身上 → 血条掉一格 → 血量为 0 退出游戏。
> 想要逐行详解、完整代码附录和更多踩坑记录，看 git 历史里的详细版（提交 `8de7130`）。
> 函数级的详细中文注释直接写在源码里（`.h` 顶部有组件与生命周期总览，`.cpp` 有逐函数说明），改逻辑时记得同步。

## 目录

- [1. 一条链路，三个类](#1-一条链路三个类)
- [2. `AMyEnemyProjectile`：会飞会扣血的子弹](#2-amyenemyprojectile会飞会扣血的子弹)
- [3. `AMyDummyTarget`：定时开火的木桩](#3-amydummytarget定时开火的木桩)
- [4. `AdemoGameModeBase`：开局摆 3 个木桩](#4-ademogamebase开局摆-3-个木桩)
- [5. 模型从哪来：Blender → UE](#5-模型从哪来blender--ue)
- [6. 编译与验证](#6-编译与验证)
- [7. 常见坑](#7-常见坑)
- [8. 小练习](#8-小练习)
- [9. 扩展学习：子弹发射的其它方式](#9-扩展学习子弹发射的其它方式)

---

## 1. 一条链路，三个类

```text
AdemoGameModeBase::BeginPlay
   └─ SpawnDummyTargets()          在玩家前方生成 3 个 AMyDummyTarget
        ▼
AMyDummyTarget::BeginPlay
   └─ SetTimer(FireAtPlayer, FireInterval, 循环)      每 3 秒一发
        ▼
AMyDummyTarget::FireAtPlayer
   └─ SpawnActor<AMyEnemyProjectile> → Bullet->Launch(方向, 速度, 伤害, 木桩)
        ▼
AMyEnemyProjectile::ProjectileMovement（UProjectileMovementComponent）
   └─ 每帧按 Velocity 自动扫掠位移；撞到阻挡物 → OnProjectileStop
        └─ 命中实现了 IMyDamageable 的 Actor（玩家）
             └─ IMyDamageable::Execute_ApplyDamage(玩家, 伤害, 木桩)
                  ▼
             UMyHealthComponent::ApplyDamage        （教程 01）
                  ├─ OnHealthChanged → 血条下降      （教程 02）
                  └─ 血量第一次到 0 → OnDeath → QuitGame
```

| 类 | 谁生成它 | 只管一件事 |
|---|---|---|
| `AMyDummyTarget` | GameMode 运行时生成（也可直接拖进关卡） | **什么时候朝哪开火** |
| `AMyEnemyProjectile` | 木桩生成 | **怎么飞、撞到谁、扣多少血** |
| `AdemoGameModeBase` | 引擎按 `GlobalDefaultGameMode` 创建 | **开局把木桩摆好** |

三个类互不越界：木桩不知道扣血细节，子弹不知道谁是玩家（只认 `IMyDamageable` 接口），GameMode 不知道战斗细节。

---

## 2. `AMyEnemyProjectile`：会飞会扣血的子弹

当前实现使用引擎自带的 **`UProjectileMovementComponent`** 驱动飞行，不再手写 `Tick` 位移。

**3 个组件**：

| 组件 | 类型 | 职责 |
|---|---|---|
| `CollisionSphere` | `USphereComponent` | 根组件 + 扫掠碰撞体：只挡 `Pawn` 和 `WorldStatic` |
| `MeshComponent` | `UStaticMeshComponent` | 显示 `SM_EnemyProjectile.uasset`，不参与碰撞 |
| `ProjectileMovement` | `UProjectileMovementComponent` | 每帧自动位移、扫掠碰撞、旋转朝向速度方向 |

构造函数：

```cpp
// Actor 本身不需要 Tick，位移由 ProjectileMovementComponent 自己的 Tick 驱动
PrimaryActorTick.bCanEverTick = false;

// 碰撞球当根组件：先 Ignore 所有通道，再只挡住 Pawn（玩家）和 WorldStatic（地形/树/墙）
CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
CollisionSphere->InitSphereRadius(15.0f);
CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
RootComponent = CollisionSphere;

// 外观：Blender 做的飞弹模型，弹头已经在 +X（= 飞行方向），不缩放、不参与碰撞
MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
MeshComponent->SetupAttachment(CollisionSphere);
MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

static ConstructorHelpers::FObjectFinder<UStaticMesh> BulletMesh(TEXT("/Game/Meshes/EnemyProjectile/SM_EnemyProjectile.SM_EnemyProjectile"));
if (BulletMesh.Succeeded())
{
	MeshComponent->SetStaticMesh(BulletMesh.Object);
}

// 投射物移动组件：自动做扫掠位移和命中停止，替代手写 Tick 里的 AddActorWorldOffset
ProjectileMovement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("ProjectileMovement"));
ProjectileMovement->UpdatedComponent = CollisionSphere;
ProjectileMovement->Velocity = FVector::ZeroVector;       // 还没 Launch 前不移动
ProjectileMovement->InitialSpeed = 0.0f;                  // 速度由 Launch 直接写入 Velocity
ProjectileMovement->MaxSpeed = 0.0f;                      // 0 = 不限制最大速度
ProjectileMovement->bInitialVelocityInLocalSpace = false; // Launch 写入的是世界空间速度
ProjectileMovement->ProjectileGravityScale = 0.0f;        // 0 = 平飞；设 1.0 会受重力下坠
ProjectileMovement->bRotationFollowsVelocity = true;      // 弹头始终朝飞行方向
ProjectileMovement->bShouldBounce = false;                // 命中立即停下，触发 OnProjectileStop
ProjectileMovement->bSweepCollision = true;               // 扫掠碰撞，避免高速穿透
```

**绑定停止事件**：在 `BeginPlay` 里绑定 `OnProjectileStop`；忘了绑定，子弹撞了也不会扣血/销毁。

```cpp
void AMyEnemyProjectile::BeginPlay()
{
	Super::BeginPlay();

	// bShouldBounce = false 时，第一次阻挡命中就会触发 OnProjectileStop
	if (ProjectileMovement)
	{
		ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMyEnemyProjectile::OnProjectileStop);
	}
}
```

**起飞**：由木桩在 `SpawnActor` 之后调用，只设置速度、伤害、发射者和生命周期。

```cpp
void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	// 把方向换算成世界空间速度，ProjectileMovement 每帧按它自动移动
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Direction.GetSafeNormal() * InSpeed;
	}

	Damage = InDamage;
	DamageInstigator = InInstigator;

	// 把发射者（木桩）加入扫掠忽略列表，否则子弹刚出膛就撞在木桩自己身上
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	SetLifeSpan(6.0f);   // 6 秒没撞到东西就自己消失
}
```

**命中回调**：`ProjectileMovement` 扫掠命中阻挡物后停下并广播 `OnProjectileStop`，在回调里扣血并销毁。

```cpp
void AMyEnemyProjectile::OnProjectileStop(const FHitResult& ImpactResult)
{
	AActor* HitActor = ImpactResult.GetActor();

	// 只认接口，不认类型：实现了 IMyDamageable 的目标才扣血
	if (HitActor && HitActor->Implements<UMyDamageable>())
	{
		IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
	}

	// 无论撞到玩家、树还是墙，子弹都销毁（撞墙时上面不会扣血）
	Destroy();
}
```

抓住 5 点就够：

1. **`UpdatedComponent = CollisionSphere` + `Velocity`**：`UProjectileMovementComponent` 会移动 `UpdatedComponent` 所属的 Actor，并用碰撞球做扫掠；`Launch` 只写 `Velocity`，不再手写 `Tick`。
2. **`ProjectileGravityScale = 0` 是平飞**：改成 `1.0f` 子弹就会受重力下坠；`bShouldBounce = true`、`Bounciness`、`Friction` 可以做反弹，`HomingTargetComponent` 可以做追踪。
3. **`bShouldBounce = false` + `OnProjectileStop`**：第一次阻挡命中就触发 `OnProjectileStop`；如果开了反弹，要等子弹弹到停下才触发 Stop（想每次反弹都处理就用 `OnProjectileBounce`）。旧的“手动 `Tick` 扫掠”实现仍值得读一遍理解底层原理，见 [教程 04](04_ProjectileLaunchMethods.md)。
4. **`IgnoreActorWhenMoving`**：UE 4.27 里把某个 Actor 加入移动忽略列表就是这个函数（`USphereComponent` 没有 `MoveIgnoreActorAdd` 这种成员）。
5. **`Implements<UMyDamageable>()` + `Execute_ApplyDamage`**：`BlueprintNativeEvent` 的接口函数不能直接 `HitActor->ApplyDamage(...)` 或调 `_Implementation`，用 `Execute_` 前缀才保证蓝图重定向事件也执行；`DamageInstigator` 用 `TWeakObjectPtr`，子弹只记“谁开的枪”，不拖住木桩不让它销毁。

---

## 3. `AMyDummyTarget`：定时开火的木桩

**3 个组件**：根组件定位（原点在脚底）、木桩模型、胸口子弹生成点。

```cpp
RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
RootComponent = RootScene;

static ConstructorHelpers::FObjectFinder<UStaticMesh> DummyMeshAsset(TEXT("/Game/Meshes/TrainingDummy/SM_TrainingDummy.SM_TrainingDummy"));
DummyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DummyMesh"));
DummyMesh->SetupAttachment(RootScene);
DummyMesh->SetCollisionProfileName(TEXT("BlockAll"));
if (DummyMeshAsset.Succeeded())
{
	DummyMesh->SetStaticMesh(DummyMeshAsset.Object);
}

Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
Muzzle->SetupAttachment(RootScene);
Muzzle->SetRelativeLocation(FVector(0.0f, 0.0f, 105.0f));   // 胸口靶心高度
```

**开节奏**：一个循环定时器。

```cpp
void AMyDummyTarget::BeginPlay()
{
	Super::BeginPlay();

	// 1 秒后开第一发，之后每 FireInterval 秒一发
	if (FireInterval > 0.0f)
	{
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AMyDummyTarget::FireAtPlayer, FireInterval, true, 1.0f);
	}
}
```

**开一枪**：瞄准玩家 → 生成子弹 → 把伤害交给子弹。

```cpp
void AMyDummyTarget::FireAtPlayer()
{
	if (!ProjectileClass)
	{
		return;
	}

	// 只打 0 号玩家；关卡里的玩家是 BP_MyBaseCharacter（父类 AMyBaseCharacter）
	AMyBaseCharacter* PlayerChar = Cast<AMyBaseCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!PlayerChar)
	{
		return;
	}

	// 从胸口瞄准玩家 Actor 原点（胶囊中心 ≈ 胸口高度），弹道基本水平
	const FVector Start = Muzzle->GetComponentLocation();
	const FVector Direction = (PlayerChar->GetActorLocation() - Start).GetSafeNormal();

	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));   // 木桩转身面向玩家

	// 出膛点前移 80cm（木桩最向前伸出约 64cm），子弹一生成就在模型外面
	const FVector SpawnLocation = Start + Direction * 80.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AMyEnemyProjectile* Bullet = GetWorld()->SpawnActor<AMyEnemyProjectile>(ProjectileClass, SpawnLocation, Direction.Rotation(), SpawnParams);
	if (Bullet)
	{
		Bullet->Launch(Direction, BulletSpeed, BulletDamage, this);   // 伤害记在子弹上，命中时由子弹扣血
	}
}
```

可调参数只剩 4 个（都在 `Dummy|Combat` 分类，做蓝图子类时直接改）：

| 参数 | 默认值 | 含义 |
|---|---|---|
| `FireInterval` | 3.0 秒 | 开火间隔 |
| `BulletDamage` | 10.0 | 每发伤害（玩家 100 血 → 10 发致死） |
| `BulletSpeed` | 1500 cm/s | 弹速（8~13m 距离需要飞 0.5~0.9 秒，躲得掉） |
| `ProjectileClass` | `AMyEnemyProjectile` | 子弹类，可换成别的子类 |

---

## 4. `AdemoGameModeBase`：开局摆 3 个木桩

不改 `.umap`，运行时按固定偏移生成，简单直观。

```cpp
const FVector2D DummyOffsets[] = {
	FVector2D(700.0f, -450.0f),   FVector2D(700.0f, 450.0f),     // 近处左右
	FVector2D(1100.0f, 650.0f),                                  // 远处右
};

void AdemoGameModeBase::SpawnDummyTargets()
{
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: no player pawn, skip spawning dummies"));
		return;
	}

	// 玩家原点是胶囊中心，木桩原点在脚底 → 往下挪半个胶囊高度
	const FVector PlayerLocation = PlayerPawn->GetActorLocation();
	const float FootZ = PlayerLocation.Z - PlayerPawn->GetSimpleCollisionHalfHeight();

	for (const FVector2D& Offset : DummyOffsets)
	{
		const FVector SpawnLocation(PlayerLocation.X + Offset.X, PlayerLocation.Y + Offset.Y, FootZ);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		GetWorld()->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, FRotator::ZeroRotator, SpawnParams);
	}
}
```

两个要点：

- **`BeginPlay` 时玩家已经附身**：关卡里的 `BP_MyBaseCharacter` 设了 `AutoPossess Player0`，所以 `GetPlayerPawn(0)` 直接可用。
- **出生朝向给 `ZeroRotator` 就行**：木桩开火时会 `SetActorRotation` 转向玩家。

---

## 5. 模型从哪来：Blender → UE

两个模型都不是引擎基础几何体拼的，而是 Blender 脚本生成、命令行导入 UE：

| 内容 | Blender 脚本 | UE 导入脚本 | 产出资产 |
|---|---|---|---|
| 木桩（约 175cm 高，原点在脚底、正面朝 +X） | `ArtSource/Blender/make_training_dummy.py` | `import_to_ue.py` | `Content/Meshes/TrainingDummy/SM_TrainingDummy` + 6 个材质 |
| 子弹（约 34cm 长，弹头朝 +X，原点在弹体中心） | `ArtSource/Blender/make_enemy_projectile.py` | `import_projectile_to_ue.py` | `Content/Meshes/EnemyProjectile/SM_EnemyProjectile` + 4 个材质 |

运行时代码不会用基础几何体“拼”模型，也不会代码生成网格：`AMyEnemyProjectile` 只在构造函数里用 `ConstructorHelpers::FObjectFinder` 加载 `SM_EnemyProjectile.uasset` 并赋给 `MeshComponent`；Blender 脚本只是离线制作 `.uasset` 的工具。

重跑一遍（改了脚本/想换配色时）：

```powershell
$blender = "D:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
$uecmd   = "D:\Program Files\UE_4.27\Engine\Binaries\Win64\UE4Editor-Cmd.exe"
$proj    = "E:\UE_PROJECTS\UE_Demo\demo.uproject"

& $blender --background --factory-startup --python "E:\UE_PROJECTS\UE_Demo\ArtSource\Blender\make_training_dummy.py"
& $uecmd $proj -run=pythonscript -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_to_ue.py', encoding='utf-8').read())" -unattended -nosplash -nullrhi -nopause

& $blender --background --factory-startup --python "E:\UE_PROJECTS\UE_Demo\ArtSource\Blender\make_enemy_projectile.py"
& $uecmd $proj -run=pythonscript -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_projectile_to_ue.py', encoding='utf-8').read())" -unattended -nosplash -nullrhi -nopause
```

只要记住 3 条约定，模型和代码就能对上：

1. **正面/弹头朝 Blender `+X`**：用 `axis_forward="-Y", axis_up="Z"` 导出时 Blender `+X → UE +X`；而 Actor 的 `+X` 就是 `SetActorRotation`/`Direction.Rotation()` 的朝向，所以木桩正面和弹头都会自然对着玩家。
2. **Blender 用米、UE 用厘米**：`apply_unit_scale=True` 自动换算，代码里不再缩放网格。
3. **原点位置写进代码约定**：木桩原点必须在脚底（贴地摆放），子弹原点在弹体中心（和碰撞球同心）。
4. 材质不在 FBX 里，导入脚本会在 `Materials/` 下建简单材质并按槽名绑定（子弹的橙色发光弹头靠 UE 材质里连 `MP_EMISSIVE_COLOR`，FBX 不携带自发光）。

---

## 6. 编译与验证

```powershell
& "F:\Program Files\Epic Games\UE_4.27\Engine\Build\BatchFiles\Build.bat" demoEditor Win64 Development "E:\UE_PROJECTS\demo\demo.uproject" -waitmutex
```

- 增删过 `UPROPERTY` 成员（本篇删掉了 `FireRange`、`InitialFireDelay`、`GlowLight`、`LifeSeconds`）**必须重启编辑器**，热重载/实时编码在这种改动上不可靠。
- 编辑器开着时链接会被 `UE4Editor-demo*.dll` 占用，报 `Unable to delete hot-reload file` 或 `Cannot open ... dll`：先关编辑器再编译。

编辑器里看：打开 `Content/NewMap` 点 Play → 前方出现 3 个木色木桩（圆木身体、斜伸手臂、红白胸口靶心）→ 1 秒后开始有橙色发光弹头的飞弹飞来 → 每命中一发血条 -10% → 站着不动约 12 秒死亡退出。左右移动（A/D）能躲开，因为子弹是直线飞行的实体。

> 3 个木桩每 3 秒**同帧齐射**，所以每轮最多同时吃 3 发 = 30 点伤害；实际远处那个常被树挡下，日志里通常是近处两个木桩各命中一发。

不想开编辑器也能验证整条逻辑链：

```powershell
$log = "$env:TEMP\demo_smoke.log"
$argList = @(
    "E:\UE_PROJECTS\demo\demo.uproject",
    "/Game/NewMap",
    "-game", "-nullrhi", "-nosound", "-unattended", "-log",
    "-abslog=$log"
)
$p = Start-Process -FilePath "F:\Program Files\Epic Games\UE_4.27\Engine\Binaries\Win64\UE4Editor.exe" -ArgumentList $argList -PassThru
$p.WaitForExit(90000) | Out-Null
Select-String -Path $log -Pattern '\[Combat\]|\[Health\]' | ForEach-Object { $_.Line }
```

改成 `UProjectileMovementComponent` 后的实测输出（编译通过；进程退出码 0，约 12 秒死亡并自动退出）：

```text
[Combat] Spawned 3 dummy targets around player
[Health] ... took 10.0 damage from MyDummyTarget_1 -> 90.0/100.0
[Health] ... took 10.0 damage from MyDummyTarget_0 -> 80.0/100.0
...（每发 -10，共 10 发；两个近处木桩每轮各命中一发）
[Health] ... took 10.0 damage from MyDummyTarget_1 -> 10.0/100.0
[Health] ... took 10.0 damage from MyDummyTarget_0 -> 0.0/100.0
[Combat] Player killed by MyDummyTarget_0
```

---

## 7. 常见坑

1. **子弹一出生就消失** → 木桩 `BlockAll` 挡住了自己。解决：`Launch` 里 `IgnoreActorWhenMoving(InInstigator, true)`，并把生成点沿射击方向前移 80cm（大于木桩最向前伸出的 64cm）。
2. **子弹穿过人/墙** → `bSweepCollision` 被关掉、`UpdatedComponent` 没指向 `CollisionSphere`，或碰撞球对 `Pawn` / `WorldStatic` 没设成 `Block`。
3. **子弹不动** → `Launch` 里忘了写 `ProjectileMovement->Velocity = Direction * InSpeed`；或把 `InitialSpeed` 设成大于 0，它会覆盖 `Velocity` 的大小（本项目把 `InitialSpeed` 保持为 0，只写 `Velocity`）。
4. **命中了但不掉血 / 不销毁** → 忘了在 `BeginPlay` 里 `OnProjectileStop.AddDynamic(...)`；或者把 `bShouldBounce` 设成了 `true`，第一次碰撞只会反弹而不会触发 Stop。扣血仍要 `Implements<UMyDamageable>()` + `Execute_ApplyDamage`。
5. **木桩悬空/陷地** → 本篇直接用玩家脚底高度当基准，森林地形起伏处会有点悬空。要贴地就加一条向下的 `LineTraceSingleByChannel(ECC_WorldStatic)` 取命中点 Z（见小练习 1）。
6. **木桩没生成 / 子弹没生成** → 默认生成碰撞检测会因与地形重叠而拒绝生成，`SpawnCollisionHandlingOverride = AlwaysSpawn`。
7. **看不到模型，还是灰白方块/小球** → 编辑器没重启加载新 DLL，或 `ConstructorHelpers` 的资产路径不对（`Content/...` 对应 `/Game/...`，子弹应为 `/Game/Meshes/EnemyProjectile/SM_EnemyProjectile.SM_EnemyProjectile`）。
8. **`ConstructorHelpers::FObjectFinder` 没写 `static`** → 每次构造都重新查资产；它只应出现在构造函数里。
9. **改了 C++ 类成员但编辑器里没生效** → 需要重启编辑器（不要指望热重载处理组件增删）。

---

## 8. 小练习

1. **贴地摆放**：把 `SpawnDummyTargets` 里的 `FootZ` 换成一次向下射线命中的地面高度，木桩就不会悬空了（约 8 行代码）。
2. **让木桩也能被打死**：给 `AMyDummyTarget` 加 `UMyHealthComponent` 并实现 `IMyDamageable`，然后 `OnDeath` 里 `Destroy()`。因为子弹只认接口，玩家以后发射的子弹会自动对木桩生效。
3. **错开齐射**：现在 3 个木桩同一时刻开火。在 `BeginPlay` 的首次延迟里加一点随机：`1.0f + FMath::FRand() * FireInterval * 0.5f`。
4. **换子弹外观**：只改 `ArtSource/Blender/make_enemy_projectile.py` 里的半径/长度/颜色，重跑脚本导入，代码一行都不用动。
5. **体验抛射与反弹**：把构造函数的 `ProjectileGravityScale` 改成 `1.0f` 看子弹下坠；再把 `bShouldBounce` 改成 `true` 并绑定 `OnProjectileBounce`，理解 `Bounce` 与 `Stop` 的区别。
6. **试试其它发射方式**：读 [教程 04](04_ProjectileLaunchMethods.md)，实现一个 Hitscan 或物理冲量版本，比较手感和性能。

---

## 9. 扩展学习：子弹发射的其它方式

当前项目选用 `UProjectileMovementComponent`，但真实项目里会根据武器类型选择不同方案。下表是速览，完整原理和可参考的代码在 [04 子弹发射的其它方式](04_ProjectileLaunchMethods.md)：

| 方式 | 核心做法 | 适合 |
|---|---|---|
| `UProjectileMovementComponent`（本项目） | 给组件设置 `Velocity`，`OnProjectileStop` 回调处理命中 | 直线飞弹、火箭、可配置重力/反弹/追踪 |
| 手动 `Tick` + 扫掠 | `Tick` 里 `AddActorWorldOffset(..., true, &Hit)` | 学习原理、完全自定义移动 |
| 物理模拟 + 冲量/速度 | 碰撞球开启 `SimulatePhysics`，`SetPhysicsLinearVelocity` / `AddImpulse` | 手雷、可推倒的场景物、受爆炸影响的弹体 |
| Hitscan 射线 | `LineTraceSingleByChannel` 或 `SweepSingleByChannel`，瞬间出结果 | 步枪/机枪/霰弹枪、无需飞行时间的子弹 |
| 对象池 / 管理器 | 预先创建并复用子弹，或用一个管理器批量更新、只做渲染 | 弹幕游戏、大量子弹、性能敏感场景 |
| 追踪 / 曲线弹 | `HomingTargetComponent` + `HomingAccelerationMagnitude`，或手动 `VInterpTo` | 导弹、法术弹、曲线轨迹 |

---

## 附：这版砍掉了什么（以及为什么）

| 被删掉的东西 | 原来的作用 | 为什么可以删 |
|---|---|---|
| `FireRange` 射程判断 | 玩家跑远就停火 | 子弹 6 秒存活 / 1500cm/s，天然最多飞 90m；教学链路不需要 |
| `InitialFireDelay` + 随机错峰 | 3 个木桩不齐射 | 只是观感优化，代码里多一个参数和一行随机 |
| 向下贴地射线 + `PlayerStart` 兜底 | 起伏地形摆放更稳、没角色时也能生成 | 关卡里玩家角色一定存在且地面大致水平，先用最简单的“玩家脚底高度” |
| 红色点光源 `GlowLight` | 森林里看清弹道 | 换成 Blender 模型后弹头本身是自发光材质 |
| `LifeSeconds` 参数 | 超时回收 | 改成 `SetLifeSpan(6.0f)` 一行，少一个成员 |
