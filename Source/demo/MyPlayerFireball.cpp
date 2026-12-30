// Fill out your copyright notice in the Description page of Project Settings.

#include "MyPlayerFireball.h"
#include "MyDamageable.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

/**
 * 构造函数：搭好"会飞、会撞、会扣血"的火球。
 * 方向和速度不在这里设，由玩家发射时通过 Launch() 写入。
 */
AMyPlayerFireball::AMyPlayerFireball()
{
	// 位移由 ProjectileMovementComponent 自己的 Tick 驱动，Actor 本身不需要 Tick
	PrimaryActorTick.bCanEverTick = false;

	Damage = 0.0f;

	// 碰撞球当根组件：只挡 Pawn（人形角色）和 WorldStatic（木桩/地形/树/墙）
	CollisionSphere = CreateDefaultSubobject<USphereComponent>(TEXT("CollisionSphere"));
	CollisionSphere->InitSphereRadius(22.0f);
	CollisionSphere->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	CollisionSphere->SetCollisionObjectType(ECC_WorldDynamic);
	CollisionSphere->SetCollisionResponseToAllChannels(ECR_Ignore);
	CollisionSphere->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
	CollisionSphere->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
	RootComponent = CollisionSphere;

	// 占位外观：引擎自带球体，沿 +X 拉长一点，看起来像一团向前飞的火
	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetupAttachment(CollisionSphere);
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	MeshComponent->SetCastShadow(false);
	MeshComponent->SetRelativeScale3D(FVector(0.85f, 0.45f, 0.45f));

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(SphereMesh.Object);
	}

	// 基础形状材质的 Color 向量参数会在 BeginPlay 里改成橙色
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> FireMaterial(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	if (FireMaterial.Succeeded())
	{
		MeshComponent->SetMaterial(0, FireMaterial.Object);
	}

	// 橙色点光源：火光跟随火球，点亮周围的树和地面
	PointLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("PointLight"));
	PointLight->SetupAttachment(CollisionSphere);
	PointLight->SetRelativeLocation(FVector::ZeroVector);
	PointLight->SetIntensity(3500.0f);
	PointLight->SetAttenuationRadius(450.0f);
	PointLight->SetLightColor(FLinearColor(1.0f, 0.28f, 0.04f));
	PointLight->SetCastShadows(false);

	// 投射物移动组件：和木桩子弹同一套配置，只是速度更快、寿命更短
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
}

/**
 * BeginPlay：订阅"火球停下来了"事件，并把占位球体染成橙色。
 */
void AMyPlayerFireball::BeginPlay()
{
	Super::BeginPlay();

	if (ProjectileMovement)
	{
		ProjectileMovement->OnProjectileStop.AddDynamic(this, &AMyPlayerFireball::OnProjectileStop);
	}

	// 动态材质实例：只改颜色，不影响引擎基础材质资产本身
	if (MeshComponent)
	{
		if (UMaterialInterface* BaseMaterial = MeshComponent->GetMaterial(0))
		{
			if (UMaterialInstanceDynamic* FireMID = UMaterialInstanceDynamic::Create(BaseMaterial, this))
			{
				FireMID->SetVectorParameterValue(TEXT("Color"), FLinearColor(1.0f, 0.22f, 0.02f));
				MeshComponent->SetMaterial(0, FireMID);
			}
		}
	}
}

/**
 * Launch：发射火球。由玩家 AMyBaseCharacter::CastFireball 在 SpawnActor 之后调用一次。
 */
void AMyPlayerFireball::Launch(const FVector& Direction, float InSpeed, float InDamage, AActor* InInstigator)
{
	if (ProjectileMovement)
	{
		ProjectileMovement->Velocity = Direction.GetSafeNormal() * InSpeed;
	}

	Damage = InDamage;
	DamageInstigator = InInstigator;

	// 出生点在玩家身前，万一擦到玩家胶囊体也不该炸自己：让扫掠忽略发射者
	if (InInstigator)
	{
		CollisionSphere->IgnoreActorWhenMoving(InInstigator, true);
	}

	// 保险丝：4 秒没撞到东西就自行销毁（2200cm/s × 4s ≈ 88m 射程上限）
	SetLifeSpan(4.0f);
}

/**
 * OnProjectileStop：火球撞到东西停下的唯一入口（引擎回调，不要手动调）。
 * 命中实现了 IMyDamageable 的目标就结算伤害；撞墙/撞树只销毁，不扣血。
 */
void AMyPlayerFireball::OnProjectileStop(const FHitResult& ImpactResult)
{
	AActor* HitActor = ImpactResult.GetActor();

	// 只认接口、不认类型；同时排除发射者自己（玩家也实现了 IMyDamageable）
	if (HitActor && HitActor != DamageInstigator.Get() && HitActor->Implements<UMyDamageable>())
	{
		IMyDamageable::Execute_ApplyDamage(HitActor, Damage, DamageInstigator.Get());
		UE_LOG(LogTemp, Log, TEXT("[Combat] Fireball hit %s for %.1f"), *GetNameSafe(HitActor), Damage);
	}

	// 无论撞到目标、树还是墙，火球都是一次性的
	Destroy();
}
