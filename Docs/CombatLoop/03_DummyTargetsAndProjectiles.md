# 战斗循环教程 03：训练木桩、定时发射子弹与玩家受伤流程

> 承接教程：[02_PlayerControllerHealthUI.md](02_PlayerControllerHealthUI.md)
> 引擎版本：Unreal Engine 4.27
> 模块：`demo`（`demoEditor` 目标）
> 相关文件：
> - `Source/demo/MyDummyTarget.h`
> - `Source/demo/MyDummyTarget.cpp`
> - `Source/demo/MyEnemyProjectile.h`
> - `Source/demo/MyEnemyProjectile.cpp`
> - `Source/demo/demoGameModeBase.h`
> - `Source/demo/demoGameModeBase.cpp`
> - `Source/demo/MyBaseCharacter.h` / `.cpp`（已有 `IMyDamageable` 实现与 `UMyHealthComponent`）
> - `Source/demo/MyPlayerController.h` / `.cpp`（教程 02：血条 UI 与死亡退出）
> - `ArtSource/Blender/make_training_dummy.py`（Blender 5.2 脚本：程序化建模并导出 `SM_TrainingDummy.fbx` / `TrainingDummy.blend`）
> - `ArtSource/Blender/import_to_ue.py`（UE 4.27 Python 脚本：导入木桩 FBX、创建并绑定木色材质）
> - `ArtSource/Blender/make_enemy_projectile.py`（Blender 5.2 脚本：程序化建模并导出 `SM_EnemyProjectile.fbx` / `EnemyProjectile.blend`）
> - `ArtSource/Blender/import_projectile_to_ue.py`（UE 4.27 Python 脚本：导入子弹 FBX、创建并绑定子弹材质）
> - `Content/Meshes/TrainingDummy/`（木桩静态网格 `SM_TrainingDummy` 与 6 个材质）
> - `Content/Meshes/EnemyProjectile/`（子弹静态网格 `SM_EnemyProjectile` 与 4 个材质）

## 目录

- [1. 本节目标与整体结构](#1-本节目标与整体结构)
- [2. 为什么拆成三个类](#2-为什么拆成三个类)
- [3. `MyEnemyProjectile`：会飞的伤害](#3-myeneryprojectile会飞的伤害)
- [4. `MyDummyTarget`：定时开火的木桩](#4-mydummytarget定时开火的木桩)
- [5. `AdemoGameModeBase`：关卡开始时自动摆木桩](#5-ademogamebase关卡开始时自动摆木桩)
- [6. 完整流程串讲](#6-完整流程串讲)
- [7. 编译与编辑器内验证](#7-编译与编辑器内验证)
- [8. 完整代码（关键部分）](#8-完整代码关键部分)
- [9. 常见坑清单](#9-常见坑清单)
- [10. 小练习](#10-小练习)
- [11. 下一步](#11-下一步)

---

## 1. 本节目标与整体结构

教程 01 让角色“能受伤”，教程 02 让玩家控制器“把血量画到 UI 上、死亡后退出游戏”。但到目前为止，游戏中没有任何东西会主动攻击玩家——只能靠测试代码手动调用 `ApplyDamage`。本节补上这一环：

1. 添加一个会**定时朝玩家发射子弹**的训练木桩 `AMyDummyTarget`；
2. 添加一个**飞行、碰撞、命中后调用 `IMyDamageable` 扣血**的子弹 `AMyEnemyProjectile`；
3. 在 `AdemoGameModeBase::BeginPlay` 里自动在玩家周围摆放 4 个木桩，并让它们贴着地面；
4. 玩家被命中 → 血条下降 → 血条归零 → `OnDeath` 触发 → 退出游戏（沿用教程 02 的成果）。

> 本节题目里的“间隙”按“间隔”理解：每个木桩按固定开火间隔发射子弹，多个木桩之间把首次开火时间随机错开，避免齐射。

完成后的完整调用链：

```text
AdemoGameModeBase::BeginPlay()
   └─ SpawnDummyTargets()                     在玩家前方扇形区生成 4 个 AMyDummyTarget
          ▼
AMyDummyTarget::BeginPlay()
   └─ SetTimer(FireTimerHandle, FireAtPlayer, FireInterval, true, FirstDelay)
          │  （每 3 秒触发一次，首次延迟 0.8 ~ 2.3 秒随机错开）
          ▼
AMyDummyTarget::FireAtPlayer()
   ├─ 读取 0 号玩家 Pawn（AMyBaseCharacter），检查死亡 / 射程
   ├─ 计算从炮口指向玩家胶囊体中心的方向
   └─ SpawnActor<AMyEnemyProjectile>() → Bullet->Launch(Direction, Speed, Damage, this)
          ▼
AMyEnemyProjectile::Tick(DeltaSeconds)
   └─ AddActorWorldOffset(Velocity * DeltaSeconds, /*bSweep=*/true, &Hit)
          ├─ 撞到 WorldStatic → 直接 Destroy()
          └─ 撞到实现了 IMyDamageable 的 Actor（玩家）
                 └─ IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator)
                        ▼
                   AMyBaseCharacter::ApplyDamage_Implementation()
                        ▼
                   UMyHealthComponent::ApplyDamage()
                        ├─ OnHealthChanged → AMyPlayerController::OnHealthChanged → UI 血条下降
                        └─ 血量第一次降到 0 → OnDeath → AMyPlayerController::OnDeath → QuitGame 退出
```

三种角色各管一件事：

| 类 | 类型 | 职责 |
|---|---|---|
| `AMyDummyTarget` | 关卡里的 `AActor` | 静止靶子 + 定时器：按间隔决定“何时、朝哪、生成什么子弹” |
| `AMyEnemyProjectile` | 运行时生成的 `AActor` | 飞行体：负责“飞到哪、撞到谁、造成多少伤害、何时销毁” |
| `AdemoGameModeBase` | 游戏规则类 | 关卡开始时在玩家周围摆好木桩（相当于“关卡导演”） |

---

## 2. 为什么拆成三个类

一个很直接的想法是把“子弹飞行”也写进 `AMyDummyTarget::Tick` 里，或者让木桩直接用 `LineTraceSingleByChannel` 瞬间命中玩家。拆成三个类的原因：

1. **职责单一**：木桩管开火节奏，子弹管飞行与碰撞，GameMode 管关卡开局布置。以后给玩家加子弹、给木桩加血量时，互不牵连。
2. **子弹是独立的 Actor**：能被看见（球体 + 红色点光源）、能真实飞行、会被树/石头挡住、玩家可以走位躲开。用 `LineTrace` 秒命中就失去了躲避空间。
3. **只依赖接口**：子弹只认 `IMyDamageable`（教程 01），不 `Cast<AMyBaseCharacter>`。以后木桩之间误伤、或子弹打到可破坏物，只要对方实现了接口就自动生效。
4. **方便复用与替换**：`ProjectileClass` 是 `TSubclassOf<AMyEnemyProjectile>`，以后可以在蓝图子类里换成火焰弹/冰冻弹；`AMyDummyTarget` 也可以直接拖进关卡手动摆放。

> 注意：`AMyDummyTarget` 和 `AMyEnemyProjectile` 是纯 C++ 类，没有对应的蓝图资产。它们由 GameMode 在运行时 `SpawnActor` 出来，不需要在 Content Browser 里创建蓝图也能工作。

---

## 3. `MyEnemyProjectile`：会飞的伤害

### 3.1 头文件：组件与可调参数

`Source/demo/MyEnemyProjectile.h` 的关键声明：

```cpp
UCLASS()
class DEMO_API AMyEnemyProjectile : public AActor
{
	GENERATED_BODY()

public:
	AMyEnemyProjectile();

	/** 赋予初速度与伤害，并记录伤害来源（木桩）。由生成者在 SpawnActor 之后调用。 */
	void Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator);

	virtual void Tick(float DeltaSeconds) override;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	USphereComponent* CollisionSphere;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UStaticMeshComponent* MeshComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	UPointLightComponent* GlowLight;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Projectile", meta = (ClampMin = "0.5"))
	float LifeSeconds;

private:
	FVector Velocity;                          // 当前飞行速度向量（cm/s）
	float Damage;                              // 命中后造成的伤害值
	TWeakObjectPtr<AActor> DamageInstigator;   // 伤害来源（木桩），弱引用不阻止其销毁
	bool bLaunched;                            // 是否已经调用过 Launch
};
```

几个细节：

- **`USphereComponent` 当根组件**：它负责碰撞检测，`MeshComponent` 只是视觉网格（飞弹模型）且关闭碰撞（`NoCollision`），避免“一个球两层碰撞”。
- **`DamageInstigator` 用 `TWeakObjectPtr`**：子弹只记录“是谁打的我”，不需要拥有木桩，也不应该阻止木桩被销毁。
- **`bLaunched` 标志**：`SpawnActor` 之后、`Launch` 之前可能会先跑一帧 `Tick`，此时 `Velocity` 为零，直接返回。
- **`TWeakObjectPtr` 放在 private 且不加 `UPROPERTY`**：它不是 UObject 派生类型成员，弱引用本身不需要反射；`UPROPERTY` 指针成员才需要。

### 3.2 构造函数：碰撞只挡 Pawn 和静态场景

```cpp
CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
CollisionSphere->InitSphereRadius(15.0f);
CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
CollisionSphere->SetGenerateOverlapEvents(false);
RootComponent = CollisionSphere;
```

14 个碰撞通道先全部设为 `Ignore`，再只打开两个：

| 通道 | 响应 | 原因 |
|---|---|---|
| `ECC_Pawn` | `Block` | 命中玩家角色胶囊体（Controller 的 `PlayerCameraManager` 不参与碰撞） |
| `ECC_WorldStatic` | `Block` | 命中地面、石头、树干等静态物体后消失，不会穿墙 |

这里用 `Block` + 手动扫掠，而不是 `Overlap` 事件：`AddActorWorldOffset(..., bSweep=true, &Hit)` 会返回本帧路径上的阻挡命中，高速子弹也不会因为一帧位移过大而“穿过”薄墙。

视觉与灯光：

```cpp
// 视觉模型：Blender 制作的飞弹网格（深铁弹体 + 黄铜箍环 + 赤红尾翼 + 橙色发光弹头/尾焰）。
// 弹头朝 +X（与 Actor 朝向/飞行方向一致），原点在弹体中心，长约 34cm、宽约 18cm，无需缩放。
// 由 ArtSource/Blender/make_enemy_projectile.py 生成、import_projectile_to_ue.py 导入。
MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
MeshComponent->SetupAttachment(CollisionSphere);
MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

static ConstructorHelpers::FObjectFinder<UStaticMesh> BulletMesh(TEXT("/Game/Meshes/EnemyProjectile/SM_EnemyProjectile.SM_EnemyProjectile"));
if (BulletMesh.Succeeded())
{
	MeshComponent->SetStaticMesh(BulletMesh.Object);
}
```

**子弹模型**（最初用 `/Engine/BasicShapes/Sphere` 缩放成 18cm 的小球，后来换成了 Blender 制作并导入 UE 的 `SM_EnemyProjectile`，位于 `Content/Meshes/EnemyProjectile/`）：

| 部件 | 说明 | 材质槽 |
|---|---|---|
| 弹体 | 沿 X 轴的圆柱，半径 5cm，X 从 -9cm 到 +3cm | `Bullet_Body`（深铁色，金属度 0.85） |
| 弹头 | 发光圆锥，底半径 5cm 收到尖端 X=+15cm | `Bullet_Glow`（橙色自发光，UE 材质 Emissive = `(14.0, 2.2, 0.35)`） |
| 尾部喷口 | 圆台，从半径 5cm 收到半径 2.6cm（X -9cm → -15cm） | `Bullet_Body` |
| 箍环 ×2 | 弹头根部 X=+1.8cm、弹体尾部 X=-7.8cm 各一圈圆环 | `Bullet_Trim`（黄铜色，金属度 0.92） |
| 尾焰光球 | 喷口后方露出的发光球，X 约 -19cm | `Bullet_Glow` |
| 尾翼 ×4 | 后掠梯形薄片，绕 X 轴 0°/90°/180°/270° 均布，外径约 9.2cm | `Bullet_Fin`（暗红色） |

- **坐标约定**：Blender 里弹头朝 `+X`、原点在弹体中心；用与木桩相同的导出参数（`axis_forward="-Y", axis_up="Z"`, `apply_unit_scale=True`）导出，FBX 导入 UE 后仍是 `+X` 为弹头方向、尺寸约 `X ∈ [-19, 15]`、`Y/Z ∈ [-9.2, 9.2]`（cm）。`FireAtPlayer` 生成子弹时传入的旋转是 `Direction.Rotation()`，Actor 的 `+X` 正好指向飞行方向，所以弹头始终朝前。
- **不需要缩放**：模型本身已是厘米级真实尺寸（约 34cm 长），组件保持 `RelativeScale3D = (1,1,1)`；旧代码里的 `SetRelativeScale3D(FVector(0.18f))` 已删除。
- **碰撞与视觉分离**：视觉网格关闭碰撞（`NoCollision`），命中判定完全由根组件 `CollisionSphere`（半径 15cm）负责；弹体长 34cm 略长于碰撞球直径，但子弹速度快、目标大，实际命中判定以球体扫掠为准。
- **重新生成 / 重新导入**（与木桩相同的流程，`demo.uproject` 已启用 Python 插件）：

```powershell
& "D:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --factory-startup `
    --python "E:\UE_PROJECTS\UE_Demo\ArtSource\Blender\make_enemy_projectile.py"
& "D:\UE_PROJECTS\UE_4.27\Engine\Binaries\Win64\UE4Editor-Cmd.exe" "E:\UE_PROJECTS\UE_Demo\demo.uproject" `
    -run=pythonscript -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_projectile_to_ue.py', encoding='utf-8').read())" `
    -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput
```

- 灯光仍然保留：

```cpp
GlowLight->SetLightColor(FLinearColor(1.0f, 0.12f, 0.05f));
GlowLight->SetIntensity(1200.0f);
GlowLight->SetAttenuationRadius(220.0f);
GlowLight->SetCastShadows(false);
```

> 森林场景比较暗，小飞弹很容易看不清，所以保留不投影的红色点光源，配合自发光弹头/尾焰；`SetCastShadows(false)` 避免额外阴影开销。

### 3.3 `Launch`：赋予速度并忽略发射者

```cpp
void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	Velocity = Direction.GetSafeNormal() * InSpeed;
	Damage = InDamage;
	DamageInstigator = InInstigator;
	bLaunched = true;

	// 忽略发射者（木桩）自身，避免刚生成就扫掠撞到木桩模型
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 超时回收兜底
	SetLifeSpan(LifeSeconds);
}
```

- `Direction.GetSafeNormal()`：即使传入零向量也不会得到 `NaN`，而是零向量（随后 `Tick` 直接返回）。
- `IgnoreActorWhenMoving(InInstigator, true)`：**必须加**。木桩本身由三个 `BlockAll` 的静态网格组成，子弹不忽略发射者的话会在出膛瞬间撞在木桩自己身上并 `Destroy()`。UE 4.27 的接口名是 `IgnoreActorWhenMoving(Actor, bool)`，不要凭记忆写成别的名字（编译器会直接报 `C2039`）。
- `SetLifeSpan(LifeSeconds)`（默认 6 秒）：飞出场外或什么都没撞到时由引擎自动销毁，避免 Actor 永久残留。

### 3.4 `Tick`：扫掠位移与命中处理

```cpp
void AMyEnemyProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bLaunched || Velocity.IsNearlyZero())
	{
		return;
	}

	// 带扫掠的位移：本帧移动路径上碰到阻挡物会停在撞击点并返回 Hit
	FHitResult Hit;
	AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit);

	if (Hit.bBlockingHit)
	{
		AActor* HitActor = Hit.GetActor();
		// 只有实现了“可受伤”接口的目标才扣血（玩家角色 AMyBaseCharacter 实现了 IMyDamageable）
		if (HitActor && HitActor->Implements<UMyDamageable>())
		{
			IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
		}
		Destroy();
	}
}
```

- `AddActorWorldOffset` 的第三个参数 `bSweep = true` 才会填充 `Hit`；不扫掠的话只会瞬移，撞到什么都检测不到。
- `HitActor->Implements<UMyDamageable>()` 内部是 `GetClass()->ImplementsInterface(UMyDamageable::StaticClass())`，比 `Cast<AMyBaseCharacter>` 更通用。
- `IMyDamageable::Execute_ApplyDamage(...)`：教程 01 强调过，`BlueprintNativeEvent` 的接口函数必须通过生成的 `Execute_` 静态函数调用；对蓝图子类，它会进入蓝图事件图；对原生子类（`AMyBaseCharacter`），它调用 `ApplyDamage_Implementation`。
- 无论命中什么（玩家或石头），子弹命中后都 `Destroy()`（在 `Tick` 里调 `Destroy()` 是安全的，Actor 会在本帧末尾销毁）。

---

## 4. `AMyDummyTarget`：定时开火的木桩

### 4.1 木桩模型：Blender 制作的静态网格

项目最初用 `/Engine/BasicShapes` 的 `Cylinder` + `Cube` 拼木人，后来换成了 Blender 程序化建模导出的静态网格 `SM_TrainingDummy`（位于 `Content/Meshes/TrainingDummy/`）。现在构造函数只创建一个网格组件：

```cpp
// 根组件：Actor 原点固定在木桩底部，方便按地面坐标摆放
RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
RootComponent = RootScene;

// 训练木桩静态网格：由 ArtSource/Blender/make_training_dummy.py 生成并经 import_to_ue.py 导入。
// 模型原点在脚底、正面朝 +X（与 Actor 前方一致），高约 175cm，宽约 105cm。
// 使用复杂碰撞作为简单碰撞（默认），BlockAll 下可被子弹扫掠命中、阻挡移动与射线。
static ConstructorHelpers::FObjectFinder<UStaticMesh> DummyMeshAsset(TEXT("/Game/Meshes/TrainingDummy/SM_TrainingDummy.SM_TrainingDummy"));

DummyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DummyMesh"));
DummyMesh->SetupAttachment(RootScene);
DummyMesh->SetCollisionProfileName(TEXT("BlockAll"));
if (DummyMeshAsset.Succeeded())
{
	DummyMesh->SetStaticMesh(DummyMeshAsset.Object);
}

// 子弹生成点：木桩胸口靶心高度（模型靶心中心约 104cm）
Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
Muzzle->SetupAttachment(RootScene);
Muzzle->SetRelativeLocation(FVector(0.0f, 0.0f, 105.0f));
```

**模型长什么样**（`ArtSource/Blender/make_training_dummy.py` 程序化生成，可改参数重跑）：

| 部件 | 说明 | 材质槽 |
|---|---|---|
| 底座 | 两层圆木盘（半径 34cm / 23cm），上面 4 颗铁钉 | `Dummy_WoodDark` / `Dummy_WoodBody` / `Dummy_Iron` |
| 躯干 | 下粗上细的锥形圆木（半径 15→12cm），从 Z=12cm 到 Z=148cm | `Dummy_WoodBody` |
| 手臂 | 左右两根圆木棍，从躯干 Z=118cm 斜向前方伸出（露出 48cm，半径 5.5cm） | `Dummy_WoodLight` |
| 腿桩 | 躯干 Z=56cm 向前下方伸出的一根圆木棍（露出 50cm，半径 6cm） | `Dummy_WoodLight` |
| 头部 | 圆木（半径 13.5cm，高 22cm，中心 Z=159cm）+ 顶部深色小木球 | `Dummy_WoodLight` / `Dummy_WoodDark` |
| 麻绳 | 腰部一圈、颈部两圈，像绑扎木人的麻绳 | `Dummy_Rope` |
| 红头带 | 头部一圈红带（torus） | `Dummy_TargetRed` |
| 胸口靶心 | 贴在躯干正面 (+X) 的红-米白-红三层圆片，中心约 X=14cm、Z=104cm，半径 8.8cm | `Dummy_TargetRed` / `Dummy_Rope` |
| 铁钉/铆钉 | 躯干正面 Z=132cm、Z=86cm 各一颗小铁球 | `Dummy_Iron` |

导入 UE 后的实测包围盒（`get_bounds`）：`X ∈ [-34, 64.2]`、`Y ∈ [-52.2, 52.2]`、`Z ∈ [0, 175.4]`（单位 cm），也就是**原点在脚底、正面 +X 比背面多伸出约 30cm（腿桩）、高约 1.75m、宽约 1.05m**。

坐标约定与导出（踩过的坑）：

- **Blender 建模时** Z 向上、木桩正面朝 `+Y`；**导出 FBX 前绕 Z 轴旋转 -90°**，把正面转到 Blender `+X`。用 `axis_forward="-Y", axis_up="Z"` 导出后，Blender `+X → UE +X`、`Blender +Y → UE -Y`。第一次没转时导入 UE 后正面落在 `-Y`，而 `FireAtPlayer` 里 `SetActorRotation` 是让 Actor 的 `+X` 指向玩家，结果靶心/腿桩背对玩家——所以“模型正面必须对齐 UE 的 +X”。
- **单位**：Blender 场景单位是米，`apply_unit_scale=True` 导出后 UE 里自动是厘米（1.75m → 175.4cm），无需在组件上缩放。
- **材质**：FBX 只导出材质槽名；导入脚本里 `import_materials=False`，改用 `MaterialFactoryNew` + `MaterialEditingLibrary` 创建 6 个 `Constant3Vector(BaseColor)` + `Constant(Roughness)` 的简单材质，再通过 `mesh.set_material(i, mat)` 绑定并按槽名保存到 `Content/Meshes/TrainingDummy/Materials/`。`Dummy_Iron` 额外接 `Constant(Metallic)=0.85`。
- **碰撞**：不依赖自动生成的简单碰撞（4.27 的 FBX 自动碰撞对多部件合并网格经常生成 0 个凸包），直接用静态网格默认的复杂碰撞（`bUseComplexAsSimpleCollision=true`）：`BlockAll` 下玩家的子弹扫掠（`AddActorWorldOffset(..., true, &Hit)`）和移动阻挡都按三角面命中；`-game -nullrhi` 冒烟测试已确认 10 发命中扣血正常。

重新生成 / 重新导入的命令（`demo.uproject` 里已启用 `PythonScriptPlugin` 和 `EditorScriptingUtilities` 两个编辑器插件）：

```powershell
# 1) 重新建模并导出 FBX / .blend / 预览图
& "D:\Program Files\Blender Foundation\Blender 5.2\blender.exe" --background --factory-startup `
    --python "E:\UE_PROJECTS\UE_Demo\ArtSource\Blender\make_training_dummy.py"
# 2) 重新导入 UE、重建材质并绑定（命令行的 -script 参数建议用 exec(open(...)) 形式，见 import_to_ue.py 顶部注释）
& "D:\Program Files\UE_4.27\Engine\Binaries\Win64\UE4Editor-Cmd.exe" "E:\UE_PROJECTS\UE_Demo\demo.uproject" `
    -run=pythonscript -script="exec(open('E:/UE_PROJECTS/UE_Demo/ArtSource/Blender/import_to_ue.py', encoding='utf-8').read())" `
    -unattended -nosplash -nullrhi -nopause -stdout -FullStdOutLogOutput
```

要点：

- **`ConstructorHelpers::FObjectFinder` 必须是 `static`**：它只在类首次构造时加载一次；写成局部变量每次 `new` 都会去查找资产。引用的 `/Game/...` 资产必须在模块加载（编辑器启动 / 打包）时存在，否则日志会报 `Failed to find object` 且组件没有网格。
- **根组件不是网格，而是空 `USceneComponent`**：Actor 原点 = 木桩脚底，GameMode 只需要把原点放在地面命中点，不用再补偿半高。
- **碰撞**：`DummyMesh` 是 `BlockAll`，木桩是实体（玩家会被挡住、玩家以后若发射子弹也能打到它）；但木桩也会挡住自己发射的子弹，因此子弹必须 `IgnoreActorWhenMoving(this, true)`（见 3.3），并且生成点沿射击方向前移 80cm。
- **模型换新后不再有缩放/位移补偿**：网格已在 Blender 里摆好，组件保持 `RelativeLocation=(0,0,0)`、`RelativeScale3D=(1,1,1)`；以后改模型只需要改 Blender 脚本重导出，不用改 C++。箭头式默认 `Muzzle` 也从 `Z=115` 微调到了 `Z=105`（对齐胸口靶心）。

### 4.2 可调参数

```cpp
// 默认战斗参数：每 3 秒打一发 10 点伤害的子弹，初速 1500cm/s，射程 35m
FireInterval = 3.0f;
InitialFireDelay = 0.8f;
BulletDamage = 10.0f;
BulletSpeed = 1500.0f;
FireRange = 3500.0f;
ProjectileClass = AMyEnemyProjectile::StaticClass();
```

这些成员都标了 `EditAnywhere`，以后做蓝图子类（比如“近距离速射木桩”“远距离狙击木桩”）时可以直接在 Class Defaults 的 `Dummy|Combat` 分类里改，不用动 C++。

数值直觉：

- 玩家默认 `MaxHealth = 100`，每发 `10` 点伤害 → 需要命中 10 发致死；
- 4 个木桩、每个 3 秒一发 → 如果全部命中，平均约 7.5 秒击杀；玩家移动/躲避可以存活更久；
- 子弹速度 `1500 cm/s`，距离 8~13 米时需要飞 0.5~0.9 秒，有足够的反应时间。

### 4.3 `BeginPlay`：启动循环定时器并错开首轮

```cpp
void AMyDummyTarget::BeginPlay()
{
	Super::BeginPlay();

	// 启动循环定时器：FirstDelay 之后第一次开火，之后每 FireInterval 秒一次
	if (FireInterval > 0.0f && !GetWorldTimerManager().IsTimerActive(FireTimerHandle))
	{
		// 首次延迟 = 初始延迟 + [0, 0.5 * FireInterval] 的随机量，让多个木桩错开开火
		const float FirstDelay = FMath::Max(0.05f, InitialFireDelay) + FMath::FRand() * FireInterval * 0.5f;
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AMyDummyTarget::FireAtPlayer, FireInterval, true, FirstDelay);
	}
}
```

`SetTimer` 的参数含义：`句柄、对象、成员函数、间隔秒数、是否循环、首次延迟`。

- 4 个木桩的 `FirstDelay` 都在 `0.8 ~ 2.3s` 之间随机，之后各自每 3 秒开火一次，因此开火时刻自然错开，不会变成“四连齐射”；
- 定时器回调 `FireAtPlayer` 是普通成员函数，不需要 `UFUNCTION`（不是委托绑定）；
- `FireTimerHandle` 是 `UPROPERTY` 吗？不需要，`FTimerHandle` 不是 UObject 指针，`SetTimer` 与 `ClearTimer` 用同一个句柄即可。Actor 销毁时 `FTimerManager` 会自动让指向它的定时器失效。

### 4.4 `FireAtPlayer`：找目标、判距离、生成子弹

```cpp
void AMyDummyTarget::FireAtPlayer()
{
	if (!ProjectileClass)
	{
		return;
	}

	// 只针对 0 号本地玩家；GetPlayerPawn 返回当前被附身的 Pawn（BP_MyBaseCharacter）
	AMyBaseCharacter* PlayerChar = Cast<AMyBaseCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!PlayerChar)
	{
		return;
	}

	// 玩家已死亡就不再浪费子弹（死亡后生命组件会忽略治疗与伤害，没必要继续射击）
	if (UMyHealthComponent* PlayerHealth = PlayerChar->GetHealthComponent())
	{
		if (PlayerHealth->IsDead())
		{
			return;
		}
	}

	// 子弹从胸口炮口位置射向玩家角色胶囊体中心（大致是胸口高度）
	const FVector MuzzleLocation = Muzzle ? Muzzle->GetComponentLocation() : GetActorLocation() + FVector(0.0f, 0.0f, 105.0f);
	const FVector TargetLocation = PlayerChar->GetActorLocation();
	const FVector ToPlayer = TargetLocation - MuzzleLocation;

	// 距离检查：超出射程不开火
	if (ToPlayer.SizeSquared() > FMath::Square(FireRange))
	{
		return;
	}

	const FVector Direction = ToPlayer.GetSafeNormal();
	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));

	// 炮口在木桩身体中心，子弹再沿射击方向前移 80cm 生成，避免一出生就贴在木桩模型内部
	const FVector SpawnLocation = MuzzleLocation + Direction * 80.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AMyEnemyProjectile* Bullet = GetWorld()->SpawnActor<AMyEnemyProjectile>(ProjectileClass, SpawnLocation, Direction.Rotation(), SpawnParams);
	if (Bullet)
	{
		Bullet->Launch(Direction, BulletSpeed, BulletDamage, this);
	}
}
```

逐条解释：

1. **`UGameplayStatics::GetPlayerPawn(this, 0)`**：拿 0 号本地玩家当前附身的 Pawn；关卡里是 `BP_MyBaseCharacter`（父类 `AMyBaseCharacter`），所以 `Cast` 成功。单机 demo 只需要考虑 0 号玩家。
2. **死亡检查**：如果玩家已经死了，`ApplyDamage` 本来也会忽略，但这里提前返回可以少生成子弹。
3. **瞄准点**：玩家 Actor 的位置是胶囊体中心（约脚底 + 半高），和木桩胸口靶心 `Z = 105cm` 高度接近，弹道基本水平。
4. **`SizeSquared() > FMath::Square(FireRange)`**：比较平方避免开根号；玩家跑出 35 米后木桩停火，跑回来又会继续打（定时器一直在跑，只是回调提前返回）。
5. **`AlwaysSpawn`**：木桩的碰撞组件是 `BlockAll`，默认的生成碰撞检测可能因为与地形/树木重叠而放弃生成；子弹必须保证生成成功。
6. **子弹为什么前移 80cm**：`Muzzle` 在木桩轴线上（躯干中心），不偏移的话视觉上子弹从身体里冒出来；前移 80cm 大于模型正面最远的腿桩尖端（约 64cm）与横臂半宽（52cm），出膛就在模型外。即便没有偏移，`IgnoreActorWhenMoving` 也能保证不撞自己。
7. **`SpawnParams.Owner = this`**：标记子弹归属木桩，方便日志/调试；真正决定“伤害来源”的是 `Launch` 里的 `this`（存进 `DamageInstigator`，玩家死亡时 `OnDeath(Killer)` 收到的就是木桩）。

---

## 5. `AdemoGameModeBase`：关卡开始时自动摆木桩

不需要手动编辑 `.umap` 摆放木桩：`AdemoGameModeBase::BeginPlay` 里直接按玩家位置生成 4 个。

### 5.1 头文件

```cpp
UCLASS()
class DEMO_API AdemoGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	AdemoGameModeBase();

protected:
	// 关卡开始：在玩家周围生成训练木桩
	virtual void BeginPlay() override;

private:
	void SpawnDummyTargets();
};
```

### 5.2 为什么在 `BeginPlay` 时已经能拿到玩家 Pawn

`Config/DefaultEngine.ini` 的 `GlobalDefaultGameMode=/Script/demo.demoGameModeBase` 指定了本类；关卡里的 `BP_MyBaseCharacter` 设置了 `AutoPossess Player0`。

引擎启动顺序（简化）：

```text
LoadMap
  ├─ 所有 Actor 的 PreInitializeComponents
  │     └─ APawn::PreInitializeComponents 检测到 AutoPossessPlayer
  │           → PlayerController->Possess(Pawn)
  │           → AMyPlayerController::OnPossess 绑定生命值事件
  ├─ 所有 Actor 的 PostInitializeComponents
  └─ World::BeginPlay → GameMode::StartPlay → 所有 Actor 的 BeginPlay
        ├─ AdemoGameModeBase::BeginPlay → SpawnDummyTargets()
        │     UGameplayStatics::GetPlayerController(this, 0)->GetPawn() 已经有效
        ├─ AMyPlayerController::BeginPlay → 创建 bp_ui、同步初始血量
        └─ 各木桩 BeginPlay → 启动开火定时器
```

因此 `BeginPlay` 时 `PC->GetPawn()` 一般已经有值。为了稳健，代码里仍然保留了兜底：没有 Pawn 时用 `FindPlayerStart(PC)` 的位置；两者都没有就打印警告并跳过生成。

### 5.3 4 个木桩的摆放模式

```cpp
// 木桩相对玩家的水平偏移（X = 玩家前方，Y = 玩家右侧，单位 cm）。
// 4 个木桩摆在玩家前方扇形区域：近处左右各一个，远处左右各一个。
const FVector2D DummyOffsets[] = {
	FVector2D(700.0f, -450.0f),
	FVector2D(700.0f, 450.0f),
	FVector2D(1100.0f, -650.0f),
	FVector2D(1100.0f, 650.0f),
};
```

- 偏移定义在**玩家局部坐标系**（`X` 前方、`Y` 右侧），用 `YawRotation.RotateVector(...)` 旋到世界坐标，只取水平偏航（避免 PlayerStart 的俯仰/翻滚把木桩转到地下）；
- 距离：近处约 `√(700² + 450²) ≈ 832cm`，远处约 `√(1100² + 650²) ≈ 1278cm`，都在 35m 射程内（`FireRange = 3500`）；
- 摆在前方扇形而不是四面围死，是为了让玩家出生后一眼能看到木桩和弹道。

### 5.4 向下打射线贴合地形

```cpp
FVector SpawnLocation = Origin + YawRotation.RotateVector(FVector(Offset.X, Offset.Y, 0.0f));
SpawnLocation.Z = FallbackGroundZ;

// 起点取玩家高度上方 3 米，避免打到高处树冠；容差到下方 20 米
const FVector TraceStart(SpawnLocation.X, SpawnLocation.Y, Origin.Z + 300.0f);
const FVector TraceEnd(SpawnLocation.X, SpawnLocation.Y, Origin.Z - 2000.0f);
FHitResult GroundHit;
FCollisionQueryParams QueryParams(TEXT("SpawnDummyGroundTrace"), false, PlayerPawn);
if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
{
	SpawnLocation.Z = GroundHit.Location.Z;
}
```

- 森林地图地面有起伏：直接用玩家的 Z 会把木桩放在半空或埋进土里。从木桩 XY 位置的上方竖直向下 `LineTraceSingleByChannel(ECC_WorldStatic)`，命中点就是该处地面高度，直接作为木桩原点（脚底）。
- `FallbackGroundZ = Origin.Z - PlayerPawn->GetSimpleCollisionHalfHeight()`：玩家 Actor 原点是胶囊体中心（离脚底约 90cm），射线万一打空（例如站在地图边缘外），退回玩家脚底高度。
- `QueryParams` 忽略玩家自身，避免起点正好在玩家头顶时打到自己的胶囊/骨骼网格。
- 射线起点只比玩家高 3m，而不是从天上往下打，是为了减少打到大树树冠、木桩“站在树上”的概率。

### 5.5 生成并面向玩家

```cpp
const FRotator SpawnRotation(0.0f, (Origin - SpawnLocation).Rotation().Yaw, 0.0f);

FActorSpawnParameters SpawnParams;
SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

if (AMyDummyTarget* Dummy = World->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, SpawnRotation, SpawnParams))
{
	++SpawnedCount;
}
```

- 木桩是纯 C++ 类，直接 `SpawnActor<AMyDummyTarget>(Class, Location, Rotation, Params)`，不需要蓝图类，也不需要 `FTransform` 重载；
- `AlwaysSpawn` 的理由同上：避免地形/植被碰撞导致生成被跳过；
- 最后输出一条日志：`[Combat] Spawned 4 dummy targets around player`，方便在 Output Log / Saved/Logs 里确认生成成功。

---

## 6. 完整流程串讲

从进入游戏到退出游戏：

1. **进入关卡**：`AdemoGameModeBase` 由 `GlobalDefaultGameMode` 指定；`BP_MyBaseCharacter` 在 `PreInitializeComponents` 被 0 号 `AMyPlayerController` 附身，`OnPossess` 绑定 `OnHealthChanged` / `OnDeath`。
2. **BeginPlay 阶段**：
   - `AdemoGameModeBase::BeginPlay` → `SpawnDummyTargets()` 在玩家前方生成 4 个木桩，贴地并面向玩家；
   - `AMyPlayerController::BeginPlay` 创建 `bp_ui`，同步初始血量 100/100，血条满格；
   - 每个木桩 `BeginPlay` 启动循环定时器，首次在 0.8~2.3 秒后开火。
3. **第一次开火**：`FireAtPlayer` 找到玩家，从胸口炮口计算方向，前移 80cm 生成 `AMyEnemyProjectile`，`Launch` 设置 `1500cm/s` 速度与 10 点伤害，把木桩加入忽略列表，并设置 6 秒生命周期。
4. **飞行与命中**：每帧 `AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit)`：
   - 撞到地面/树/石头（`WorldStatic`）→ 销毁，不扣血；
   - 撞到玩家胶囊（`Pawn` 且实现 `IMyDamageable`）→ `Execute_ApplyDamage(10, 木桩)` → `UMyHealthComponent::ApplyDamage` 扣血并广播。
5. **血条更新**：`OnHealthChanged(90, 100)` → `AMyPlayerController::OnHealthChanged` → `UI->SetHealthPercent(0.9f)` → `bp_ui` 进度条下降。
6. **死亡退出**：第 10 发命中后血量从 10 降到 0，`UMyHealthComponent` 保证 `OnDeath` 只广播一次 → `AMyPlayerController::OnDeath(木桩)` 打印 `[Combat] Player killed by ...` 并调用 `QuitGame` → 游戏退出（PIE 中结束运行）。
7. **玩家躲开**：跑出 35m 射程木桩暂时停火；跑回来继续；木桩射出的子弹超时 6 秒自动销毁。

---

## 7. 编译与编辑器内验证

### 7.1 编译

新增了 `.h/.cpp` 和 `UCLASS`（或替换了木桩网格引用）后，需要重新运行 UHT 并编译 `demoEditor`：

```powershell
& "D:\Program Files\UE_4.27\Engine\Build\BatchFiles\Build.bat" demoEditor Win64 Development "E:\UE_PROJECTS\UE_Demo\demo.uproject" -waitmutex
```

**重要**：如果编辑器在编译前就已经打开，新增的 C++ 类/改动不会自动出现在运行中的模块里。编译成功后请**关闭并重新打开编辑器**（或重启 PIE），再点 Play。`demo.uproject` 新增了 `PythonScriptPlugin`、`EditorScriptingUtilities` 两个插件配置，首次打开时编辑器会提示重启加载插件，属于正常现象。

### 7.2 编辑器内验证

1. 打开 `Content/NewMap`，点击 Play（PIE）。
2. 出生后看前方：应该能看到 4 个木色训练木桩（前左、前右各一个近的，远处左右各一个），每个都有圆木身体、左右斜伸的手臂、前伸腿桩、浅色头部红头带、胸口红白靶心和底座。如果仍是灰白圆柱方块，说明编辑器没重启加载新模块，或 `Content/Meshes/TrainingDummy/SM_TrainingDummy` 资产缺失。
3. 约 1~2 秒后开始有拖着红光的飞弹（深色弹体、橙色发光弹头、红色尾翼）从木桩飞向玩家；Output Log 中可见 `[Health] BP_MyBaseCharacter_C_0 took 10.0 damage from MyDummyTarget_... -> 90.0/100.0` 之类的日志。如果飞弹仍是灰色小球，说明编辑器没重启或 `Content/Meshes/EnemyProjectile/SM_EnemyProjectile` 资产缺失。
4. 每命中一发，屏幕上的 `bp_ui` 血条减少 10%。
5. 站着不动约 7~8 秒，血条归零，日志出现 `[Combat] Player killed by ...`，随后游戏/PIE 退出。
6. 想验证“躲得掉”：左右平移（A/D）或绕木桩跑，子弹直线飞行会打空；跑到 35m 外木桩停火，血条不再下降，再跑回来继续受击。
7. 想直接在编辑器里看模型：在 Content Browser 进入 `Content/Meshes/TrainingDummy`，双击 `SM_TrainingDummy` 打开静态网格编辑器；也可以直接打开 `ArtSource/Blender/preview.png` 看 Blender 渲染的预览图。

### 7.3 命令行冒烟测试（可选）

不打开编辑器也可以让游戏自动跑一遍验证整条链路（`-game` 以独立游戏模式启动，`-nullrhi` 关闭渲染，`-abslog` 指定日志文件）：

```powershell
$log = "$env:TEMP\demo_smoke.log"
& "D:\Program Files\UE_4.27\Engine\Binaries\Win64\UE4Editor.exe" `
    "E:\UE_PROJECTS\UE_Demo\demo.uproject" /Game/NewMap `
    -game -nullrhi -nosound -unattended -log "-abslog=$log"
Select-String -Path $log -Pattern '\[Combat\]|\[Health\]' | ForEach-Object { $_.Line }
```

实测输出（约 17 秒后玩家死亡并自动退出，进程退出码 0）：

```text
[Combat] Spawned 4 dummy targets around player
[Health] MyMyBaseCharacter_2 took 10.0 damage from MyDummyTarget_1 -> 90.0/100.0
[Health] MyMyBaseCharacter_2 took 10.0 damage from MyDummyTarget_0 -> 80.0/100.0
...（每发 -10，共 10 发）
[Health] MyMyBaseCharacter_2 took 10.0 damage from MyDummyTarget_0 -> 0.0/100.0
[Combat] Player killed by MyDummyTarget_0
```

说明：

- 日志里的角色名 `MyMyBaseCharacter_2`、木桩编号 `MyDummyTarget_0` 由引擎按实例顺序生成，每次运行可能不同；
- 本次测试中只有 2 个近处木桩的子弹命中玩家，远处 2 个木桩的子弹被森林里的树或地形挡下（它们仍在正常开火），所以从第一发命中到死亡约 13 秒；
- 换用 `SM_TrainingDummy` 木桩网格后重新跑过冒烟测试：`[Combat] Spawned 4 dummy targets around player`，随后同样 10 发 `-10` 扣到 `0.0/100.0`，`[Combat] Player killed by MyDummyTarget_1`，进程退出码 0，日志中没有网格/材质加载报错；
- 换用 `SM_EnemyProjectile` 子弹网格后再次跑通（编译耗时约 160 秒，`BUILD_EXIT=0`）：`[Combat] Spawned 4 dummy targets around player`，10 发命中扣到 `0.0/100.0`，`[Combat] Player killed by MyDummyTarget_0`，游戏进程退出码 0，日志里没有 `Failed to load object` 或材质报错，说明 `ConstructorHelpers` 引用的 `/Game/Meshes/EnemyProjectile/SM_EnemyProjectile` 加载正常；
- 想确认血条 UI、新木桩与飞弹外观的视觉效果，仍需在编辑器 PIE 或带窗口的 `-game` 下观察；`-nullrhi` 下只验证逻辑链路与日志。

---
## 8. 完整代码（关键部分）

> 以下代码与 `Source/demo/` 下的实际文件一致，按“子弹 → 木桩 → GameMode”的顺序列出，方便对照阅读。

### 8.1 `Source/demo/MyEnemyProjectile.h`

```cpp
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
```

### 8.2 `Source/demo/MyEnemyProjectile.cpp`

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#include "MyEnemyProjectile.h"
#include "MyDamageable.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AMyEnemyProjectile::AMyEnemyProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	// 最长存活 6 秒，足够飞过大半个场景
	LifeSeconds = 6.0f;
	Velocity = FVector::ZeroVector;
	Damage = 0.0f;
	bLaunched = false;

	// 碰撞球作为根组件：只阻挡 Pawn（玩家角色）和 WorldStatic（地形/建筑）
	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(15.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	CollisionSphere->SetGenerateOverlapEvents(false);
	RootComponent = CollisionSphere;

	// 视觉模型：Blender 制作的飞弹网格（深铁弹体 + 黄铜箍环 + 赤红尾翼 + 橙色发光弹头/尾焰）。
	// 弹头朝 +X（与 Actor 朝向/飞行方向一致），原点在弹体中心，长约 34cm、宽约 18cm，无需缩放。
	// 由 ArtSource/Blender/make_enemy_projectile.py 生成、import_projectile_to_ue.py 导入。
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetupAttachment(CollisionSphere);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> BulletMesh(TEXT("/Game/Meshes/EnemyProjectile/SM_EnemyProjectile.SM_EnemyProjectile"));
	if (BulletMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(BulletMesh.Object);
	}

	// 红色点光源：不投影，仅用于发光提示，方便在森林场景里看清弹道
	GlowLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("GlowLight"));
	GlowLight->SetupAttachment(CollisionSphere);
	GlowLight->SetRelativeLocation(FVector::ZeroVector);
	GlowLight->SetLightColor(FLinearColor(1.0f, 0.12f, 0.05f));
	GlowLight->SetIntensity(1200.0f);
	GlowLight->SetAttenuationRadius(220.0f);
	GlowLight->SetCastShadows(false);
}

void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	Velocity = Direction.GetSafeNormal() * InSpeed;
	Damage = InDamage;
	DamageInstigator = InInstigator;
	bLaunched = true;

	// 忽略发射者（木桩）自身，避免刚生成就扫掠撞到木桩模型
	// 注：用 UPrimitiveComponent::IgnoreActorWhenMoving(Actor, true) 把发射者加入扫掠忽略列表
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 超时回收兜底
	SetLifeSpan(LifeSeconds);
}

void AMyEnemyProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bLaunched || Velocity.IsNearlyZero())
	{
		return;
	}

	// 带扫掠的位移：本帧移动路径上碰到阻挡物会停在撞击点并返回 Hit
	FHitResult Hit;
	AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit);

	if (Hit.bBlockingHit)
	{
		AActor* HitActor = Hit.GetActor();
		// 只有实现了“可受伤”接口的目标才扣血（玩家角色 AMyBaseCharacter 实现了 IMyDamageable）
		if (HitActor && HitActor->Implements<UMyDamageable>())
		{
			IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
		}
		Destroy();
	}
}
```

### 8.3 `Source/demo/MyDummyTarget.h`

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Engine/EngineTypes.h"
#include "MyDummyTarget.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class AMyEnemyProjectile;

/**
 * 训练木桩：静止的木头人形状靶子，会按固定间隔向玩家发射子弹。
 *
 * 组成：
 *  - 根组件（仅用于定位，Actor 原点在木桩底部地面）；
 *  - 训练木桩静态网格（/Game/Meshes/TrainingDummy/SM_TrainingDummy，由 Blender 脚本生成：
 *    圆木身体 + 左右横臂 + 前伸腿桩 + 头部 + 胸口红白靶心 + 麻绳/铁钉装饰，约 175cm 高、105cm 宽）；
 *  - 炮口位置（Muzzle，位于木桩胸口靶心高度，子弹从这里生成）。
 *
 * 行为：
 *  - BeginPlay 启动循环定时器，每隔 FireInterval 秒调用 FireAtPlayer；
 *  - FireAtPlayer 找到 0 号玩家 Pawn（必须是 AMyBaseCharacter 或其蓝图子类），
 *    玩家已死亡或超出 FireRange 时不开火；
 *  - 开火时生成 ProjectileClass（默认 AMyEnemyProjectile）并调用 Launch；
 *    伤害记在子弹上，命中后由子弹调用 IMyDamageable::Execute_ApplyDamage 扣血；
 *  - 多个木桩的首次开火时间带随机错开，避免所有木桩同一时刻齐射。
 *
 * 可直接拖入关卡摆放，也可由 AdemoGameModeBase 在关卡开始时自动在玩家周围生成。
 */
UCLASS()
class DEMO_API AMyDummyTarget : public AActor
{
	GENERATED_BODY()

public:
	AMyDummyTarget();

protected:
	virtual void BeginPlay() override;

	/** 定时器回调：朝当前玩家发射一发子弹。 */
	void FireAtPlayer();

	/** 根组件（Actor 原点 = 木桩底部地面）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* RootScene;

	/** 木桩静态网格（SM_TrainingDummy，原点在脚底，+X 为正面）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	UStaticMeshComponent* DummyMesh;

	/** 子弹生成位置（木桩胸口靶心高度）。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Dummy")
	USceneComponent* Muzzle;

	/** 开火间隔（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.5"))
	float FireInterval;

	/** 首次开火前的额外延迟（秒）；实际首次延迟还会叠加一点随机值，避免多木桩齐射。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "0.0"))
	float InitialFireDelay;

	/** 每发子弹的伤害值。玩家 MaxHealth = 100 时，10 点伤害约 10 发致死。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "1.0"))
	float BulletDamage;

	/** 子弹飞行速度（cm/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "50.0"))
	float BulletSpeed;

	/** 开火距离上限（cm）；玩家超出该距离时不开火。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Dummy|Combat", meta = (ClampMin = "50.0"))
	float FireRange;

	/** 子弹类；默认使用 AMyEnemyProjectile，可在蓝图子类里替换。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Dummy|Combat")
	TSubclassOf<AMyEnemyProjectile> ProjectileClass;

private:
	/** 循环开火定时器句柄。 */
	FTimerHandle FireTimerHandle;
};
```

### 8.4 `Source/demo/MyDummyTarget.cpp`

```cpp
// Fill out your copyright notice in the Description page of Project Settings.

#include "MyDummyTarget.h"
#include "MyEnemyProjectile.h"
#include "MyBaseCharacter.h"
#include "MyHealthComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

AMyDummyTarget::AMyDummyTarget()
{
	PrimaryActorTick.bCanEverTick = false;

	// 默认战斗参数：每 3 秒打一发 10 点伤害的子弹，初速 1500cm/s，射程 35m
	// 4 个木桩错开开火，玩家站着不动大约 7~8 秒会被打死（100 血 / 每发 10 血）
	FireInterval = 3.0f;
	InitialFireDelay = 0.8f;
	BulletDamage = 10.0f;
	BulletSpeed = 1500.0f;
	FireRange = 3500.0f;
	ProjectileClass = AMyEnemyProjectile::StaticClass();

	// 根组件：Actor 原点固定在木桩底部，方便按地面坐标摆放
	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = RootScene;

	// 训练木桩静态网格：由 ArtSource/Blender/make_training_dummy.py 生成并经 import_to_ue.py 导入。
	// 模型原点在脚底、正面朝 +X（与 Actor 前方一致），高约 175cm，宽约 105cm。
	// 使用复杂碰撞作为简单碰撞（默认），BlockAll 下可被子弹扫掠命中、阻挡移动与射线。
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DummyMeshAsset(TEXT("/Game/Meshes/TrainingDummy/SM_TrainingDummy.SM_TrainingDummy"));

	DummyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DummyMesh"));
	DummyMesh->SetupAttachment(RootScene);
	DummyMesh->SetCollisionProfileName(TEXT("BlockAll"));
	if (DummyMeshAsset.Succeeded())
	{
		DummyMesh->SetStaticMesh(DummyMeshAsset.Object);
	}

	// 子弹生成点：木桩胸口靶心高度（模型靶心中心约 104cm）
	Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(RootScene);
	Muzzle->SetRelativeLocation(FVector(0.0f, 0.0f, 105.0f));
}

void AMyDummyTarget::BeginPlay()
{
	Super::BeginPlay();

	// 启动循环定时器：FirstDelay 之后第一次开火，之后每 FireInterval 秒一次
	if (FireInterval > 0.0f && !GetWorldTimerManager().IsTimerActive(FireTimerHandle))
	{
		// 首次延迟 = 初始延迟 + [0, 0.5 * FireInterval] 的随机量，让多个木桩错开开火
		const float FirstDelay = FMath::Max(0.05f, InitialFireDelay) + FMath::FRand() * FireInterval * 0.5f;
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AMyDummyTarget::FireAtPlayer, FireInterval, true, FirstDelay);
	}
}

void AMyDummyTarget::FireAtPlayer()
{
	if (!ProjectileClass)
	{
		return;
	}

	// 只针对 0 号本地玩家；GetPlayerPawn 返回当前被附身的 Pawn（BP_MyBaseCharacter）
	AMyBaseCharacter* PlayerChar = Cast<AMyBaseCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!PlayerChar)
	{
		return;
	}

	// 玩家已死亡就不再浪费子弹（死亡后生命组件会忽略治疗与伤害，没必要继续射击）
	if (UMyHealthComponent* PlayerHealth = PlayerChar->GetHealthComponent())
	{
		if (PlayerHealth->IsDead())
		{
			return;
		}
	}

	// 子弹从胸口炮口位置射向玩家角色胶囊体中心（大致是胸口高度）
	const FVector MuzzleLocation = Muzzle ? Muzzle->GetComponentLocation() : GetActorLocation() + FVector(0.0f, 0.0f, 105.0f);
	const FVector TargetLocation = PlayerChar->GetActorLocation();
	const FVector ToPlayer = TargetLocation - MuzzleLocation;

	// 距离检查：超出射程不开火
	if (ToPlayer.SizeSquared() > FMath::Square(FireRange))
	{
		return;
	}

	const FVector Direction = ToPlayer.GetSafeNormal();

	// 开火前转向玩家，让木桩横臂朝向目标（几何体是对称的，纯观感）
	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));

	// 炮口在木桩身体中心，子弹再沿射击方向前移 80cm 生成，
	// 避免子弹一出生就贴在木桩模型内部（虽然发射者已加入忽略列表，不影响碰撞，但观感更自然）
	const FVector SpawnLocation = MuzzleLocation + Direction * 80.0f;

	// 生成子弹并赋予方向/速度/伤害；Owner 设为木桩，便于调试与归属
	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AMyEnemyProjectile* Bullet = GetWorld()->SpawnActor<AMyEnemyProjectile>(ProjectileClass, SpawnLocation, Direction.Rotation(), SpawnParams);
	if (Bullet)
	{
		Bullet->Launch(Direction, BulletSpeed, BulletDamage, this);
	}
}
```

### 8.5 `Source/demo/demoGameModeBase.h`

```cpp
// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "demoGameModeBase.generated.h"

/**
 * demo 项目的游戏规则类。
 *
 * 当前职责：
 *  - 指定使用自定义玩家控制器 AMyPlayerController（由它在 BeginPlay 里创建并持有 UI）；
 *  - 明确 Pawn 来源策略：DefaultPawnClass = nullptr，玩家角色由关卡摆放的
 *    BP_MyBaseCharacter 蓝图（AutoPossess Player0）提供，不生成默认 Pawn；
 *  - 关卡开始时在玩家周围生成若干训练木桩（AMyDummyTarget），木桩会定时朝玩家发射子弹。
 *
 * 启用方式（二选一，当前用的是第一种）：
 *  - Config/DefaultEngine.ini：GlobalDefaultGameMode=/Script/demo.demoGameModeBase
 *    （所有关卡默认使用，关卡 World Settings 里若单独设置会覆盖它）
 *  - 或在具体关卡的 World Settings → GameModeOverride 里指定。
 */
UCLASS()
class DEMO_API AdemoGameModeBase : public AGameModeBase
{
	GENERATED_BODY()

public:
	// 构造函数：设置 PlayerControllerClass，并关闭默认 Pawn 生成
	AdemoGameModeBase();

protected:
	// 关卡开始：在玩家周围生成训练木桩
	virtual void BeginPlay() override;

private:
	/**
	 * 在玩家周围按固定偏移摆放几个训练木桩。
	 * 偏移在玩家局部坐标系里定义（X 前方、Y 右侧），并向下打射线贴合地面；
	 * 取不到玩家 Pawn 时退回 PlayerStart 的位置；都取不到则跳过生成并打印警告。
	 */
	void SpawnDummyTargets();
};
```

### 8.6 `Source/demo/demoGameModeBase.cpp`

```cpp
// Copyright Epic Games, Inc. All Rights Reserved.


#include "demoGameModeBase.h"
#include "MyPlayerController.h"
#include "MyDummyTarget.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// 木桩相对玩家的水平偏移（X = 玩家前方，Y = 玩家右侧，单位 cm）。
	// 4 个木桩摆在玩家前方扇形区域：近处左右各一个，远处左右各一个。
	const FVector2D DummyOffsets[] = {
		FVector2D(700.0f, -450.0f),
		FVector2D(700.0f, 450.0f),
		FVector2D(1100.0f, -650.0f),
		FVector2D(1100.0f, 650.0f),
	};
}

// 构造函数：指定本局游戏使用哪个玩家控制器，并明确 Pawn 的来源策略。
// GameMode spawns 玩家时（RestartPlayer）会用这个类创建 PlayerController，
// 之后 AMyPlayerController::BeginPlay 负责创建 UI（bp_ui）。
AdemoGameModeBase::AdemoGameModeBase()
{
	PlayerControllerClass = AMyPlayerController::StaticClass();

	// 本项目的玩家角色由关卡直接摆放（BP_MyBaseCharacter 蓝图，AutoPossess Player0），
	// 关闭 GameMode 的默认 Pawn 生成：避免关卡没摆角色时退回生成一个没有相机/动画的 ADefaultPawn。
	DefaultPawnClass = nullptr;
}

void AdemoGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	SpawnDummyTargets();
}

void AdemoGameModeBase::SpawnDummyTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 玩家角色由关卡里的 BP_MyBaseCharacter 提供（AutoPossess Player0 在 PreInitializeComponents 已附身），
	// 所以到这里 GetPlayerController(0)->GetPawn() 一般已经有值。
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;

	FVector Origin = FVector::ZeroVector;
	FRotator Facing = FRotator::ZeroRotator;
	float FallbackGroundZ = 0.0f;

	if (PlayerPawn)
	{
		Origin = PlayerPawn->GetActorLocation();
		Facing = PlayerPawn->GetActorRotation();
		// 玩家 Actor 原点是胶囊体中心，减去半高约等于脚底高度（射线打空时的兜底）
		FallbackGroundZ = Origin.Z - PlayerPawn->GetSimpleCollisionHalfHeight();
	}
	else if (PC)
	{
		// 兜底：玩家还没附身 Pawn（例如关卡里没摆 AutoPossess Player0 的角色）时用 PlayerStart
		AActor* StartSpot = FindPlayerStart(PC);
		if (!StartSpot)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: no player pawn or PlayerStart, skip spawning dummies"));
			return;
		}
		Origin = StartSpot->GetActorLocation();
		Facing = StartSpot->GetActorRotation();
		FallbackGroundZ = Origin.Z;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: PlayerController is null, skip spawning dummies"));
		return;
	}

	// 只取水平朝向，避免玩家/PlayerStart 的俯仰或翻滚把偏移转到地下
	const FRotator YawRotation(0.0f, Facing.Yaw, 0.0f);

	int32 SpawnedCount = 0;
	for (const FVector2D& Offset : DummyOffsets)
	{
		// 把局部偏移旋转到玩家朝向，得到木桩的大致水平位置
		FVector SpawnLocation = Origin + YawRotation.RotateVector(FVector(Offset.X, Offset.Y, 0.0f));
		SpawnLocation.Z = FallbackGroundZ;

		// 向下打射线贴合地面：森林地形有起伏，木桩原点在脚底，不贴合会悬空或陷进地里。
		// 起点取玩家高度上方 3 米，避免打到高处树冠；容差到下方 20 米。
		const FVector TraceStart(SpawnLocation.X, SpawnLocation.Y, Origin.Z + 300.0f);
		const FVector TraceEnd(SpawnLocation.X, SpawnLocation.Y, Origin.Z - 2000.0f);
		FHitResult GroundHit;
		FCollisionQueryParams QueryParams(TEXT("SpawnDummyGroundTrace"), false, PlayerPawn);
		if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
		{
			SpawnLocation.Z = GroundHit.Location.Z;
		}

		// 木桩出生时面向玩家（木桩是对称的几何体，主要用于观感与后续扩展瞄准逻辑）
		const FRotator SpawnRotation(0.0f, (Origin - SpawnLocation).Rotation().Yaw, 0.0f);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (AMyDummyTarget* Dummy = World->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, SpawnRotation, SpawnParams))
		{
			++SpawnedCount;
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Combat] Spawned %d dummy targets around player"), SpawnedCount);
}
```

---

## 9. 常见坑清单

1. **子弹一出生就消失** → 木桩的 `BlockAll` 网格挡住了自己的子弹。解决：`Launch` 里 `CollisionSphere->IgnoreActorWhenMoving(InInstigator, true)`，并把生成点沿射击方向前移 80cm（要大于模型正面最远伸出的距离，新木桩腿桩尖端约 64cm）。
2. **子弹穿过玩家/墙壁不触发命中** → 只改了位置但没有开启扫掠，或忘了设置碰撞响应。`AddActorWorldOffset` 必须传 `bSweep = true` 和 `&Hit`，并且根组件要对 `ECC_Pawn` / `ECC_WorldStatic` 设为 `Block`。
3. **只对 `AMyBaseCharacter` 做 `Cast` 扣血** → 这样接口就白设计了。子弹侧用 `HitActor->Implements<UMyDamageable>()` + `IMyDamageable::Execute_ApplyDamage`；而且 `BlueprintNativeEvent` 的接口函数**不能**直接调用 `ApplyDamage_Implementation`（蓝图子类不会执行蓝图事件）。
4. **所有木桩同一帧齐射** → 所有木桩 `BeginPlay` 都在同一帧执行，`FirstDelay` 相同就会重叠。加随机相位：`InitialFireDelay + FRand() * FireInterval * 0.5`。
5. **木桩悬空/陷进地里** → 森林地形有起伏，不能直接复用玩家 Z。对每个 XY 位置向下 `LineTraceSingleByChannel(ECC_WorldStatic)`，把命中点作为木桩脚底。
6. **`SpawnActor` 返回空** → 默认生成碰撞检测会因木桩 `BlockAll` 网格与地面/植被重叠而放弃生成。`SpawnParams.SpawnCollisionHandlingOverride = AlwaysSpawn`。
7. **`ConstructorHelpers::FObjectFinder` 没用 `static`** → 每次构造都重新查找资产，浪费且在构造函数外使用会出错。写成 `static ConstructorHelpers::FObjectFinder<...> Xxx(...)`。
8. **首次延迟的随机范围写错** → `FMath::FRand()` 返回 `[0, 1)`，要乘上想要的区间宽度；`InitialFireDelay + FRand() * FireInterval * 0.5` 得到 `[InitialFireDelay, InitialFireDelay + 0.5 * FireInterval)`。另外 `SetTimer` 绑定的 `FireAtPlayer` 是普通成员函数，不需要 `UFUNCTION()`（它不是动态委托回调）。
9. **在编辑器里没看到木桩** → 木桩不是蓝图资产，Content Browser 里不会有蓝图类；它们只在运行时由 GameMode 生成（但网格与材质资产在 `Content/Meshes/TrainingDummy/`）。另外编译过新的 C++ 类后要重启编辑器；如果 `DummyMeshAsset.Succeeded()` 为假，检查资产路径 `/Game/Meshes/TrainingDummy/SM_TrainingDummy.SM_TrainingDummy` 是否拼对、资产是否真的在硬盘上。
10. **头文件只前置声明却在 `.cpp` 里调用成员函数** → 例如 `MyDummyTarget.cpp` 必须 `#include "MyEnemyProjectile.h"` 才能调用 `Bullet->Launch(...)`；前置声明只够声明指针/`TSubclassOf` 成员。
11. **Blender 导出的木桩正面朝向不对** → FBX 导出设置 `axis_forward="-Y", axis_up="Z"` 时，Blender 的 `+Y` 会变成 UE 的 `-Y`，而 `FireAtPlayer` 里 `SetActorRotation` 让 Actor 的 `+X` 指向玩家。必须在 Blender 里把正面建模在 `+X`（本脚本是建模在 `+Y` 后导出前绕 Z 轴转 -90°），否则靶心和腿桩会朝着玩家背面。
12. **UE 4.27 Python 脚本调用踩坑** → ① 命令行 `-script="py xxx.py"` 会被 `-script=` 解析成执行代码 `py xxx.py`，报 `NameError: name 'py' is not defined`，应写成 `-script="exec(open('xxx.py', encoding='utf-8').read())"`，并且通过 `.bat`/`cmd /c` 传递避免 PowerShell 引号被吞；② 4.27 的 `AssetImportTask` 没有 `imported_asset_paths` 属性，导入后用 `unreal.load_asset(路径)` 检查即可；③ FBX 导入时 `import_materials=False`，材质需另用 `MaterialFactoryNew` + `MaterialEditingLibrary` 创建并 `mesh.set_material(i, mat)`；④ `get_bounds` 返回的 `origin/extent` 可用来核对模型在 UE 中的真实厘米尺寸与朝向。
13. **子弹模型、朝向和碰撞对不上** → 子弹 Actor 的旋转是 `Direction.Rotation()`，Actor 的 `+X` 是飞行方向，所以 Blender 里弹头必须建模在 `+X`；导入后 `X ∈ [-19, 15]` 表示弹头在 `+X` 一侧（若正负相反，子弹会倒着飞）。视觉网格 `MeshComponent` 必须保持 `NoCollision`，命中判定交给根组件 `CollisionSphere`；模型已是厘米级尺寸，不要再沿用小球的 `SetRelativeScale3D(0.18f)`，否则飞弹会缩成 6cm。另外 `Bullet_Glow` 的发光靠 UE 材质里连接 `MP_EMISSIVE_COLOR`（脚本中为橙红色 `(14.0, 2.2, 0.35)`），FBX 不携带自发光信息，只靠 Blender 里的发光设置导入 UE 后不会生效。

---

## 10. 小练习

1. 把 `DummyOffsets` 改为 6 个木桩，并把其中一个放到玩家身后；观察木桩是否依然能正常开火。
2. 让木桩本身也能被杀死：给 `AMyDummyTarget` 加 `UMyHealthComponent` 并实现 `IMyDamageable`，然后给玩家加一个朝前发射的子弹。思考：木桩死亡时 `OnDeath` 里应该做什么（停止定时器？`Destroy()`？换外观？）。
3. 把 `BulletDamage`、`FireInterval`、`FireRange` 改成极端值（比如 `BulletDamage = 200`、`FireInterval = 0.2`），验证“血量夹到 0，不会出现负数，`OnDeath` 只触发一次”。
4. 给 `AMyEnemyProjectile` 加一个命中特效或调试线（`DrawDebugLine`），观察 `bSweep` 开启与关闭时命中结果的差别。

---

## 11. 下一步

- 玩家攻击真正命中木桩：玩家 `Attack()` 时在角色前方做 `LineTrace` 或生成玩家子弹，调用 `IMyDamageable::Execute_ApplyDamage`，完整闭环。
- 木桩死亡表现与分数：木桩 `OnDeath` → `AMyPlayerController` 的 `UI->SetScore(...)`（`UMyUIBase` 已有 `SetScore` 接口）。
- 更多敌人类型：通过 `AMyDummyTarget` / `AMyEnemyProjectile` 的蓝图子类替换参数与外观，不改 C++。
