// 工程初始化工具：清理第三方模板资产、创建 FARBOUND 目录结构与蓝图/输入资产、并完成默认赋值。
//
// 用法：
//   UnrealEditor-Cmd.exe <uproject> -run=FarboundSetupCommandlet -action=cleanup
//   UnrealEditor-Cmd.exe <uproject> -run=FarboundSetupCommandlet -action=create

#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FarboundSetupCommandlet.generated.h"

UCLASS()
class UFarboundSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:

	UFarboundSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
