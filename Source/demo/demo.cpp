// Copyright Epic Games, Inc. All Rights Reserved.

#include "demo.h"
#include "Modules/ModuleManager.h"

// 声明 demo 为主游戏模块：引擎启动时加载本模块，
// 模块名 "demo" 与 .uproject 中 Modules 配置对应。
IMPLEMENT_PRIMARY_GAME_MODULE( FDefaultGameModuleImpl, demo, "demo" );
