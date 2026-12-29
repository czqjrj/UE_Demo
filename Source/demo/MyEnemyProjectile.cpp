// Fill out your copyright notice in the Description page of Project Settings.

#include "MyEnemyProjectile.h"
#include "MyDamageable.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

AMyEnemyProjectile::AMyEnemyProjectile()
{
	PrimaryActorTick.bCanEverTick = true;

	Velocity = FVector::ZeroVector;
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
}

void AMyEnemyProjectile::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	Velocity = Direction.GetSafeNormal() * InSpeed;
	Damage = InDamage;
	DamageInstigator = InInstigator;

	// 把发射者（木桩）加入扫掠忽略列表，否则子弹刚出膛就撞在木桩自己身上
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 6 秒还没撞到东西就自己消失，防止子弹飞到天边不回收
	SetLifeSpan(6.0f);
}

void AMyEnemyProjectile::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// 还没 Launch 的子弹不动
	if (Velocity.IsNearlyZero())
	{
		return;
	}

	// 带扫掠的位移：本帧走过的路径上撞到阻挡物就停在那，并回填 Hit
	FHitResult Hit;
	AddActorWorldOffset(Velocity * DeltaSeconds, true, &Hit);

	if (Hit.bBlockingHit)
	{
		AActor* HitActor = Hit.GetActor();
		// 只认接口，不认类型：实现了 IMyDamageable 的目标才扣血（玩家角色实现了）
		if (HitActor && HitActor->Implements<UMyDamageable>())
		{
			IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
		}
		Destroy();
	}
}
