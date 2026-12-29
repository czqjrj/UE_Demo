// Copyright Epic Games, Inc. All Rights Reserved.


#include "demoGameModeBase.h"
#include "MyPlayerController.h"
#include "MyDummyTarget.h"
#include "MyHealthComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// 3 个木桩相对玩家的水平偏移（X = 关卡前方，Y = 关卡右侧，单位 cm）：
	// 近处左右各一个，远处右侧一个
	const FVector2D DummyOffsets[] = {
		FVector2D(700.0f, -450.0f),
		FVector2D(700.0f, 450.0f),
		FVector2D(1100.0f, 650.0f),
	};
}

// 构造函数：指定玩家控制器，并说明 Pawn 从哪来。
// AMyPlayerController::BeginPlay 负责创建血条 UI（bp_ui）。
AdemoGameModeBase::AdemoGameModeBase()
{
	PlayerControllerClass = AMyPlayerController::StaticClass();

	// 玩家角色由关卡里摆放的 BP_MyBaseCharacter（AutoPossess Player0）提供，
	// 关掉 GameMode 的默认 Pawn 生成，避免没摆角色时退回生成一个 ADefaultPawn。
	DefaultPawnClass = nullptr;

	ScorePerKill = 10;
	Score = 0;
}

void AdemoGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	SpawnDummyTargets();
}

/** 加分并广播新总分；Delta 为 0 时不广播，避免无意义的 UI 刷新。 */
void AdemoGameModeBase::AddScore(int32 Delta)
{
	if (Delta == 0)
	{
		return;
	}

	Score += Delta;
	UE_LOG(LogTemp, Log, TEXT("[Combat] Score = %d"), Score);
	OnScoreChanged.Broadcast(Score);
}

/** 任意一个木桩血量归零时都会走到这里（OnDeath 只广播一次，所以不会重复加分）。 */
void AdemoGameModeBase::HandleDummyDeath(AActor* Killer)
{
	UE_LOG(LogTemp, Log, TEXT("[Combat] Dummy killed by %s, score +%d"), *GetNameSafe(Killer), ScorePerKill);
	AddScore(ScorePerKill);
}

/**
 * SpawnDummyTargets：按 DummyOffsets 把木桩摆到玩家四周（BeginPlay 里只调用一次）。
 *
 * 位置 = 玩家 XY + 预设水平偏移，Z 对齐到玩家脚底；
 * 出生朝向随便给，木桩第一次开火时会自己转向玩家。
 * 生成后把每个木桩的 OnDeath 绑到 HandleDummyDeath，木桩被打死时 GameMode 自动加分。
 */
void AdemoGameModeBase::SpawnDummyTargets()
{
	// 关卡开始时 BP_MyBaseCharacter 已经被附身，这里直接拿玩家 Pawn 当参照点
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
		// 关卡没摆 BP_MyBaseCharacter（或没被 AutoPossess）时会走到这里：没有参照点只能跳过摆放，留个警告方便排查
		UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: no player pawn, skip spawning dummies"));
		return;
	}

	// 玩家 Actor 原点是胶囊体中心，而木桩原点在脚底，所以要往下挪半个胶囊高度
	const FVector PlayerLocation = PlayerPawn->GetActorLocation();
	const float FootZ = PlayerLocation.Z - PlayerPawn->GetSimpleCollisionHalfHeight();

	for (const FVector2D& Offset : DummyOffsets)
	{
		// X/Y = 玩家位置 + 水平偏移；Z 用脚底高度，木桩（原点在脚底）正好站在地上，不悬空也不陷进地形
		const FVector SpawnLocation(PlayerLocation.X + Offset.X, PlayerLocation.Y + Offset.Y, FootZ);

		FActorSpawnParameters SpawnParams;
		// 木桩是 BlockAll，不强制 AlwaysSpawn 可能因为和地形重叠而被拒绝生成
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// 出生朝向随便给（木桩开火时会自己转向玩家）
		AMyDummyTarget* Dummy = GetWorld()->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, FRotator::ZeroRotator, SpawnParams);
		if (Dummy)
		{
			// 订阅木桩的死亡事件：谁打死的（Killer）由生命值组件原样传过来，这里只负责加分
			if (UMyHealthComponent* DummyHealth = Dummy->GetHealthComponent())
			{
				DummyHealth->OnDeath.AddUniqueDynamic(this, &AdemoGameModeBase::HandleDummyDeath);
			}
		}
	}

	// 打一条日志，方便在 -game 冒烟测试里确认木桩确实摆出来了
	UE_LOG(LogTemp, Log, TEXT("[Combat] Spawned %d dummy targets around player"), UE_ARRAY_COUNT(DummyOffsets));
}
