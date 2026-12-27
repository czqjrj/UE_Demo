// Fill out your copyright notice in the Description page of Project Settings.


#include "MyBaseCharacter.h"
#include "MyHealthComponent.h"                 // 生命值组件
#include "GameFramework/SpringArmComponent.h"   // SpringArm 组件（相机臂）
#include "Animation/AnimSequenceBase.h"        // 读取攻击动画播放长度
#include "UObject/SoftObjectPath.h"            // FSoftObjectPath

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
	AttackAnimation = TSoftObjectPtr<UAnimSequenceBase>(FSoftObjectPath(TEXT("/Game/Anims/Fight.Fight")));
	// 仅在资产加载失败时使用；正常情况下 AttackDuration 会在 BeginPlay 里按动画长度覆盖
	AttackFallbackDuration = 4.67f;
	AttackDuration = AttackFallbackDuration;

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
 * 攻击：置 bIsAttacking = true，并启动一个 AttackDuration 秒的一次性定时器，
 * 到点后调用 EndAttack 复位。动画蓝图检测到 bIsAttacking 为 true 时切到 Attack 状态播放 Fight。
 * 攻击进行中再次按下会被忽略（防止连发打断动画）。
 */
void AMyBaseCharacter::Attack()
{
	if (bIsAttacking)
	{
		return;
	}

	bIsAttacking = true;

	// 一次性定时器：AttackDuration 秒后复位攻击状态（时长来自攻击动画资产的播放长度）
	const float Duration = (AttackDuration > 0.0f) ? AttackDuration : AttackFallbackDuration;
	GetWorldTimerManager().SetTimer(AttackTimerHandle, this, &AMyBaseCharacter::EndAttack, Duration, false);
}

// 攻击结束：复位状态标记，动画蓝图随之切回普通移动/待机状态
void AMyBaseCharacter::EndAttack()
{
	GetWorldTimerManager().ClearTimer(AttackTimerHandle);
	bIsAttacking = false;
}

// IMyDamageable 实现：把伤害转交给 HealthComponent（扣血、广播事件都在组件里）
void AMyBaseCharacter::ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator)
{
	if (HealthComponent)
	{
		HealthComponent->ApplyDamage(DamageAmount, DamageInstigator);
	}
}
