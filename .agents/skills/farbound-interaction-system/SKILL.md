---
name: farbound-interaction-system
description: FARBOUND UE 5.8 single-player interaction pipeline runbook (SmartObjects, NavMesh auto-approach, MotionWarping, ContextualAnimation, and Hand Two Bone IK). Use when adding new interactable objects/props, modifying UInteractionComponent or ULyraAnimInstance IK data, wiring ABP_Mannequin_Base, or running FarboundInteractionSetupCommandlet in FARBOUND.
---

# FARBOUND 交互系统研发规范与操作手册（UE 5.8）

本 Skill 固化了 `FARBOUND` 单人交互管线（M0–M5）的核心架构约束、源码/资产索引、新增可交互物体标准流程（SOP）及 UE 5.8 避坑规范。详细架构原理、状态机与调试图例请查阅 [InteractionSystem.md](../../../Docs/InteractionSystem.md)。

---

## 1. 架构总览（M0–M5）与模块边界

完整交互链路按顺序经过以下五个阶段：
1. **SmartObjects 目标发现与占位（M1）**：视线方向 + 距离加权评分、`ECC_Visibility` 穿墙 LOS 检测、Slot Claim / Release 生命周期管理。
2. **自动走近与打断（M2）**：`UNavigationSystemV1::FindPathToLocationSynchronously`（无 NavMesh 时退化直线）+ `AddMovementInput` 驱动原生 `ULyraCharacterMovementComponent` 步态；WASD / 跳跃即时打断，带卡死与超时保护。
3. **动作对齐（M3）**：`MotionWarping`（`URootMotionModifier_SkewWarp`，目标名 `InteractSyncPoint`，忽略 Z 轴）对齐站位与朝向。
4. **双端同步（M4）**：`ContextualAnimation` 驱动角色与道具双端同步播放（自动收起/恢复武器），无 CAS 或启动失败时自动回退至独立 `MotionWarping` Montage。
5. **手部实时贴合（M5）**：`UInteractionComponent` 每帧读取道具运动骨骼上的把手 Socket 世界坐标、手臂曲线权重与肘部 Pole Vector，推送至 `ULyraAnimInstance`，由 `ABP_Mannequin_Base` 后置 `Two Bone IK` 节点求解 `hand_r`。

### 模块单向依赖硬约束
- `FARBOUND` 模块依赖 `LyraGame` 模块。
- **严禁在 `LyraGame`（包括 `ULyraAnimInstance`）中 `#include` 任何 `FARBOUND` 头文件**。
- 所有交互侧数据必须通过 `ULyraAnimInstance::SetInteractRightHandIK(...)` / `ClearInteractRightHandIK()` 由 `FARBOUND` 主动推送给动画层。

---

## 2. 核心源码与资产路径索引

### 2.1 C++ 源码
| 模块 | 文件路径 | 核心类 / 职责 |
| :--- | :--- | :--- |
| `FARBOUND` | `Source/FARBOUND/Interaction/InteractionBehaviorDefinition.h` (.cpp) | `UInteractionBehaviorDefinition`：挂载在 SmartObject Slot 上，配置 CAS、双端 Montage、IK Socket/Curve、WarpTarget 与角色名称 |
| `FARBOUND` | `Source/FARBOUND/Interaction/InteractableSmartObjectActor.h` (.cpp) | `AInteractableSmartObjectActor`：可交互道具基类，挂载 `PropMesh`、`SmartObjectComponent`、`ContextualAnimComponent`，提供 `GetHandIKSocketTransform` 与 `ToggleOpenState` |
| `FARBOUND` | `Source/FARBOUND/Interaction/InteractionComponent.h` (.cpp) | `UInteractionComponent`：核心状态机（`Idle` / `Approaching` / `Playing` / `Exiting`）及 M1–M5 逻辑 |
| `FARBOUND` | `Source/FARBOUND/Character/FarboundCharacter.h` (.cpp) | `AFarboundCharacter`：挂载交互/Warping/ContextualAnim 组件、绑定 `InteractAction`、屏蔽 `Playing` 阶段移动输入 |
| `LyraGame` | `Source/LyraGame/Animation/LyraAnimInstance.h` (.cpp) | `ULyraAnimInstance`：承载 `bInteractRightHandIKEnabled`、`InteractRightHandIKAlpha`、`InteractRightHandIKLocation`、`InteractRightHandJointTargetLocation` |
| `FarboundEditor` | `Source/FarboundEditor/FarboundInteractionSetupCommandlet.h` (.cpp) | `UFarboundInteractionSetupCommandlet`（命令名 `FarboundInteractionSetup`）：离线批量生成/修复/校验 M3–M5 资产 |

### 2.2 标杆示范资产（`LockerSingleKnob_100cm` 抽屉柜）
- **角色骨架与动画蓝图**：
  - 角色网格：`/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple`（89 骨，`SK_Mannequin`）
  - 主动画蓝图：`/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base`（161 骨兼容体系，已接入后置 `Farbound_InteractRightHandIK` `Two Bone IK` 节点）
- **角色交互动画**：
  - 序列：`/Game/FARBOUND/Interaction/Animations/AS_Locker_100cm_Open_R`（已开启 `bEnableRootMotion`，含 `Interact_RightHand_IK_Alpha` 曲线）
  - 蒙太奇：`/Game/FARBOUND/Interaction/Animations/AM_Locker_100cm_Open_R`（`FullBody` Slot，含 0.00s–0.55s `MotionWarping_InteractSyncPoint`）
- **道具蓝图与动画**：
  - 蓝图：`/Game/FARBOUND/Interaction/Props/BP_LockerTest`
  - 道具 AnimBP：`/Game/FARBOUND/Interaction/Props/ABP_Locker_100cm`（`DefaultSlot -> OutputPose`）
  - 道具蒙太奇：`/Game/FARBOUND/Interaction/Props/AM_LockerMesh_100cm_Open_R`、`AM_LockerMesh_100cm_Close_R`
  - 道具网格把手 Socket：`SKM_LockerSingleKnob_100cm` 骨骼 `SK_Drawer_100cm` 下的 `Socket_Handle_R`
- **ContextualAnimation & SmartObject & Input**：
  - `CAR_Locker_100cm`、`CAS_Locker_100cm_Open`（`/Game/FARBOUND/Interaction/ContextualAnim/`）
  - `SO_Locker_100cm`（`/Game/FARBOUND/Interaction/SmartObjects/`）
  - `IA_Interact`（映射 `E` 键）、`IMC_Default`（`/Game/FARBOUND/Input/`）

---

## 3. 新增可交互物体标准流程（SOP）

新增同类可交互道具（如门、箱子、开关、拉杆等）按以下步骤推进：

1. **M0 骨架兼容与动画素材准备**：
   - 确认源动画骨架与 `/Game/Characters/Mannequins/Meshes/SK_Mannequin`（`SKM_Manny_Simple` 89 骨）及 `/Game/Characters/Heroes/Mannequin/Meshes/SK_Mannequin`（`ABP_Mannequin_Base` 161 骨）建立相互兼容（Compatible Skeletons）。
   - 将人物交互动画重定向至 `SKM_Manny_Simple`（非 `SKM_Manny`），并在新 `AnimSequence` 上开启 **`bEnableRootMotion = true`**。
     - 注：UE 5.8 的 `URootMotionModifier_SkewWarp::ProcessRootMotion` 会自动为 In-Place 零位移片段叠加插值位移，但前提是序列必须开启 `bEnableRootMotion`。
   - 在人物 `AnimSequence` 中添加浮点曲线 **`Interact_RightHand_IK_Alpha`**（抓握前平滑 `0 -> 1`，握持拉动段保持 `1`，松手脱出平滑 `1 -> 0`）。
   - 创建人物 `AnimMontage`（Slot 设为 **`FullBody`**），并在起始窗口（通常 `0.00s`–`0.55s`）挂载 `URootMotionModifier_SkewWarp`（`WarpTargetName = InteractSyncPoint`，`WarpTranslation = true`，`IgnoreZAxis = true`，`WarpRotation = true`）。
   - 在道具骨骼网格实际运动的子骨骼（如抽屉骨骼、门扇骨骼）上创建右手抓握点 **`Socket_Handle_R`**（可在动画窗口逐帧对照调整局部位置）。

2. **道具 AnimBP 与蒙太奇配置（M4）**：
   - 为新道具创建独立 `AnimBlueprint`（或复用通用道具 `ABP`），内部至少连接 `Slot 'DefaultSlot' -> OutputPose`。
   - 为道具创建开/关 `AnimMontage`（Slot = `DefaultSlot`）；若动画播完后道具需停留在打开姿势（如抽屉/门不自动回弹），务必关闭 **`Enable Auto Blend Out`**（`bEnableAutoBlendOut = false`）。

3. **ContextualAnimation 场景资产（M4）**：
   - 创建/复用 `ContextualAnimRolesAsset`（定义道具 Primary Role 与 `Interactor` Role）。
   - 创建 `ContextualAnimSceneAsset` 并为两个 Role 添加对应 Track 与 Montage。
   - **关键坐标系校验**：配置 `Interactor` Role 的 `MeshToScene` 时，注意 Manny 骨骼网格（SkeletalMesh）相对胶囊体朝向存在 **-90° Yaw** 偏置，因此面对 `-Y` 道具站位时的 `Interactor.MeshToScene` 应设为 **`Yaw = 180°`**（而非胶囊体的 `-90°`），配置后调用 **`PrecomputeData()`** 生成对齐轨道。运行时 `UInteractionComponent` 会继续通过 `ExternalWarpTargets` 传入 `ActiveSlotTransform` 覆写 `InteractSyncPoint`。

4. **SmartObjectDefinition 与道具蓝图（M1）**：
   - 创建 `SmartObjectDefinition` 资产，配置站位 Slot（本地位置与朝向——**胶囊体朝向**，例如正面站在抽屉 `+Y` 侧面对 `-Y` 时 `Yaw = -90°`）。
   - 在该 Slot 的 `BehaviorDefinitions` 中添加 **`UInteractionBehaviorDefinition`** 实例，填入 `ContextualAnimScene`、`CharacterMontage`、`ObjectMontage`、`HandIKSocketName`（默认 `Socket_Handle_R`）、`HandIKCurveName`（默认 `Interact_RightHand_IK_Alpha`）、`WarpTargetName`（默认 `InteractSyncPoint`）、`PrimaryRoleName`、`InteractorRoleName` 与 `PromptText`。
   - 创建继承自 **`AInteractableSmartObjectActor`** 的道具蓝图，设置 `PropMesh` 骨骼网格及 `AnimClass`，并在 `SmartObjectComponent` 上指定 `DefinitionRef` 指向新建的 `SmartObjectDefinition`。

5. **关卡导航与验证**：
   - 将道具蓝图放入关卡（注意检查旋转，使其 Slot 面向可行走区域）。
   - 若关卡需要障碍物自动绕行，确保放置并构建了 `NavMeshBoundsVolume`（否则系统会自动退化为直线走近）。
   - 如需离线批量验证或脚本化创建参考，参阅 `Source/FarboundEditor/FarboundInteractionSetupCommandlet.cpp`。

---

## 4. UE 5.8 关键规范与避坑

- **禁止自动开关 GUI 编辑器**：约定由用户手动开启/关闭 `UnrealEditor.exe`，Agent 严禁以后台或进程方式擅自拉起或强杀 GUI 编辑器；仅允许在编辑器关闭时按需运行 `UnrealEditor-Cmd.exe` Commandlet 或 UBT 编译。
- **UE Python API 常见坑**：
  - `unreal.Rotator(...)` 的位置参数顺序为 `(roll, pitch, yaw)`，**必须使用关键字参数** `unreal.Rotator(pitch=..., yaw=..., roll=...)`。
  - `USmartObjectComponent::definition_asset` 在 UE 5.8 已弃用，应通过 `definition_ref`（`FSmartObjectDefinitionReference`）赋值。
  - `SkeletalMesh.add_socket(sock, True)` 易产生重复命名，建议传 `False` 后配合 `rename_socket`。
  - `UInteractionBehaviorDefinition` 属性需保持 `EditAnywhere` 以便在资产/Python 编辑器中直接修改实例字段。
- **`M_Test` 关卡通病提醒**：离线 Commandlet 运行 `UnrealEditor-Cmd.exe` 时若日志出现 9 条引擎预置 `LogPhysics` CDO 报错属于引擎固有噪音，需以 `FarboundInteractionSetupCommandlet` 自身步骤输出和 `result 0` 为准。
