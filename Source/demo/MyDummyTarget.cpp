// Fill out your copyright notice in the Description page of Project Settings.

#include "MyDummyTarget.h"
#include "MyEnemyProjectile.h"
#include "MyBaseCharacter.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

/**
 * 木桩目标类的构造函数
 * 初始化木桩的基本参数、组件和属性
 */
AMyDummyTarget::AMyDummyTarget()
{
	// 设置该Actor不使用Tick更新，提高性能
	PrimaryActorTick.bCanEverTick = false;

	// 默认战斗参数：每 3 秒一发、每发 10 点伤害、弹速 1500cm/s
	FireInterval = 3.0f;
	BulletDamage = 10.0f;
	BulletSpeed = 1500.0f;
	ProjectileClass = AMyEnemyProjectile::StaticClass();

	// 根组件：Actor 原点固定在木桩脚底
	RootScene = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = RootScene;

	// 木桩模型：Blender 脚本 ArtSource/Blender/make_training_dummy.py 做的，
	// 用 import_to_ue.py 导入。模型自带正确尺寸与原点在脚底，所以不需要缩放。
	static ConstructorHelpers::FObjectFinder<UStaticMesh> DummyMeshAsset(TEXT("/Game/Meshes/TrainingDummy/SM_TrainingDummy.SM_TrainingDummy"));

	DummyMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("DummyMesh"));
	DummyMesh->SetupAttachment(RootScene);
	DummyMesh->SetCollisionProfileName(TEXT("BlockAll"));
	if (DummyMeshAsset.Succeeded())
	{
		DummyMesh->SetStaticMesh(DummyMeshAsset.Object);
	}

	// 子弹生成点：胸口靶心高度
	Muzzle = CreateDefaultSubobject<USceneComponent>(TEXT("Muzzle"));
	Muzzle->SetupAttachment(RootScene);
	Muzzle->SetRelativeLocation(FVector(0.0f, 0.0f, 105.0f));
}

void AMyDummyTarget::BeginPlay()
{
	Super::BeginPlay();

	// 循环定时器：1 秒后开第一发，之后每 FireInterval 秒一发
	if (FireInterval > 0.0f)
	{
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AMyDummyTarget::FireAtPlayer, FireInterval, true, 1.0f);
	}
}

/**
 * @brief 木桩敌人向玩家开火的函数
 * 该函数处理检查配置、瞄准玩家、生成子弹并发射的完整流程
 */
void AMyDummyTarget::FireAtPlayer()
{
	// 检查是否有子弹类配置，没有则直接返回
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

	// 从胸口瞄准玩家的 Actor 原点（胶囊体中心，大致是胸口高度），弹道基本水平
	const FVector Start = Muzzle->GetComponentLocation();
	const FVector Direction = (PlayerChar->GetActorLocation() - Start).GetSafeNormal();

	// 木桩转身面向玩家（模型正面是 +X，纯观感）
	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));

	// 子弹生成点再沿射击方向前移 80cm，出膛就在模型外面（木桩模型最向前伸出约 64cm）
	const FVector SpawnLocation = Start + Direction * 80.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	// 木桩是 BlockAll，不强制 AlwaysSpawn 的话可能因为和地形/树重叠而不生成子弹
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 尝试生成子弹并发射
	AMyEnemyProjectile* Bullet = GetWorld()->SpawnActor<AMyEnemyProjectile>(ProjectileClass, SpawnLocation, Direction.Rotation(), SpawnParams);
	if (Bullet)
	{
		// 伤害记在子弹上，命中时由子弹去扣血
		Bullet->Launch(Direction, BulletSpeed, BulletDamage, this);
	}
}
