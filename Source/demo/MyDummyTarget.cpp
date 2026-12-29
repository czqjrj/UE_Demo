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

/**
 * 构造函数：搭一个"站着开枪的靶子"。
 *
 * 组件三件套：Root（Actor 原点 = 脚底）→ DummyMesh（Blender 木桩，BlockAll）
 * → Muzzle（子弹生成点，胸口高度 Z=105）。
 * 战斗数值在这里给默认值（3 秒一发 / 10 点伤害 / 1500cm/s），蓝图子类可覆盖。
 */
AMyDummyTarget::AMyDummyTarget()
{
	// 木桩没有任何逐帧逻辑：开火靠定时器，命中判定在子弹那边，Tick 直接关掉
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

	// 生命值组件：让木桩也能挨打（01 篇的组件原样复用），玩家 AttackDamage = 25 时两下打掉
	HealthComponent = CreateDefaultSubobject<UMyHealthComponent>(TEXT("HealthComponent"));
	HealthComponent->MaxHealth = 50.0f;
}

/**
 * BeginPlay：挂循环开火定时器——木桩唯一的"主动行为"。
 *
 * SetTimer 五个要点：句柄（存成员，方便以后停表）/ 回调绑 this 的成员函数 /
 * 周期 FireInterval / bLoop=true 循环触发 / 首次延迟 1 秒（给玩家一点开局反应时间）。
 * 不需要 EndPlay 手动清定时器：Actor 销毁后，绑定在它身上的回调会自动失效。
 */
void AMyDummyTarget::BeginPlay()
{
	Super::BeginPlay();

	// 血量第一次归零时收尾（生命值组件保证 OnDeath 只广播一次）
	if (HealthComponent)
	{
		HealthComponent->OnDeath.AddUniqueDynamic(this, &AMyDummyTarget::HandleDeath);
	}

	// 循环定时器：1 秒后开第一发，之后每 FireInterval 秒一发（几个木桩之间没有错峰，会同帧齐射）
	if (FireInterval > 0.0f)
	{
		GetWorldTimerManager().SetTimer(FireTimerHandle, this, &AMyDummyTarget::FireAtPlayer, FireInterval, true, 1.0f);
	}
}

// IMyDamageable 实现：把伤害转交给 HealthComponent（扣血、广播事件、死亡判定都在组件里）
void AMyDummyTarget::ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator)
{
	// 友军伤害保护：木桩的子弹只打玩家。子弹只认 IMyDamageable 接口，不区分阵营；
	// 不加这层判断的话，远处木桩的流弹会命中近处木桩，甚至替玩家自动加分。
	if (Cast<AMyDummyTarget>(DamageInstigator))
	{
		return;
	}

	if (HealthComponent)
	{
		HealthComponent->ApplyDamage(DamageAmount, DamageInstigator);
	}
}

// 死亡收尾：停止开火并销毁自己（GameMode 也订阅了 OnDeath，会在这之后收到广播并加分）
void AMyDummyTarget::HandleDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("[Combat] %s destroyed by %s"), *GetNameSafe(this), *GetNameSafe(Killer));

	GetWorldTimerManager().ClearTimer(FireTimerHandle);
	Destroy();
}

/**
 * FireAtPlayer：定时器回调，走"检查配置 → 找玩家 → 生成子弹 → 交给子弹飞"四步。
 *
 * 职责切分要拎清：木桩只把子弹"造出来 + 指个方向"，
 * 飞行、命中判定、扣血全在 AMyEnemyProjectile 里，木桩从不碰玩家的血量。
 * 任何前置条件不满足（没配子弹类、没有玩家）就直接返回，不生半成品子弹。
 */
void AMyDummyTarget::FireAtPlayer()
{
	// 蓝图子类如果把子弹类清空了，这里静默停火（不算错误，可能是有意"关闭开火"）
	if (!ProjectileClass)
	{
		return;
	}

	// 只打 0 号玩家；关卡里的玩家是 BP_MyBaseCharacter（父类 AMyBaseCharacter），
	// Cast 失败说明玩家 Pawn 不是我们的角色（比如换成了默认 Pawn），直接停火
	AMyBaseCharacter* PlayerChar = Cast<AMyBaseCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	if (!PlayerChar)
	{
		return;
	}

	// 从胸口瞄准玩家的 Actor 原点（胶囊体中心，大致是胸口高度），两点高度接近，弹道基本水平；
	// GetSafeNormal 顺便防住"玩家和枪口重合"时的零向量除法
	const FVector Start = Muzzle->GetComponentLocation();
	const FVector Direction = (PlayerChar->GetActorLocation() - Start).GetSafeNormal();

	// 木桩转身面向玩家（模型正面是 +X，只转 Yaw 不歪头，纯观感）
	SetActorRotation(FRotator(0.0f, Direction.Rotation().Yaw, 0.0f));

	// 子弹生成点再沿射击方向前移 80cm，出膛就在模型外面（木桩模型最向前伸出约 64cm）
	const FVector SpawnLocation = Start + Direction * 80.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	// 木桩是 BlockAll，不强制 AlwaysSpawn 的话可能因为和地形/树重叠而不生成子弹
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 生成并起飞：位置沿射击方向前移后的出生点，旋转直接给 Direction，
	// 即使 bRotationFollowsVelocity 关闭，模型初始朝向也是对的
	AMyEnemyProjectile* Bullet = GetWorld()->SpawnActor<AMyEnemyProjectile>(ProjectileClass, SpawnLocation, Direction.Rotation(), SpawnParams);
	if (Bullet)
	{
		// 伤害记在子弹上，命中时由子弹去扣血
		Bullet->Launch(Direction, BulletSpeed, BulletDamage, this);
	}
}
