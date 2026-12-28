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
