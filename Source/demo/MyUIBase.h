// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/TextBlock.h"   // UTextBlock（m_score 的类型）
#include "Components/ProgressBar.h" // UProgressBar（m_pbar 的类型）
#include "MyUIBase.generated.h"

/**
 * bp_ui 的 C++ 父类（Widget Blueprint 的 Parent Class），只负责“显示”：
 * 不保存分数/生命值等业务数据，也不设置业务初值；数值一律由持有者（AMyPlayerController）推送。
 *
 * 作用：通过 UPROPERTY(meta=(BindWidget)) 把蓝图 Widget Tree 里的控件
 * 直接绑定成 C++ 成员指针，之后在 C++ 里就能 m_score->SetText(...) 这样操作控件，
 * 不必每次用 GetWidgetFromName 按名字查找。
 *
 * 使用前提（两条都满足才会绑定成功，否则成员为 null）：
 *  1. bp_ui 的 Class Settings → Parent Class 必须设为 MyUIBase；
 *  2. 蓝图里的控件名必须与成员名完全一致：m_score、m_pbar。
 *
 * 创建方式见 AMyPlayerController::BeginPlay（CreateWidget<UMyUIBase> + AddToViewport）。
 */
UCLASS()
class DEMO_API UMyUIBase : public UUserWidget
{
	GENERATED_BODY()

public:
	// UUserWidget 只有 UUserWidget(const FObjectInitializer&) 这一个构造函数，
	// 没有默认构造；派生类必须写成带 FObjectInitializer 的形式并转发给 Super，
	// 否则编译报 C2512（没有合适的默认构造函数）。
	UMyUIBase(const FObjectInitializer& ObjectInitializer);

	// 分数文本控件（蓝图里的 TextBlock，名字必须叫 m_score）
	UPROPERTY(meta = (BindWidget))
	UTextBlock* m_score;

	// 血条进度控件（蓝图里的 ProgressBar，名字必须叫 m_pbar）
	UPROPERTY(meta = (BindWidget))
	UProgressBar* m_pbar;

	/** 设置分数显示：内部判空，控件未绑定时安全无操作。 */
	void SetScore(int32 Score)
	{
		if (m_score)
		{
			m_score->SetText(FText::AsNumber(Score));
		}
	}

	/** 设置血条百分比：P 取值 0.0～1.0（0=空，1=满），超出范围会被夹住。 */
	void SetHealthPercent(float P)
	{
		if (m_pbar)
		{
			m_pbar->SetPercent(FMath::Clamp(P, 0.0f, 1.0f));
		}
	}
};
