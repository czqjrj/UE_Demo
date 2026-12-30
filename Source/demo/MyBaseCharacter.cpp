// Fill out your copyright notice in the Description page of Project Settings.


#include "MyBaseCharacter.h"
#include "MyHealthComponent.h"                 // 生命值组件
#include "MyPlayerFireball.h"                  // 火球投射物
#include "GameFramework/SpringArmComponent.h"   // SpringArm 组件（相机臂）
#include "Animation/AnimSequenceBase.h"        // 读取攻击动画播放长度
#include "UObject/SoftObjectPath.h"            // FSoftObjectPath
#include "Engine/World.h"                      // SweepMultiByChannel
#include "CollisionQueryParams.h"              // FCollisionQueryParams
#include "CollisionShape.h"                    // FCollisionShape

// 构造函数：只设置默认参数，不创建组件。
// SpringArm / Camera / Mesh 都由蓝图 BP_MyBaseCharacter 提供，C++ 侧只在运行时查找。
AMyBaseCharacter::AMyBaseCharacter()
{
	// 当前不需要每帧逻辑，关闭 Tick 省性能（以后需要时再打开并重写 Tick）
	PrimaryActorTick.bCanEverTick = false;

	// 生命值组件：挂在角色身上，默认 100 血；蓝图 BP_MyBaseCharacter 自动继承该组件
	HealthComponent = CreateDefaultSubobject<UMyHealthComponent>(TEXT("HealthComponent"));

	// 滚轮每格改变 50cm 臂长
	ZoomStep = 50.0f;
	// 镜头最近 100cm、最远 800cm
	MinArmLength = 100.0f;
	MaxArmLength = 800.0f;

	// 攻击状态与动画资产：默认 /Game/Anims/Fight，可在蓝图 Class Defaults 的 Combat 分类里替换
	bIsAttacking = false;
	// 近战数值：一次挥击 25 伤害，判定球沿正前方扫 160cm、半径 45cm，按下 0.5 秒后判定命中
	AttackDamage = 25.0f;
	AttackRange = 160.0f;
	AttackRadius = 45.0f;
	AttackHitDelay = 0.5f;
	AttackAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Anims/Fight.Fight")));
	// 仅在资产加载失败时使用；正常情况下 AttackDuration 会在 BeginPlay 里按动画长度覆盖
	AttackFallbackDuration = 4.67f;
	AttackDuration = AttackFallbackDuration;

	// 火球：25 伤害（木桩 50 血两发）、2200cm/s 直线飞行、0.5 秒冷却
	FireballDamage = 25.0f;
	FireballSpeed = 2200.0f;
	FireballCooldown = 0.5f;
	FireballClass = AMyPlayerFireball::StaticClass();
	bFireballReady = true;

	CameraBoom = nullptr;
}

// 关卡开始：组件已就绪，查找蓝图里的 SpringArm，并解析攻击动画时长
void AMyBaseCharacter::BeginPlay()
{
	Super::BeginPlay();

	// SpringArm 是蓝图组件，C++ 里用 FindComponentByClass 拿到后缓存
	CameraBoom = FindComponentByClass<USpringArmComponent>();
	if (CameraBoom)
	{
		// 把蓝图里设置的初始臂长夹进 [MinArmLength, MaxArmLength]，防止越界
		CameraBoom->TargetArmLength = FMath::Clamp(CameraBoom->TargetArmLength, MinArmLength, MaxArmLength);
	}

	// 攻击时长单一数据源：直接取攻击动画资产的播放长度，避免 C++ 定时器与动画长度两处不同步
	AttackDuration = AttackFallbackDuration;
	if (UAnimSequenceBase* AttackAnim = AttackAnimation.LoadSynchronous())
	{
		const float AnimLength = AttackAnim->GetPlayLength();
		if (AnimLength > 0.0f)
		{
			AttackDuration = AnimLength;
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("MyBaseCharacter: failed to load AttackAnimation '%s', fallback to %.2fs"),
			*AttackAnimation.ToString(), AttackFallbackDuration);
	}
}

/**
 * 输入绑定（被控制器附身、输入组件就绪后调用）。
 *
 * 轴名与按键的映射在 Config/DefaultInput.ini：
 *   MoveForward → W/S，MoveRight → A/D，Turn → MouseX，LookUp → MouseY
 * 鼠标灵敏度在同文件 +AxisConfig 的 Sensitivity（MouseX/MouseY 默认 0.07）。
 *
 * 重要：Turn/LookUp 必须绑定到 &APawn::AddControllerYawInput / &APawn::AddControllerPitchInput。
 * 如果绑定到派生类自己的同名包装函数（且函数体内又调用自己），会无限递归 → 栈溢出 → 卡死。
 */
void AMyBaseCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	// 移动轴
	PlayerInputComponent->BindAxis("MoveForward", this, &AMyBaseCharacter::MoveForward);
	PlayerInputComponent->BindAxis("MoveRight", this, &AMyBaseCharacter::MoveRight);
	// 视角轴：直接绑父类实现（见上方“重要”说明）
	PlayerInputComponent->BindAxis("Turn", this, &APawn::AddControllerYawInput);
	PlayerInputComponent->BindAxis("LookUp", this, &APawn::AddControllerPitchInput);
	// 滚轮：BindAxisKey 直接绑按键，无需在 DefaultInput.ini 里额外配置轴映射
	PlayerInputComponent->BindAxisKey(EKeys::MouseWheelAxis, this, &AMyBaseCharacter::Zoom);
	// 跳跃：直接用 ACharacter 的实现，按下起跳、松开停止蓄力；能否起跳由 CharacterMovementComponent 的 CanJump 决定
	PlayerInputComponent->BindAction("Jump", IE_Pressed, this, &ACharacter::Jump);
	PlayerInputComponent->BindAction("Jump", IE_Released, this, &ACharacter::StopJumping);
	// 攻击动作：按下时触发（按键映射见 DefaultInput.ini 的 +ActionMappings，当前默认 T 键）
	PlayerInputComponent->BindAction("PlayerAttack", IE_Pressed, this, &AMyBaseCharacter::Attack);
	// 火球：按下时触发（按键映射见 DefaultInput.ini，当前默认 F 键与鼠标右键）
	PlayerInputComponent->BindAction("PlayerFireball", IE_Pressed, this, &AMyBaseCharacter::CastFireball);
}

// 前后移动：Value 来自 MoveForward 轴（W=+1，S=-1）。
// AddMovementInput 只提交“方向 + 权重”，实际移动由 CharacterMovementComponent 计算。
void AMyBaseCharacter::MoveForward(float Value)
{
	if (Value != 0.0f)
	{
		AddMovementInput(GetActorForwardVector(), Value);
	}
}

// 左右移动：Value 来自 MoveRight 轴（D=+1，A=-1），方向为角色右侧向量
void AMyBaseCharacter::MoveRight(float Value)
{
	if (Value != 0.0f)
	{
		AddMovementInput(GetActorRightVector(), Value);
	}
}

/**
 * 滚轮缩放镜头：修改 SpringArm 的 TargetArmLength（相机臂长 = 镜头到角色的距离）。
 * Value > 0（滚轮向上）→ 拉近；Value < 0（滚轮向下）→ 拉远。
 * 结果用 FMath::Clamp 限制在 [MinArmLength, MaxArmLength] 内。
 */
void AMyBaseCharacter::Zoom(float Value)
{
	if (Value == 0.0f || CameraBoom == nullptr)
	{
		return;
	}

	const float NewLength = CameraBoom->TargetArmLength - Value * ZoomStep;
	CameraBoom->TargetArmLength = FMath::Clamp(NewLength, MinArmLength, MaxArmLength);
}

/**
 * 攻击：置 bIsAttacking = true，并启动两个一次性定时器：
 *  - AttackDuration 秒后调 EndAttack 复位（时长来自攻击动画资产的播放长度）；
 *  - AttackHitDelay 秒后调 DoAttackHit 做一次伤害判定（≈ 挥拳命中帧）。
 * 动画蓝图检测到 bIsAttacking 为 true 时切到 Attack 状态播放 Fight。
 * 攻击进行中再次按下会被忽略（防止连发打断动画）。
 */
void AMyBaseCharacter::Attack()
{
	if (bIsAttacking)
	{
		return;
	}

	// 已经死了就别再挥拳了（死亡后生命值组件会忽略后续伤害）
	if (HealthComponent && HealthComponent->IsDead())
	{
		return;
	}

	bIsAttacking = true;

	// 一次性定时器：AttackDuration 秒后复位攻击状态（时长来自攻击动画资产的播放长度）
	const float Duration = (AttackDuration > 0.0f) ? AttackDuration : AttackFallbackDuration;
	GetWorldTimerManager().SetTimer(AttackTimerHandle, this, &AMyBaseCharacter::EndAttack, Duration, false);

	// 伤害判定不在按下瞬间发生，而是等 AttackHitDelay 秒后（≈ 挥拳命中帧）触发一次。
	// 简化版用定时器；正式做法可换成 AnimNotify，让判定和动画真正对齐。
	GetWorldTimerManager().SetTimer(AttackHitTimerHandle, this, &AMyBaseCharacter::DoAttackHit, AttackHitDelay, false);
}

// 攻击结束：复位状态标记，动画蓝图随之切回普通移动/待机状态
void AMyBaseCharacter::EndAttack()
{
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	GetWorldTimerManager().ClearTimer(AttackHitTimerHandle);
	bIsAttacking = false;
}

/**
 * 攻击命中判定：在角色前方做一次球形扫掠（SweepMultiByChannel），
 * 命中的所有 Actor 里去重、只挑实现了 IMyDamageable 的目标，逐个调 Execute_ApplyDamage。
 *
 * 为什么用 ECC_Pawn 通道：木桩是 BlockAll，未来的人形敌人通常是 Pawn 碰撞配置，
 * 它们对 Pawn 通道都是 Block；WorldStatic 的树/墙也会被扫到，但不实现接口，自然被忽略。
 */
void AMyBaseCharacter::DoAttackHit()
{
	UWorld* World = GetWorld();
	if (!World || (HealthComponent && HealthComponent->IsDead()))
	{
		return;
	}

	const FVector Start = GetActorLocation();
	const FVector End = Start + GetActorForwardVector() * AttackRange;
	const FCollisionShape SweepShape = FCollisionShape::MakeSphere(AttackRadius);

	// 忽略自己；用默认简单碰撞即可，不需要精确到骨骼
	FCollisionQueryParams QueryParams(TEXT("PlayerAttack"), false, this);
	QueryParams.AddIgnoredActor(this);

	TArray<FHitResult> HitResults;
	World->SweepMultiByChannel(HitResults, Start, End, FQuat::Identity, ECC_Pawn, SweepShape, QueryParams);

	// 同一个 Actor 可能被多个碰撞体/多次命中：一次挥击对同一目标只结算一次
	TSet<AActor*> DamagedActors;
	for (const FHitResult& Hit : HitResults)
	{
		AActor* HitActor = Hit.GetActor();
		if (!HitActor || DamagedActors.Contains(HitActor))
		{
			continue;
		}
		DamagedActors.Add(HitActor);

		// 只认接口：木桩和玩家都实现了 IMyDamageable；树、墙、地面不实现，跳过
		if (HitActor->Implements<UMyDamageable>())
		{
			IMyDamageable::Execute_ApplyDamage(HitActor, AttackDamage, this);
			UE_LOG(LogTemp, Log, TEXT("[Combat] Player hit %s for %.1f"), *GetNameSafe(HitActor), AttackDamage);
		}
	}
}

/**
 * 发射火球：检查冷却/存活/配置 → 在角色身前生成火球 → Launch 让它沿正前方飞出 → 启动冷却定时器。
 *
 * 为什么沿 GetActorForwardVector 而不是相机朝向：角色朝向只跟 Yaw 走，火球保持水平飞行，
 * 不会因为镜头略微低头就一头扎进地面；准星大约指向哪边，转角色面向哪边即可。
 */
void AMyBaseCharacter::CastFireball()
{
	if (!bFireballReady || !FireballClass)
	{
		return;
	}

	// 死了就别放火球了（和 Attack 一样）
	if (HealthComponent && HealthComponent->IsDead())
	{
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FVector Forward = GetActorForwardVector();
	// 出生点在角色中心前方 90cm：在胶囊体（半径约 34~42cm）外面，不炸自己
	const FVector SpawnLocation = GetActorLocation() + Forward * 90.0f;

	FActorSpawnParameters SpawnParams;
	SpawnParams.Owner = this;
	SpawnParams.Instigator = this;
	// 贴着树/墙放火球时也不该因为出生点重叠而生成失败
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AMyPlayerFireball* Fireball = World->SpawnActor<AMyPlayerFireball>(FireballClass, SpawnLocation, Forward.Rotation(), SpawnParams);
	if (!Fireball)
	{
		return;
	}

	Fireball->Launch(Forward, FireballSpeed, FireballDamage, this);

	bFireballReady = false;
	GetWorldTimerManager().SetTimer(FireballCooldownTimerHandle, this, &AMyBaseCharacter::ResetFireballCooldown, FMath::Max(FireballCooldown, 0.01f), false);

	UE_LOG(LogTemp, Log, TEXT("[Combat] Player cast Fireball (damage=%.1f, speed=%.0f)"), FireballDamage, FireballSpeed);
}

// 火球冷却结束：重新允许发射
void AMyBaseCharacter::ResetFireballCooldown()
{
	bFireballReady = true;
}

// IMyDamageable 实现：把伤害转交给 HealthComponent（扣血、广播事件都在组件里）
void AMyBaseCharacter::ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator)
{
	if (HealthComponent)
	{
		HealthComponent->ApplyDamage(DamageAmount, DamageInstigator);
	}
}
