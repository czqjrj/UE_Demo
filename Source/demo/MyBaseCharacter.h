// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MyDamageable.h"
#include "MyBaseCharacter.generated.h"

// 前置声明，减少头文件依赖（实现文件里再包含真正的头文件）
class USpringArmComponent;
class UAnimSequenceBase;
class UMyHealthComponent;
class AMyPlayerFireball;

/**
 * demo 项目的主角类（C++ 基类）。
 *
 * 职责（角色自身的状态与行为，玩家输入和 AI 都可以调用）：
 *  - 移动：WASD 轴 → AddMovementInput（相对角色朝向）
 *  - 视角：鼠标 Turn/LookUp → 直接绑定 APawn 的 AddControllerYaw/PitchInput
 *  - 缩放：鼠标滚轮 → 修改 SpringArm 的 TargetArmLength（拉近/拉远镜头）
 *  - 跳跃：直接绑定 ACharacter::Jump / StopJumping，跳跃状态由 CharacterMovementComponent 管理
 *  - 攻击：bIsAttacking 状态 + 计时器复位；攻击时长取攻击动画资产的播放长度，避免两处维护
 *  - 火球：从身前生成 AMyPlayerFireball 直线射出，命中伤害同样走 IMyDamageable 接口
 *
 * 不属于本类的职责：
 *  - 相机俯仰限制（PlayerCameraManager 属于每个玩家）→ 见 AMyPlayerController
 *  - UI、退出/暂停等会话级操作 → 见 AMyPlayerController
 *
 * 对应的蓝图：Content/Character/BP_MyBaseCharacter（提供了 SpringArm + Camera 组件）。
 *
 * 历史教训（勿重复）：不要在派生类里写与父类同名的
 * AddControllerYawInput / AddControllerPitchInput 包装函数并在其中调用自己，
 * 那会造成无限递归 → 栈溢出 → 鼠标一动游戏就卡死。
 */
UCLASS()
class DEMO_API AMyBaseCharacter : public ACharacter, public IMyDamageable
{
	GENERATED_BODY()

public:
	// 构造函数：设置 Tick 开关与相机/移动/攻击相关默认值
	AMyBaseCharacter();

protected:
	// 关卡开始、组件就绪后调用一次：查找蓝图里的 SpringArm，并把攻击时长解析为动画长度
	virtual void BeginPlay() override;

public:
	// 输入绑定入口：把轴/按键映射到下面的处理函数
	virtual void SetupPlayerInputComponent(class UInputComponent* PlayerInputComponent) override;

	// 前后移动（MoveForward 轴，W/S）
	void MoveForward(float Value);
	// 左右移动（MoveRight 轴，A/D）
	void MoveRight(float Value);
	// 滚轮缩放镜头（MouseWheelAxis → 修改 SpringArm 臂长）
	void Zoom(float Value);

	/**
	 * 攻击：置 bIsAttacking = true，并按攻击动画长度启动一次性定时器，到点调用 EndAttack。
	 * 攻击进行中再次按下会被忽略（防止连发打断动画）。声明为 BlueprintCallable 以便 AI 蓝图复用。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void Attack();

	/**
	 * 攻击结束：复位 bIsAttacking，动画蓝图随之切回普通移动/待机状态。
	 * 定时器到时自动调用；以后若改用动画通知结束攻击，也可以由动画通知调用本函数。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void EndAttack();

	/**
	 * 攻击伤害判定：在角色前方做一次球形扫掠，对命中的 IMyDamageable 目标调用 Execute_ApplyDamage。
	 * 由 Attack() 里的 AttackHitDelay 延迟定时器触发；正式项目更推荐用动画通知在命中帧调用。
	 */
	void DoAttackHit();

	/**
	 * 发射火球：在角色身前生成一颗 AMyPlayerFireball，沿角色正前方直线飞出。
	 * 带冷却（FireballCooldown）；死亡或冷却中调用会被忽略。声明为 BlueprintCallable 以便蓝图复用。
	 */
	UFUNCTION(BlueprintCallable, Category = "Combat")
	void CastFireball();

	/** IMyDamageable 实现：把伤害转交给 HealthComponent 处理。 */
	virtual void ApplyDamage_Implementation(float DamageAmount, AActor* DamageInstigator) override;

	/** 获取生命值组件（UI、AI、测试代码通过它订阅事件或读取数值）。 */
	UFUNCTION(BlueprintPure, Category = "Health")
	UMyHealthComponent* GetHealthComponent() const { return HealthComponent; }

	/**
	 * 攻击状态：为 true 时动画蓝图（bp_player_anim）应切换到播放 Fight 攻击动画的 Attack 状态。
	 * 动画蓝图里通过 Try Get Pawn Owner 读取本变量（见 bp_player_anim 的搭建说明）。
	 */
	UPROPERTY(BlueprintReadOnly, Category = "Animation")
	bool bIsAttacking;

	/**
	 * 攻击动画资产（默认 /Game/Anims/Fight）。
	 * 攻击持续时间直接取该资产的播放长度（单一数据源）；换动画素材后无需再手改时长。
	 * 该属性只影响攻击状态的持续时间，动画蓝图里播放的动画仍由 bp_player_anim 自己引用。
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat")
	TSoftObjectPtr<UAnimSequenceBase> AttackAnimation;

	/** 一次近战挥击的伤害值。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0"))
	float AttackDamage;

	/** 攻击判定距离（cm）：从角色中心沿正前方扫掠多远。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "1.0"))
	float AttackRange;

	/** 攻击判定球体半径（cm）：越大越容易扫到目标。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "1.0"))
	float AttackRadius;

	/** 按下攻击后到伤害判定生效的延迟（秒）：0.5 秒 ≈ 挥拳命中帧，应小于 AttackDuration。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat", meta = (ClampMin = "0.0"))
	float AttackHitDelay;

	/** 一颗火球的伤害；木桩 50 血时两发打掉。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Fireball", meta = (ClampMin = "0.0"))
	float FireballDamage;

	/** 火球飞行速度（cm/s）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Fireball", meta = (ClampMin = "50.0"))
	float FireballSpeed;

	/** 两次火球之间的冷却时间（秒）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Combat|Fireball", meta = (ClampMin = "0.0"))
	float FireballCooldown;

	/** 火球类；默认 AMyPlayerFireball，可在蓝图子类里换成带特效的子类。 */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Combat|Fireball")
	TSubclassOf<AMyPlayerFireball> FireballClass;

	/** 鼠标滚轮每滚动一格，相机臂长的变化量（厘米）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float ZoomStep;

	/** 相机臂长下限：镜头能离角色多近。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float MinArmLength;

	/** 相机臂长上限：镜头能离角色多远。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float MaxArmLength;

protected:
	/** 生命值组件：C++ 用 CreateDefaultSubobject 创建，蓝图的 BP_MyBaseCharacter 会自动继承它。 */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components")
	UMyHealthComponent* HealthComponent;

private:
	/** 缓存蓝图（BP_MyBaseCharacter）里添加的 SpringArm 组件。
	 * UPROPERTY(Transient)：只缓存引用、不参与序列化，避免 GC 回收；
	 * 它不会重复创建组件，组件本身由蓝图提供。
	 */
	UPROPERTY(Transient)
	USpringArmComponent* CameraBoom;

	/** 攻击复位定时器句柄（Attack 里启动，EndAttack 触发后自动失效）。 */
	FTimerHandle AttackTimerHandle;

	/** 攻击伤害判定定时器句柄（Attack 里启动，DoAttackHit 触发后自动失效）。 */
	FTimerHandle AttackHitTimerHandle;

	/** 火球冷却定时器句柄（CastFireball 里启动，ResetFireballCooldown 触发后自动失效）。 */
	FTimerHandle FireballCooldownTimerHandle;

	/** 火球是否已冷却完毕（false 时 CastFireball 直接返回）。 */
	bool bFireballReady;

	/** 火球冷却结束回调：把 bFireballReady 置回 true。 */
	void ResetFireballCooldown();

	/** 攻击动画加载失败时的兜底时长（秒），与 Fight 动画原始长度一致。 */
	float AttackFallbackDuration;

	/** 实际攻击时长（秒）：BeginPlay 时从 AttackAnimation 的播放长度解析得到。 */
	float AttackDuration;
};
