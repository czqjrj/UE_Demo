// Copyright Epic Games, Inc. All Rights Reserved.


#include "demoGameModeBase.h"
#include "MyPlayerController.h"
#include "MyDummyTarget.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	// 木桩相对玩家的水平偏移（X = 玩家前方，Y = 玩家右侧，单位 cm）。
	// 4 个木桩摆在玩家前方扇形区域：近处左右各一个，远处左右各一个。
	const FVector2D DummyOffsets[] = {
		FVector2D(700.0f, -450.0f),
		FVector2D(700.0f, 450.0f),
		FVector2D(1100.0f, -650.0f),
		FVector2D(1100.0f, 650.0f),
	};
}

// 构造函数：指定本局游戏使用哪个玩家控制器，并明确 Pawn 的来源策略。
// GameMode spawns 玩家时（RestartPlayer）会用这个类创建 PlayerController，
// 之后 AMyPlayerController::BeginPlay 负责创建 UI（bp_ui）。
AdemoGameModeBase::AdemoGameModeBase()
{
	PlayerControllerClass = AMyPlayerController::StaticClass();

	// 本项目的玩家角色由关卡直接摆放（BP_MyBaseCharacter 蓝图，AutoPossess Player0），
	// 关闭 GameMode 的默认 Pawn 生成：避免关卡没摆角色时退回生成一个没有相机/动画的 ADefaultPawn。
	DefaultPawnClass = nullptr;
}

void AdemoGameModeBase::BeginPlay()
{
	Super::BeginPlay();

	SpawnDummyTargets();
}

void AdemoGameModeBase::SpawnDummyTargets()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// 玩家角色由关卡里的 BP_MyBaseCharacter 提供（AutoPossess Player0 在 PreInitializeComponents 已附身），
	// 所以到这里 GetPlayerController(0)->GetPawn() 一般已经有值。
	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	APawn* PlayerPawn = PC ? PC->GetPawn() : nullptr;

	FVector Origin = FVector::ZeroVector;
	FRotator Facing = FRotator::ZeroRotator;
	float FallbackGroundZ = 0.0f;

	if (PlayerPawn)
	{
		Origin = PlayerPawn->GetActorLocation();
		Facing = PlayerPawn->GetActorRotation();
		// 玩家 Actor 原点是胶囊体中心，减去半高约等于脚底高度（射线打空时的兜底）
		FallbackGroundZ = Origin.Z - PlayerPawn->GetSimpleCollisionHalfHeight();
	}
	else if (PC)
	{
		// 兜底：玩家还没附身 Pawn（例如关卡里没摆 AutoPossess Player0 的角色）时用 PlayerStart
		AActor* StartSpot = FindPlayerStart(PC);
		if (!StartSpot)
		{
			UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: no player pawn or PlayerStart, skip spawning dummies"));
			return;
		}
		Origin = StartSpot->GetActorLocation();
		Facing = StartSpot->GetActorRotation();
		FallbackGroundZ = Origin.Z;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[Combat] SpawnDummyTargets: PlayerController is null, skip spawning dummies"));
		return;
	}

	// 只取水平朝向，避免玩家/PlayerStart 的俯仰或翻滚把偏移转到地下
	const FRotator YawRotation(0.0f, Facing.Yaw, 0.0f);

	int32 SpawnedCount = 0;
	for (const FVector2D& Offset : DummyOffsets)
	{
		// 把局部偏移旋转到玩家朝向，得到木桩的大致水平位置
		FVector SpawnLocation = Origin + YawRotation.RotateVector(FVector(Offset.X, Offset.Y, 0.0f));
		SpawnLocation.Z = FallbackGroundZ;

		// 向下打射线贴合地面：森林地形有起伏，木桩原点在脚底，不贴合会悬空或陷进地里。
		// 起点取玩家高度上方 3 米，避免打到高处树冠；容差到下方 20 米。
		const FVector TraceStart(SpawnLocation.X, SpawnLocation.Y, Origin.Z + 300.0f);
		const FVector TraceEnd(SpawnLocation.X, SpawnLocation.Y, Origin.Z - 2000.0f);
		FHitResult GroundHit;
		FCollisionQueryParams QueryParams(TEXT("SpawnDummyGroundTrace"), false, PlayerPawn);
		if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic, QueryParams))
		{
			SpawnLocation.Z = GroundHit.Location.Z;
		}

		// 木桩出生时面向玩家（木桩是对称的几何体，主要用于观感与后续扩展瞄准逻辑）
		const FRotator SpawnRotation(0.0f, (Origin - SpawnLocation).Rotation().Yaw, 0.0f);

		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		if (AMyDummyTarget* Dummy = World->SpawnActor<AMyDummyTarget>(AMyDummyTarget::StaticClass(), SpawnLocation, SpawnRotation, SpawnParams))
		{
			++SpawnedCount;
		}
	}

	UE_LOG(LogTemp, Log, TEXT("[Combat] Spawned %d dummy targets around player"), SpawnedCount);
}
