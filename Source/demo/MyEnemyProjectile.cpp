// Fill out your copyright notice in the Description page of Project Settings.

#include "MyEnemyProjectile.h"
#include "MyDamageable.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

/**
 * 构造函数：搭好"会飞、会撞、会扣血"的三件套静态配置。
 *
 * 这里只放"每一发都相同"的东西：碰撞规则、外观网格、飞行参数。
 * 方向和速度不在这里设——同一类子弹每发都不一样，要到开火那一刻
 * 才由 Launch() 写进 ProjectileMovement->Velocity。
 */
AMyEnemyProjectile::AMyEnemyProjectile()
{
	// 位移由 ProjectileMovementComponent 自己的 Tick 驱动，Actor 本身不需要 Tick
	PrimaryActorTick.bCanEverTick = false;

	Damage = 0.0f;

	// 碰撞球当根组件：先 Ignore 所有通道，再只挡住 Pawn（玩家）和 WorldStatic（地形/树/墙）
	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(15.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	RootComponent = CollisionSphere;

	// 外观：Blender 脚本 ArtSource/Blender/make_enemy_projectile.py 做的飞弹，
	// 弹头已经在 +X（= 飞行方向），尺寸已是厘米级，所以不缩放、也不参与碰撞。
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
	ProjectileMovement->InitialSpeed = 0.0f;                  // 0 = 组件初始化时不覆盖 Velocity，速度完全由 Launch() 写入
	ProjectileMovement->MaxSpeed = 0.0f;                      // 引擎只在 MaxSpeed>0 时才钳速度，0 = 不封顶
	ProjectileMovement->bInitialVelocityInLocalSpace = false; // Launch 写入的是世界空间速度
	ProjectileMovement->ProjectileGravityScale = 0.0f;        // 0 = 平飞；设 1.0 会受重力下坠
	ProjectileMovement->bRotationFollowsVelocity = true;      // 弹头始终朝飞行方向
	ProjectileMovement->bShouldBounce = false;                // 命中立即停下，触发 OnProjectileStop
	ProjectileMovement->bSweepCollision = true;               // 扫掠碰撞：按"起点→终点线段"检测，高速也不会穿透目标
}

/**
 * BeginPlay：订阅"子弹停下来了"这件事。
 *
 * UProjectileMovementComponent 在两种情况下广播 OnProjectileStop：
 *  1. 飞行中扫掠撞到 Block 物体（bShouldBounce=false → 撞了就停）；
 *  2. 组件停止模拟时的最后一次命中/重叠。
 * 本实现里两种都会走到同一个回调：扣血 + 销毁。
 */
void AMyEnemyProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 绑定停止事件；bShouldBounce = false 时第一次阻挡命中就会触发
	if (ProjectileMovement)
	{
		ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMyEnemyProjectile::OnProjectileStop);
	}
}

/**
 * Launch：发射子弹。由生成者（AMyDummyTarget::FireAtPlayer）在 SpawnActor 之后立刻调用一次。
 *
 * 三件事：给速度（写进 Velocity，之后每帧位移由组件完成）、记伤害和发起者、
 * 做两样"保险"（忽略发射者 + 6 秒寿命）。
 *
 * @param Direction    飞行方向（调用方已归一化，这里再防一次零向量）
 * @param InSpeed      速度 cm/s：1500 ≈ 每帧(60fps)走 25cm，靠扫掠碰撞不会漏检
 * @param InDamage     命中伤害，原样转交给 IMyDamageable::Execute_ApplyDamage
 * @param InInstigator 开火者（木桩），存成弱引用——子弹不该反过来让木桩销毁不掉
 */
void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	// 把方向换算成世界空间速度，ProjectileMovement 每帧按它自动移动
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Direction.GetSafeNormal() * InSpeed;
	}

	Damage = InDamage;
	DamageInstigator = InInstigator; // 命中时传给 ApplyDamage 的"伤害发起者"，击杀归因用

	// 木桩本体是 BlockAll，子弹出生点离它很近——不忽略发射者的话，
	// 出膛第一帧可能扫掠撞到自己家木桩，伤害永远打不出去
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 保险丝：6 秒没撞到任何东西（全程 miss）就自行销毁，约等于 1500cm/s × 6s = 90m 射程上限
	SetLifeSpan(6.0f);
}

/**
 * OnProjectileStop：子弹停止飞行 = 命中判定生效的唯一入口（引擎回调，不要手动调）。
 *
 * ImpactResult 是扫掠出来的完整碰撞结果（命中点、法线、命中组件…），我们只用 GetActor()。
 * 流程三步：
 *  1. 取被挡住的 Actor，用"是否实现 IMyDamageable 接口"判断能不能受伤——
 *     玩家角色实现了；木桩/树木/地面没有，撞上去只销毁不掉血；
 *  2. 可受伤 → Execute_ApplyDamage(目标, 伤害, 发起者)，扣血条/死亡判定全在目标那边；
 *     发起者传 DamageInstigator（木桩）而不是子弹自己，玩家死亡时 Killer 才显示"被木桩打死"；
 *  3. 无论撞没造成伤害都 Destroy()——子弹是一次性的，不留垃圾 Actor。
 *
 * 不需要"只触发一次"的去重标志：组件 StopSimulating 后不再广播，且结尾必定销毁子弹。
 */
void AMyEnemyProjectile::OnProjectileStop(const FHitResult& ImpactResult)
{
	// 被击中的 Actor（撞墙时可能是地面/树，也可能为 null——比如组件停模拟但没具体命中物）
	AActor* HitActor = ImpactResult.GetActor();

	// 只认接口，不认类型：实现了 IMyDamageable 的目标才扣血（玩家角色实现了）
	if (HitActor && HitActor->Implements<UMyDamageable>())
	{
		// 通过接口调用ApplyDamage方法，对目标造成伤害
		// 参数：被击中的Actor、伤害值、伤害发起者
		IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
	}

	// 无论撞到玩家、树还是墙，子弹都销毁（撞墙时上面不会扣血）
	Destroy();
}
