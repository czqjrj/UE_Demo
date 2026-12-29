// Fill out your copyright notice in the Description page of Project Settings.

#include "MyEnemyProjectile.h"
#include "MyDamageable.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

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
	ProjectileMovement->InitialSpeed = 0.0f;                  // 速度由 Launch 直接写入 Velocity
	ProjectileMovement->MaxSpeed = 0.0f;                      // 0 = 不限制最大速度
	ProjectileMovement->bInitialVelocityInLocalSpace = false; // Launch 写入的是世界空间速度
	ProjectileMovement->ProjectileGravityScale = 0.0f;        // 0 = 平飞；设 1.0 会受重力下坠
	ProjectileMovement->bRotationFollowsVelocity = true;      // 弹头始终朝飞行方向
	ProjectileMovement->bShouldBounce = false;                // 命中立即停下，触发 OnProjectileStop
	ProjectileMovement->bSweepCollision = true;               // 扫掠碰撞，避免高速穿透
}

void AMyEnemyProjectile::BeginPlay()
{
	Super::BeginPlay();

	// 绑定停止事件；bShouldBounce = false 时第一次阻挡命中就会触发
	if (ProjectileMovement)
	{
		ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMyEnemyProjectile::OnProjectileStop);
	}
}

void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	// 把方向换算成世界空间速度，ProjectileMovement 每帧按它自动移动
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Direction.GetSafeNormal() * InSpeed;
	}

	Damage = InDamage;
	DamageInstigator = InInstigator; // “伤害的发起者”，用于后续的击中特效

	// 把发射者（木桩）加入扫掠忽略列表，否则子弹刚出膛就撞在木桩自己身上
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 6 秒还没撞到东西就自己消失，防止子弹飞到天边不回收
	SetLifeSpan(6.0f);
}

/**
 * 处理子弹停止时的逻辑
 * 当子弹击中物体或停止飞行时调用此函数
 * @param ImpactResult 包含碰撞信息的结构体，记录了碰撞点的详细信息
 */
void AMyEnemyProjectile::OnProjectileStop(const FHitResult& ImpactResult)
{
	// 获取被击中的Actor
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
