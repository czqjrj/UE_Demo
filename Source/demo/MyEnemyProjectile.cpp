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

	// 视觉球体：引擎自带基础球体（直径 100cm），缩放到 18cm 左右
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetupAttachment(CollisionSphere);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetRelativeScale3D(FVector(0.18f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(SphereMesh.Object);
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
