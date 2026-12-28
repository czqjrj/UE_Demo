// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "UObject/SoftObjectPtr.h"
#include "MyHealthComponent.h"
#include "MyPlayerController.generated.h"

// 前置声明（实现文件里再包含对应头文件）
class UMyUIBase;
class AMyBaseCharacter;

/**
 * demo 项目的玩家控制器：UI（bp_ui）与玩家级设置的主持有者。
 *
 * 职责：
 *  - UI：创建并持有 bp_ui，把游戏数据推给 UI（UI 自己只负责显示）
 *  - 相机俯仰限制：PlayerCameraManager 是每个玩家一份的，MinViewPitch / MaxViewPitch 在这里配置
 *  - 会话级输入：Quit 退出游戏（角色切换/重生不影响这些操作）
 *
 * 为什么由 PlayerController 持有 UI：
 *  - UI 是“每个玩家一套”，控制器的 OwningPlayer 语义与之一致；
 *  - 控制器比 Pawn 活得久：角色死亡/重生/被 AI 附身时 UI 不受影响；
 *  - 输入模式（SetInputMode）由控制器协调，弹 UI 时切 UIOnly、关闭时切回；
 *  - 多人时每个客户端的控制器各自持有自己的 UI 实例。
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
	 * 生命值变化回调：绑定到 UMyHealthComponent::OnHealthChanged。
	 * 动态多播委托要求：必须是 UFUNCTION()，参数必须与 FMyHealthChangedEvent 完全一致（float NewHealth, float MaxHealth）。
	 */
	UFUNCTION()
	void OnHealthChanged(float NewHealth, float MaxHealth);
	/**
	 * 死亡回调：绑定到 UMyHealthComponent::OnDeath。
	 * 参数必须与 FMyDeathEvent 一致（AActor* Killer），且必须是 UFUNCTION()。
	 */
	UFUNCTION()
	void OnDeath(AActor* Killer);

protected:
	// 关卡开始：创建 bp_ui 并加入视口（等价于蓝图里的 Create Widget + Add to Viewport）
	virtual void BeginPlay() override;

	// 附身到新 Pawn 时调用：重新把俯仰限制写入相机管理器，避免切换 Pawn 后残留旧值
	virtual void OnPossess(APawn* InPawn) override;

	// 解除附身时调用：从旧角色解绑生命值事件，避免换 Pawn 后旧角色的事件还回调到本控制器
	virtual void OnUnPossess() override;

	/** 当前已绑定生命值事件的玩家角色（OnUnPossess 时 GetPawn() 已经为 null，所以需要缓存一份用于解绑）。 */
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
	 * 之后更新 UI 数值：UI->SetScore(...) / UI->SetHealthPercent(...)。
	 */
	UPROPERTY(Transient)
	UMyUIBase* UI;

	// UPROPERTY(Transient)
	// UMyHealthComponent* HealthComp;

public:
	/** 获取当前被本控制器附身的玩家角色；尚未附身或 Pawn 不是 AMyBaseCharacter 时返回 nullptr。 */
	AMyBaseCharacter* GetMyBaseCharacter() const;

	virtual void SetupInputComponent() override;

	UFUNCTION()
	void OnQuitPressed();
};
