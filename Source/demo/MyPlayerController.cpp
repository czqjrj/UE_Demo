// Fill out your copyright notice in the Description page of Project Settings.


#include "MyPlayerController.h"
#include "MyUIBase.h"
#include "MyBaseCharacter.h"
#include "demoGameModeBase.h"                    // GetAuthGameMode + OnScoreChanged / GetScore
#include "Engine/World.h"                        // GetWorld()->GetAuthGameMode
#include "Blueprint/UserWidget.h"                 // CreateWidget 模板函数
#include "Camera/PlayerCameraManager.h"          // ViewPitchMin / ViewPitchMax 所在处
#include "Kismet/KismetSystemLibrary.h"          // QuitGame（走引擎正常退出流程）
#include "UObject/SoftObjectPath.h"              // FSoftObjectPath

AMyPlayerController::AMyPlayerController()
{
	// 俯仰限制：最多低头 45°、最多抬头 45°（可在派生 PC 蓝图 Class Defaults 的 Camera 分类里改）
	MinViewPitch = -30.0f;
	MaxViewPitch = 30.0f;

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

/**
 * 生命值变化的回调（由 UMyHealthComponent 的事件广播触发）。
 * 只负责把最新血量换算成百分比推给 UI；血量归零的处理放在 OnDeath 里。
 */
void AMyPlayerController::OnHealthChanged(float NewHealth, float MaxHealth)
{
	// UI 可能还没创建（OnPossess 早于 BeginPlay 时），先判空
	if (UI)
	{
		// 沙盒保护：MaxHealth 正常情况下 >= 1，这里防止异常数据导致除零
		const float Percent = (MaxHealth > 0.0f) ? (NewHealth / MaxHealth) : 0.0f;
		// SetHealthPercent 内部会 Clamp 到 [0, 1] 并设置 m_pbar 进度
		UI->SetHealthPercent(Percent);
	}
}

/**
 * 死亡回调（由 UMyHealthComponent::OnDeath 广播触发，只会触发一次）。
 * 当前 demo 的表现是直接退出游戏；以后可替换为死亡动画、结算界面或重生逻辑。
 */
void AMyPlayerController::OnDeath(AActor* Killer)
{
	// Killer 可能为 nullptr（环境伤害/测试代码），GetNameSafe 会安全地输出 "None"
	UE_LOG(LogTemp, Log, TEXT("[Combat] Player killed by %s"), *GetNameSafe(Killer));

	// 死亡：退出游戏（走引擎正常退出流程，与 Quit 按键一致）
	// 参数依次为：WorldContextObject、SpecificPlayer（本控制器）、退出偏好、是否忽略平台退出限制
	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

/**
 * 分数变化回调（由 AdemoGameModeBase::OnScoreChanged 广播触发）。
 * 和血量事件一样，只负责把最新数值推给 UI；UI 为空时安全跳过。
 */
void AMyPlayerController::OnScoreChanged(int32 NewScore)
{
	if (UI)
	{
		UI->SetScore(NewScore);
	}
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

		// 分数由 GameMode 统一管理：先订阅分数变化事件，再主动读一次当前总分同步初始值
		// （和血量一样：事件只管“之后的变化”，订阅方要自己补初始值）。
		// UMyUIBase 只负责显示，数值一律由本控制器推给它。
		if (AdemoGameModeBase* GameMode = GetWorld()->GetAuthGameMode<AdemoGameModeBase>())
		{
			GameMode->OnScoreChanged.AddUniqueDynamic(this, &AMyPlayerController::OnScoreChanged);
			UI->SetScore(GameMode->GetScore());
		}
		else
		{
			UI->SetScore(0);
		}

		// 初始血量：主动从当前角色身上读取一次（不能只等事件，原因见教程 01/02）；
		// 角色或组件取不到时退回满血显示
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

/**
 * 附身到新 Pawn 时由引擎调用（先于/后于 BeginPlay 的两种情况都已兼容）。
 * 做三件事：
 *  1. 重新把俯仰限制写入相机管理器（PlayerCameraManager 不会随 Pawn 重建，但值可能残留旧配置）；
 *  2. 防御性解绑上一任角色残留的生命值事件（正常流程 OnUnPossess 已解绑）；
 *  3. 缓存当前角色并绑定 OnHealthChanged / OnDeath，绑定后立即同步一次当前血量。
 */
void AMyPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	// 每次附身新 Pawn 都重新应用一次，保证相机管理器上是本控制器配置的俯仰区间
	ApplyViewPitchLimits();

	// 防御：如果还残留上一任角色的绑定，先解绑（正常流程 OnUnPossess 已经解过）
	// 注意两个委托都要解，否则旧角色死亡时仍会触发本控制器的 OnDeath
	if (ControlledCharacter && ControlledCharacter != InPawn)
	{
		if (UMyHealthComponent* OldHealth = ControlledCharacter->GetHealthComponent())
		{
			OldHealth->OnHealthChanged.RemoveDynamic(this, &AMyPlayerController::OnHealthChanged);
			OldHealth->OnDeath.RemoveDynamic(this, &AMyPlayerController::OnDeath);
		}
	}

	// 缓存当前角色并绑定生命值事件。
	// 必须用 UFUNCTION() 成员函数，且参数签名与委托完全一致：
	//   FMyHealthChangedEvent(float NewHealth, float MaxHealth) / FMyDeathEvent(AActor* Killer)
	ControlledCharacter = Cast<AMyBaseCharacter>(InPawn);
	if (ControlledCharacter)
	{
		if (UMyHealthComponent* Health = ControlledCharacter->GetHealthComponent())
		{
			// AddUniqueDynamic：重复绑定同一对象+函数时会自动去重，避免重复附身同一角色时触发断言
			Health->OnHealthChanged.AddUniqueDynamic(this, &AMyPlayerController::OnHealthChanged);

			// 绑定后立即同步一次当前血量（此时 UI 可能还没创建，OnHealthChanged 内部已对 UI 判空）
			OnHealthChanged(Health->CurrentHealth, Health->MaxHealth);

			// OnDeath 只在生命值第一次降到 0 时广播，不需要也不应该手动调用
			Health->OnDeath.AddUniqueDynamic(this, &AMyPlayerController::OnDeath);
		}
	}
}

/**
 * 解除附身时由引擎调用。
 * 此时 GetPawn() 已经是 nullptr，所以用缓存的 ControlledCharacter 解绑两个委托，再清空缓存。
 */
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

/**
 * 把 MinViewPitch / MaxViewPitch 写入 PlayerCameraManager。
 * 必须在相机管理器创建之后调用（BeginPlay / OnPossess），所以这里再做一次判空。
 */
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
