// Fill out your copyright notice in the Description page of Project Settings.


#include "MyPlayerController.h"
#include "MyUIBase.h"
#include "Blueprint/UserWidget.h"                 // CreateWidget 模板函数
#include "Camera/PlayerCameraManager.h"          // ViewPitchMin / ViewPitchMax 所在处
#include "Kismet/KismetSystemLibrary.h"          // QuitGame（走引擎正常退出流程）
#include "UObject/SoftObjectPath.h"              // FSoftObjectPath

AMyPlayerController::AMyPlayerController()
{
	// 俯仰限制：最多低头 45°、最多抬头 45°（可在派生 PC 蓝图 Class Defaults 的 Camera 分类里改）
	MinViewPitch = -45.0f;
	MaxViewPitch = 45.0f;

	// 默认 UI 蓝图生成类；软引用，使用到时才加载
	WidgetClass = TSoftClassPtr<UMyUIBase>(FSoftObjectPath(TEXT("/Game/BluePrints/bp_ui.bp_ui_C")));
}

/**
 * 关卡开始时创建并显示 bp_ui，并把相机俯仰限制写入玩家相机管理器。
 *
 * 等价于蓝图节点流程：
 *   Create Widget（Class = WidgetClass，OwningPlayer = 本控制器）
 *     → Add to Viewport
 *
 * 两个常见失败点（都会打 LogTemp 警告）：
 *  1. WidgetClass 加载失败：路径写错，或 bp_ui 被移动/改名；
 *  2. CreateWidget<UMyUIBase> 返回 null：bp_ui 的 Parent Class 还是 UserWidget，
 *     没有继承 MyUIBase，类型转换失败。去 bp_ui 的 Class Settings 把
 *     Parent Class 改成 MyUIBase 并 Compile 即可。
 */
void AMyPlayerController::BeginPlay()
{
	Super::BeginPlay();

	// 相机管理器在 PostInitializeComponents 里已经创建，这里直接应用玩家级相机设置
	ApplyViewPitchLimits();

	// 按需加载 bp_ui 的蓝图生成类
	UClass* LoadedWidgetClass = WidgetClass.LoadSynchronous();
	if (!LoadedWidgetClass)
	{
		UE_LOG(LogTemp, Warning, TEXT("MyPlayerController: failed to load WidgetClass '%s'"), *WidgetClass.ToString());
		return;
	}

	// 创建控件实例：第一个参数是 OwningObject（控制器），即蓝图里 OwningPlayer 引脚的含义
	UI = CreateWidget<UMyUIBase>(this, LoadedWidgetClass);
	if (UI)
	{
		// 加入视口显示
		UI->AddToViewport();

		// 数据由控制器推给 UI。项目暂时没有分数/生命系统，这里先推初始显示值；
		// 以后接入真实数据时改为读取 Pawn / PlayerState，UMyUIBase 只负责显示。
		UI->SetScore(0);
		UI->SetHealthPercent(1.0f);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("MyPlayerController: failed to create bp_ui (set its Parent Class to MyUIBase?)"));
	}
}

void AMyPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 每次附身新 Pawn 都重新应用一次，保证相机管理器上是本控制器配置的俯仰区间
	ApplyViewPitchLimits();
}

void AMyPlayerController::ApplyViewPitchLimits()
{
	if (PlayerCameraManager)
	{
		PlayerCameraManager->ViewPitchMin = MinViewPitch;
		PlayerCameraManager->ViewPitchMax = MaxViewPitch;
	}
}

void AMyPlayerController::SetupInputComponent()
{
	// 注意：APlayerController::SetupInputComponent() 是无参的（与 APawn::SetupPlayerInputComponent(UInputComponent*) 不同），
	// 输入组件由引擎放进成员 InputComponent，直接用它绑定即可
	Super::SetupInputComponent();

	// 会话级按键：退出游戏（按键映射见 DefaultInput.ini）
	InputComponent->BindAction("Quit", IE_Pressed, this, &AMyPlayerController::OnQuitPressed);
}

void AMyPlayerController::OnQuitPressed()
{
	// 走引擎退出流程，而不是直接往控制台灌 "Quit" 命令
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}
