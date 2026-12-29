// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UObject/SoftObjectPtr.h"
#include "MyHealthComponent.h"                    // UMyHealthComponent 完整定义（OnPossess/OnUnPossess 中访问其事件委托）
#include "MyPlayerController.generated.h"

// 前置声明（实现文件里再包含对应头文件）
class UMyUIBase;
class AMyBaseCharacter;

/**
 * demo 项目的玩家控制器：UI（bp_ui）、玩家级设置与生命值事件订阅的主持有者。
 *
 * 职责：
 *  - UI：创建并持有 bp_ui，把游戏数据推给 UI（UI 自己只负责显示）
 *  - 生命值：附身时订阅当前角色的 UMyHealthComponent 事件（OnPossess 绑定 / OnUnPossess 解绑），
 *    血量变化时更新 UI 血条，角色死亡时退出游戏
 *  - 分数：订阅 AdemoGameModeBase::OnScoreChanged，分数变化时推给 UI（初始值在 BeginPlay 主动读一次）
 *  - 相机俯仰限制：PlayerCameraManager 是每个玩家一份的，MinViewPitch / MaxViewPitch 在这里配置
 *  - 会话级输入：Quit 退出游戏（角色切换/重生不影响这些操作）
 *
 * 为什么由 PlayerController 持有 UI 并订阅生命值：
 *  - UI 是“每个玩家一套”，控制器的 OwningPlayer 语义与之一致；
 *  - 控制器比 Pawn 活得久：角色死亡/重生/被 AI 附身时 UI 不受影响；
 *  - 输入模式（SetInputMode）由控制器协调，弹 UI 时切 UIOnly、关闭时切回；
 *  - 多人时每个客户端的控制器各自持有自己的 UI 实例；
 *  - 角色只需要拥有 UMyHealthComponent 并通过 GetHealthComponent() 暴露，
 *    不关心 UI 怎么显示、死亡后做什么。
 *
 * 启用方式：AdemoGameModeBase 构造函数里
 * PlayerControllerClass = AMyPlayerController::StaticClass()，
 * 并且项目配置 DefaultEngine.ini 里设置了 GlobalDefaultGameMode。
 */
UCLASS()
class DEMO_API AMyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	// 构造函数：设置俯仰限制与默认 UI 蓝图类
	AMyPlayerController();

	/**
	 * 生命值变化回调：在 OnPossess 中绑定到 UMyHealthComponent::OnHealthChanged。
	 *
	 * 动态多播委托（AddUniqueDynamic / RemoveDynamic）的硬性要求：
	 *  1. 必须是 UFUNCTION()，否则函数不会注册进反射系统，无法按名字绑定；
	 *  2. 参数必须与 FMyHealthChangedEvent 完全一致：两个 float（NewHealth, MaxHealth）。
	 *
	 * 本函数只把百分比推给 UI，不做死亡处理（死亡统一由 OnDeath 负责）。
	 * 注意：OnPossess 早于 BeginPlay 时 UI 还是空指针，所以内部先对 UI 判空。
	 */
	UFUNCTION()
	void OnHealthChanged(float NewHealth, float MaxHealth);

	/**
	 * 死亡回调：在 OnPossess 中绑定到 UMyHealthComponent::OnDeath。
	 *
	 * 参数必须与 FMyDeathEvent 完全一致（AActor* Killer，可为空），且必须是 UFUNCTION()。
	 * 生命值组件保证只在 CurrentHealth 第一次降到 0 时广播一次；
	 * 不要手动调用本函数，否则会绕过“只触发一次”的保护。
	 */
	UFUNCTION()
	void OnDeath(AActor* Killer);

	/**
	 * 分数变化回调：在 BeginPlay 创建 UI 后绑定到 AdemoGameModeBase::OnScoreChanged。
	 * 参数必须与 FMyScoreChangedEvent 一致（int32 NewScore），且必须是 UFUNCTION()。
	 * 本函数只把新分数推给 UI；分数本身由 GameMode 持有。
	 */
	UFUNCTION()
	void OnScoreChanged(int32 NewScore);

protected:
	// 关卡开始：创建 bp_ui 并加入视口（等价于蓝图里的 Create Widget + Add to Viewport），并同步初始血量
	virtual void BeginPlay() override;

	// 附身到新 Pawn 时调用：重新应用相机俯仰限制，并绑定新角色的生命值事件
	virtual void OnPossess(APawn* InPawn) override;

	// 解除附身时调用：从旧角色解绑生命值事件，避免换 Pawn 后旧角色的事件还回调到本控制器
	virtual void OnUnPossess() override;

	/**
	 * 当前已绑定生命值事件的玩家角色。
	 * 在 OnPossess 中缓存，在 OnUnPossess 中用于解绑：OnUnPossess 被调用时 GetPawn() 已经是 nullptr，
	 * 没法再从 GetPawn() 拿到旧角色。
	 * UPROPERTY(Transient)：让 GC 认识这个引用但不参与磁盘序列化。
	 */
	UPROPERTY(Transient)
	AMyBaseCharacter* ControlledCharacter;

	/**
	 * 把 MinViewPitch / MaxViewPitch 写入玩家相机管理器。
	 * 引擎每帧在 ProcessViewRotation → LimitViewPitch 中把视角 Pitch 夹在该区间内。
	 * 多角色不同限制需要自定义 PlayerCameraManager，或由控制器在附身时取角色配置。
	 */
	void ApplyViewPitchLimits();

	/** 俯仰角下限（度，负值 = 最多向下看多少度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float MinViewPitch;

	/** 俯仰角上限（度，正值 = 最多向上看多少度）。 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Camera")
	float MaxViewPitch;

	/**
	 * bp_ui 的生成类（默认 /Game/BluePrints/bp_ui.bp_ui_C）。
	 * 资产改名/换皮肤时改这里或派生 PC 蓝图，不用改 C++ 代码；软引用只在需要创建 UI 时才加载。
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "UI")
	TSoftClassPtr<UMyUIBase> WidgetClass;

	/**
	 * 当前玩家的 bp_ui 实例。
	 * UPROPERTY(Transient)：让 GC 认识这个引用（不被回收），但不参与磁盘序列化。
	 * 由 BeginPlay 创建并 AddToViewport；之后更新 UI 数值：UI->SetScore(...) / UI->SetHealthPercent(...)。
	 */
	UPROPERTY(Transient)
	UMyUIBase* UI;

public:
	/**
	 * 获取当前被本控制器附身的玩家角色（相当于 Cast<AMyBaseCharacter>(GetPawn())）。
	 * 尚未附身、或当前 Pawn 不是 AMyBaseCharacter 时返回 nullptr，调用处必须判空。
	 * 只能在运行时调用（如 OnPossess、BeginPlay、输入回调）；构造函数里 GetPawn() 恒为 nullptr。
	 */
	AMyBaseCharacter* GetMyBaseCharacter() const;

	/**
	 * 绑定会话级输入（Quit）。
	 * 输入组件由引擎放进成员 InputComponent，直接在上面 BindAction 即可。
	 */
	virtual void SetupInputComponent() override;

	/** Quit 按键处理（UFUNCTION 供输入系统反射调用）：走 QuitGame 正常退出游戏。 */
	UFUNCTION()
	void OnQuitPressed();
};
