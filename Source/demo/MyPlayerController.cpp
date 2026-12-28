// Fill out your copyright notice in the Description page of Project Settings.


#include "MyPlayerController.h"
#include "MyUIBase.h"
#include "MyBaseCharacter.h"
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

	ControlledCharacter = nullptr;
	// 注意：构造函数里还没有附身任何 Pawn，GetPawn() 是 nullptr，不能在这里绑定事件。
	// 事件绑定放在 OnPossess 里，解绑放在 OnUnPossess 里。
}

AMyBaseCharacter* AMyPlayerController::GetMyBaseCharacter() const
{
	// GetPawn() 返回当前被附身的 Pawn（蓝图里是 BP_MyBaseCharacter）；
	// 用 Cast 做类型安全检查，失败返回 nullptr，不要用 C 风格强转。
	return Cast<AMyBaseCharacter>(GetPawn());
}

void AMyPlayerController::OnHealthChanged(float NewHealth, float MaxHealth)
{
	// 只负责把最新血量推给 UI（UI 只负责显示）。
	// 血量归零的处理放在 OnDeath 里：生命值组件保证 OnDeath 只在第一次降到 0 时广播一次。
	if (UI)
	{
		const float Percent = (MaxHealth > 0.0f) ? (NewHealth / MaxHealth) : 0.0f;
		UI->SetHealthPercent(Percent);
	}
}

void AMyPlayerController::OnDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("[Combat] Player killed by %s"), *GetNameSafe(Killer));

	// 死亡：退出游戏（走引擎正常退出流程，与 Quit 按键一致）
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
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

		// 初始血量：从当前角色身上读取；取不到时退回满血显示
		float InitialHealthPercent = 1.0f;
		if (AMyBaseCharacter* MyChar = GetMyBaseCharacter())
		{
			if (UMyHealthComponent* Health = MyChar->GetHealthComponent())
			{
				InitialHealthPercent = Health->GetHealthPercent();
			}
		}
		UI->SetHealthPercent(InitialHealthPercent);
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

	// 防御：如果还残留上一任角色的绑定，先解绑（正常流程 OnUnPossess 已经解过）
	if (ControlledCharacter && ControlledCharacter != InPawn)
	{
		if (UMyHealthComponent* OldHealth = ControlledCharacter->GetHealthComponent())
		{
			OldHealth->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			OldHealth->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
	}

	// 缓存当前角色并绑定生命值事件。
	// 必须用 UFUNCTION() 成员函数，且参数签名与 FMyHealthChangedEvent (float NewHealth, float MaxHealth) 一致。
	ControlledCharacter = Cast<AMyBaseCharacter>(InPawn);
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.AddUniqueDynamic(this, &AMyPlayerController::OnHealthChanged);

			// 绑定后立即同步一次当前血量（此时 UI 可能还没创建，OnHealthChanged 内部已对 UI 判空）
			OnHealthChanged(Health->CurrentHealth, Health->MaxHealth);

			// OnDeath 只在生命值第一次降到 0 时广播，不需要也不应该手动调用
			Health->OnDeath.AddUniqueDynamic(this, &AMyPlayerController::OnDeath);
		}
	}
}

void AMyPlayerController::OnUnPossess()
{
	// OnUnPossess 时 GetPawn() 已经是 nullptr，所以用缓存的 ControlledCharacter 解绑
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			Health->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			Health->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
		ControlledCharacter = nullptr;
	}

	Super::OnUnPossess();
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
