// Copyright Epic Games, Inc. All Rights Reserved.


#include "demoGameModeBase.h"
#include "MyPlayerController.h"
#include "MyDummyTarget.h"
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
}

void AdemoGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	SpawnDummyTargets();
}

/**
 * 生成木桩目标
 * 在玩家周围生成指定数量的木桩目标，用于战斗演示
 */
void AdemoGameModeBase::SpawnDummyTargets()
{
	// 关卡开始时 BP_MyBaseCharacter 已经被附身，这里直接拿玩家 Pawn 当参照点
	APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);
	if (!PlayerPawn)
	{
        // 如果没有找到玩家 Pawn，记录警告日志并返回
		UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: no player pawn, skip spawning dummies"));
		return;
	}

	// 玩家 Actor 原点是胶囊体中心，而木桩原点在脚底，所以要往下挪半个胶囊高度
	const FVector PlayerLocation = PlayerPawn->GetActorLocation();
	const float FootZ = PlayerLocation.Z - PlayerPawn->GetSimpleCollisionHalfHeight();

    // 遍历预设的木桩偏移量数组，在玩家周围生成木桩
	for (const FVector2D& Offset : DummyOffsets)
	{
        // 计算木桩的生成位置（玩家位置 + 偏移量，Z轴设为玩家脚部高度）
		const FVector SpawnLocation(PlayerLocation.X + Offset.X, PlayerLocation.Y + Offset.Y, FootZ);

        // 设置生成参数
		FActorSpawnParameters SpawnParams;
		// 木桩是 BlockAll，不强制 AlwaysSpawn 可能因为和地形重叠而被拒绝生成
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// 出生朝向随便给（木桩开火时会自己转向玩家）
        // 生成木桩目标
		GetWorld()->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, FRotator::ZeroRotator, SpawnParams);
	}

    // 记录生成的木桩数量
	UE_LOG(LogTemp, Log, TEXT("[Combat] Spawned %d dummy targets around player"), UE_ARRAY_COUNT(DummyOffsets));
}
