// 图工具命令集：导出蓝图图结构、断开指定函数调用节点的执行链。
//
// 用法示例：
//   UnrealEditor-Cmd.exe <uproject> -run=FarboundGraphCommandlet -path=/Game/.../ABP_Mannequin_Base -action=dump
//   UnrealEditor-Cmd.exe <uproject> -run=FarboundGraphCommandlet -path=/Game/.../ABP_Mannequin_Base -action=bypass -names="UpdateMovement,UpdateVelocity"

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FarboundGraphCommandlet.generated.h"

UCLASS()
class UFarboundGraphCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:

	UFarboundGraphCommandlet();

	virtual int32 Main(const FString& Params) override;
};
