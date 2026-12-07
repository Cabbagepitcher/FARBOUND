#pragma once

#include "CoreMinimal.h"
#include "Commandlets/Commandlet.h"

#include "FarboundInteractionSetupCommandlet.generated.h"

/**
 * 离线生成与校验 M3/M4/M5 交互资产：
 * 1. 开启 AS_Locker_100cm_Open_R 的 RootMotion
 * 2. 为 AM_Locker_100cm_Open_R 挂载 MotionWarping SkewWarp NotifyState
 * 3. 创建抽屉 ABP_Locker_100cm（DefaultSlot -> OutputPose）并绑定到 BP_LockerTest，微调 Socket_Handle_R
 * 4. 创建/修正 CAR_Locker_100cm 与 CAS_Locker_100cm_Open（含 MeshToScene 朝向与 PreviewData）并预计算对齐轨道
 * 5. 将 CAS_Locker_100cm_Open 绑定回 SO_Locker_100cm 的 InteractionBehaviorDefinition
 * 6. 在 ABP_Mannequin_Base 的 AnimGraph 幂等接入后置右手 TwoBoneIK（M5）并编译校验
 */
UCLASS()
class FARBOUNDEDITOR_API UFarboundInteractionSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:

	UFarboundInteractionSetupCommandlet();

	virtual int32 Main(const FString& Params) override;
};
