// Fill out your copyright notice in the Description page of Project Settings.


#include "MyUIBase.h"

// 构造函数：只转发给父类初始化器，不做任何业务逻辑。
// 注意：此时 BindWidget 还没有绑定（m_score / m_pbar 均为 null），
// 构造/初始化阶段不要碰控件；初始显示值由 AMyPlayerController 在创建 UI 后推送。
UMyUIBase::UMyUIBase(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}
