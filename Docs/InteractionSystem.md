# FARBOUND 交互系统架构文档（M0–M5）

## 1. 概述与设计目标

`FARBOUND` 交互系统面向 UE 5.8.1 单人开放世界动作体验，搭建在 Lyra 移动组件（`ULyraCharacterMovementComponent`）与 Lyra 动画实例（`ULyraAnimInstance` / `ABP_Mannequin_Base`）之上，目标是以**数据驱动 + 组件解耦**的方式实现自然、稳定且可扩展的人机/人物-场景交互。

当前系统已完成 **M0 → M5** 全链路闭环，并以 `FreeSampleAnimationSet` 中的单把手 100cm 抽屉柜（`LockerSingleKnob_100cm`）在测试关卡 `M_Test` 完成实机 PIE 验证：

- **M0（素材与骨架底座）**：三骨架兼容体系、重定向至 `SKM_Manny_Simple`、Root Motion 启用、抓握 IK 权重曲线与道具把手 Socket 标定。
- **M1（SmartObjects 目标发现与占位）**：视线评分、防穿墙 LOS 校验、Slot Claim/Release 与交互行为配置资产化。
- **M2（NavMesh 自动走近与打断）**：`UNavigationSystemV1` 寻路、`AddMovementInput` 复用原生步态、WASD/跳跃即时打断及超时/卡死保护。
- **M3（MotionWarping 动作对齐）**：基于 `URootMotionModifier_SkewWarp` 在动画起始窗口收敛站位与朝向，兼容 In-Place 零位移片段。
- **M4（ContextualAnimation 双端同步）**：角色与道具同步触发、运行时 `ExternalWarpTargets` 覆写对齐点、自动收放武器与失败回退通道。
- **M5（Two Bone IK 手部实时贴合）**：读取抽屉运动把手实时世界坐标与曲线权重，在 `ABP_Mannequin_Base` 后置求解右手 IK 并约束肘部极向量。

---

## 2. 整体架构与状态机

### 2.1 交互状态机与执行流（`UInteractionComponent`）

```mermaid
flowchart TD
    Idle["Idle 状态\n(按 FocusScanInterval=0.1s 被动扫描最佳候选 + 青色调试标)"]
    Pressed["玩家按下 E 键\n(AFarboundCharacter::OnInteractPressed -> TryInteract)"]
    DistCheck{"水平距离 <= DirectInteractDistance (80cm)\n且朝向偏差 <= ArrivalYawThreshold (15°)?"}
    Approaching["Approaching 状态\n(NavMesh寻路 / 直线退化 -> AddMovementInput -> 终点插值转向)"]
    Interrupt{"玩家 WASD/跳跃打断\n或超时(4.5s)/卡死(0.7s)?"}
    Playing["Playing 状态\n(锁定移动输入 + 收武器 -> 启动 CAS / 回退 Montage -> 每帧更新 Hand IK)"]
    EndTrigger{"OnLeftSceneDelegate\n或 BlendingOut / 超时(6.0s) / 再按 E 取消"}
    Exiting["Exiting / FinishInteraction\n(清除 IK -> 恢复武器与旋转标记 -> 正常完成时 ToggleOpenState -> MarkSlotAsFree)"]

    Idle --> Pressed
    Pressed -->|"Claim 成功"| DistCheck
    DistCheck -->|"是（直进）"| Playing
    DistCheck -->|"否（自动走近）"| Approaching
    Approaching --> Interrupt
    Interrupt -->|"是"| Exiting
    Interrupt -->|"到达站位与朝向容忍区"| Playing
    Playing --> EndTrigger
    EndTrigger --> Exiting
    Exiting --> Idle
```

### 2.2 跨模块单向依赖边界（`FARBOUND` → `LyraGame`）

项目中 `FARBOUND` 依赖 `LyraGame`，**反向严禁依赖**。因此 M5 的手部 IK 数据采用“主动推送”设计：

```mermaid
flowchart LR
    Prop["AInteractableSmartObjectActor\nPropMesh / Socket_Handle_R"] -->|"每帧读取世界坐标"| IC["UInteractionComponent\n(FARBOUND)\n采样曲线 + 计算肘部 Pole Vector"]
    IC -->|"SetInteractRightHandIK(...)"| LAI["ULyraAnimInstance\n(LyraGame)\n暴露只读蓝图变量"]
    LAI -->|"bInteractRightHandIKEnabled\nInteractRightHandIKAlpha\nInteractRightHandIKLocation\nInteractRightHandJointTargetLocation"| ABP["ABP_Mannequin_Base\nPost-Slot Two Bone IK (hand_r)"]
```

---

## 3. 分阶段详细设计（M0–M5）

### M0：素材收集、骨架兼容与标定
- **三骨架兼容体系**：
  1. `/Game/Characters/Mannequins/Meshes/SK_Mannequin`（89 骨，对应角色实际使用的 `SKM_Manny_Simple`）
  2. `/Game/Characters/Heroes/Mannequin/Meshes/SK_Mannequin`（161 骨，对应 `ABP_Mannequin_Base`）
  3. `/Game/FreeSampleAnimationSet/Demo/Mannequins/Meshes/SK_Mannequin`（161 骨，动作包源骨架）
- **人物动画处理**：
  - 将 `LockerSingleKnob_100cm_Open_R` 重定向到 `SKM_Manny_Simple`，生成 `AS_Locker_100cm_Open_R`，并开启 **`bEnableRootMotion = true`**。
  - 在 `AS_Locker_100cm_Open_R` 添加浮点曲线 `Interact_RightHand_IK_Alpha`：`[0.00, 0.65, 0.80, 1.20, 1.38, 2.00] -> [0, 0, 1, 1, 0, 0]`（对应伸手接触、拉抽屉全贴合、松手回落三阶段）。
  - 创建人物蒙太奇 `AM_Locker_100cm_Open_R`，挂载于 **`FullBody`** Slot。
- **道具把手标定**：
  - 在 `SKM_LockerSingleKnob_100cm` 的抽屉运动骨骼 `SK_Drawer_100cm` 下添加 `Socket_Handle_R`，局部偏移 `(2.6, 1.1, -0.3)` cm，使手掌实际握持位置与抽屉拉手严丝合缝。

### M1：SmartObjects 目标发现、评分与占位
核心实现在 `UInteractionComponent::FindBestCandidate` 与 `TryInteract`：
- **检索范围**：以角色为中心、水平半径 `SearchRadius = 350.0f`、半高 `SearchHalfHeight = 150.0f` 查询 `USmartObjectSubsystem`。
- **视点与角度过滤**：优先通过 `APlayerController::PlayerCameraManager` 获取摄像机位置与朝向；要求目标相对视点点积 `>= MinViewDot (0.25f)`。
- **综合评分公式**：
  $$\text{Score} = 0.7 \times \text{ViewDotScore} + 0.3 \times \text{DistanceScore}$$
  其中默认权重为 `ViewScoreWeight = 0.7f`、`DistanceScoreWeight = 0.3f`。
- **穿墙校验（LOS）**：`PassesLineOfSightCheck` 使用 `ECC_Visibility` 通道从摄像机发射射线至目标边界点/Slot 位置，防止隔墙误触。
- **占位生命周期**：交互触发时调用 `MarkSlotAsClaimed`，仅向交互行为定义为 `UInteractionBehaviorDefinition` 的 Slot 发起；交互结束或被中途打断时统一经 `ReleaseClaimedSlot` 调用 `MarkSlotAsFree` 释放。

### M2：自动走近、旋转接管与打断保护
核心实现在 `UInteractionComponent::BeginApproach` 与 `TickApproach`：
- **路径规划**：调用 `UNavigationSystemV1::FindPathToLocationSynchronously` 获取 NavMesh 路径点（可绕行障碍物）；若当前关卡尚未构建 NavMesh（例如测试初始 `M_Test` 时），平滑退化为直线走近 Slot。
- **原生移动驱动**：通过 `Character->AddMovementInput(MoveDir, InputScale)` 驱动 `ULyraCharacterMovementComponent`，接近终点（`SlowdownDistance = 90.0f` 内）线性减速至最低 `MinApproachInputScale = 0.35f`，确保起步、奔跑、减速停步均复用 Lyra 原生步态混合。
- **旋转接管与终点对齐**：
  - 进入走近时 `SaveAndOverrideMovementSettings()` 保存原有的 `bUseControllerRotationYaw` 与 `bOrientRotationToMovement`，并将前者置 `false`、后者置 `true`，让角色面朝寻路方向移动。
  - 水平距离进入 `ArrivalDistanceThreshold (25.0f)` 后停止位移，关闭 `bOrientRotationToMovement`，以 `FinalTurnInterpSpeed = 10.0f` 平滑插值对准 Slot 朝向，直至偏航角误差 `<= ArrivalYawThreshold (15.0°)`。
- **实时打断与容错**：
  - `AFarboundCharacter` 在 `Approaching` 状态下收到有效移动输入（`MoveAxis.SizeSquared() > 0.04f`）或跳跃输入，立即调用 `CancelInteraction()` 将控制权还给玩家。
  - 若触发总时长超过 `ApproachTimeoutSeconds (4.5f)`，或 `StuckTimeoutSeconds (0.7f)` 内水平推进不足 `StuckMinMoveDistance (8.0f)`，自动判定卡死并安全退出。

### M3：MotionWarping 对齐与 In-Place Root Motion 兼容
- **Warp 窗口**：`AM_Locker_100cm_Open_R` 在 `[0.00s, 0.55s]` 区间配置了 `URootMotionModifier_SkewWarp`，同步点名称为 `InteractSyncPoint`，启用平移与旋转 Warp 并开启 `bIgnoreZAxis = true`。
- **零位移 In-Place 动画为何可被 SkewWarp 正常纠偏**：
  UE 5.8 中 `URootMotionModifier_SkewWarp::ProcessRootMotion` 针对“片段本身 Root Bone 无平移增量（`TotalRootMotionWithinWindow.GetTranslation().IsNearlyZero()`）”做了原生适配，会通过 Easing 插值直接补充所需位移偏移量；**唯一前提是源 `AnimSequence` 必须开启 `bEnableRootMotion = true`**，否则提取不到 Root Motion 轨道，Modifier 不会生效。
- **独立回退通路**：`StartInteractionPlayback` 先尝试 M4 `ContextualAnimation`；若目标缺少场景资产或绑定失败，则自动执行 `TryStartFallbackMotionWarpingMontage`，直接对角色 `UMotionWarpingComponent` 注入 `ActiveSlotTransform` 并同步触发道具的 `ObjectMontage`。

### M4：ContextualAnimation 双端同步与武器管理
- **资产结构**：`CAR_Locker_100cm`（角色定义：`Locker` 与 `Interactor`）+ `CAS_Locker_100cm_Open`（双端序列、对齐轨与预处理数据）。
- **坐标空间关键差异（`MeshToScene` vs `Slot`）**：
  - SmartObject Slot 位于 **Actor / Capsule 空间**（Manny 站在抽屉 `+Y` 侧面对 `-Y` 时，`Slot Yaw = -90°`）。
  - ContextualAnimation 的 `MeshToScene` 位于 **SkeletalMesh 空间**；由于 UE Manny 骨骼网格相对胶囊体前向存在 `-90°` 偏移，因此在 `CAS_Locker_100cm_Open` 中 `Interactor.MeshToScene` 需设为 **`Yaw = 180°`、`Location = (0, 113, 0)`** 并执行 `PrecomputeData()`。
  - 运行时启动场景时，`TryStartContextualAnimation` 构造 `ExternalWarpTargets` 将 `InteractSyncPoint` 覆写为运行时的 `ActiveSlotTransform`，确保站在任意旋转的道具前都能精准对齐。
- **道具状态与保持姿势**：`ABP_Locker_100cm`（`DefaultSlot -> OutputPose`）配合关闭了 `bEnableAutoBlendOut` 的 `AM_LockerMesh_100cm_Open_R`，使抽屉在动画结束后保持打开状态；正常结束时 `FinishInteraction(false)` 调用 `SmartActor->ToggleOpenState()` 翻转开关状态。
- **武器自动收放**：若 `bUnequipWeaponDuringInteract = true`，进入 `Playing` 前通过 `UWeaponAnimComponent` 暂存当前武器类型并切换至 `Unarmed`，退出时通过 `RestoreWeaponIfNeeded()` 自动恢复。
- **安全兜底**：正常依赖 `PlayerCAComp->OnLeftSceneDelegate` 触发结束，同时提供 `PlayingSafetyTimeoutSeconds = 6.0f` 超时强制恢复机制，避免任何异常导致角色锁死。

### M5：手部实时贴合（Two Bone IK）
- **C++ 实时推送（`UInteractionComponent::UpdateInteractHandIK`）**：
  1. 通过 `AInteractableSmartObjectActor::GetHandIKSocketTransform("Socket_Handle_R")` 获取抽屉把手实时世界坐标。
  2. 读取角色动画当前帧曲线 `Interact_RightHand_IK_Alpha`，结合实际 `hand_r` 与把手距离（超过 `HandIKMaxErrorDistance = 35cm` 时按线性衰减保护，防止异常拉伸）后，以 `HandIKAlphaInterpSpeed = 18.0f` 平滑插值出 `CurrentHandIKAlpha`。
  3. 计算肘部极向量点：`upperarm_r` 世界坐标 + 角色空间偏移 `RightElbowJointTargetLocalOffset (-20, 35, -15)` cm（后 20cm、右 35cm、下 15cm）。
  4. 调用 `ULyraAnimInstance::SetInteractRightHandIK(bEnabled, HandleWorldLoc, JointTargetWorldLoc, CurrentHandIKAlpha)` 写入动画实例。
- **AnimBP 后置求解（`ABP_Mannequin_Base`）**：
  - 在主状态机与 Montage Slot 输出进入最终 `Output Pose` 之前，串联：
    `Local To Component -> Two Bone IK (NodeComment: Farbound_InteractRightHandIK) -> Component To Local -> Output Pose`。
  - 节点关键参数：`IKBone = hand_r`，`EffectorLocationSpace = BCS_WorldSpace`，`JointTargetLocationSpace = BCS_WorldSpace`，`bTakeRotationFromEffectorSpace = false`（只吸附位置，保留原动捕细腻的手腕与手指握持姿态）。
- **为何当前采用 `Two Bone IK` 而非直接上 `Control Rig`**：
  - 对于单手抓握把手这类局部末端修正，`Two Bone IK` 只需约束 `upperarm_r -> lowerarm_r -> hand_r` 三节骨骼，CPU 开销极低、节点参数直观、无需维护额外的 Control Rig 资产。
  - 更重要的是，我们已经把“交互逻辑计算”与“骨骼求解器”通过 `ULyraAnimInstance` 的 4 个变量彻底解耦。后续若需要处理双手搬运、身体前倾脊柱联动、头部注视或全身 Full-Body IK（FBIK），只需在 `ABP_Mannequin_Base` 中将后置 `Two Bone IK` 节点替换为 `Control Rig` 节点即可无缝升级，**C++ 交互框架几乎零改动**。

---

## 4. 核心代码与资产清单

### 4.1 关键 C++ 类与主要属性
| 类名 | 文件路径 | 核心成员与配置默认值 |
| :--- | :--- | :--- |
| `UInteractionComponent` | [InteractionComponent.h](file:///d:/ueproject/FARBOUND/Source/FARBOUND/Interaction/InteractionComponent.h) | `SearchRadius=350`, `DirectInteractDistance=80`, `ArrivalDistanceThreshold=25`, `ArrivalYawThreshold=15°`, `ApproachTimeoutSeconds=4.5`, `StuckTimeoutSeconds=0.7`, `HandIKAlphaInterpSpeed=18`, `HandIKMaxErrorDistance=35`, `RightElbowJointTargetLocalOffset=(-20,35,-15)` |
| `UInteractionBehaviorDefinition` | [InteractionBehaviorDefinition.h](file:///d:/ueproject/FARBOUND/Source/FARBOUND/Interaction/InteractionBehaviorDefinition.h) | `ContextualAnimScene`, `CharacterMontage`, `ObjectMontage`, `HandIKSocketName="Socket_Handle_R"`, `HandIKCurveName="Interact_RightHand_IK_Alpha"`, `WarpTargetName="InteractSyncPoint"`, `PrimaryRoleName="Locker"`, `InteractorRoleName="Interactor"` |
| `AInteractableSmartObjectActor` | [InteractableSmartObjectActor.h](file:///d:/ueproject/FARBOUND/Source/FARBOUND/Interaction/InteractableSmartObjectActor.h) | `RootScene`, `PropMesh`, `SmartObjectComponent`, `ContextualAnimComponent`, `bIsOpened`, `ToggleOpenState()`, `GetHandIKSocketTransform()` |
| `AFarboundCharacter` | [FarboundCharacter.h](file:///d:/ueproject/FARBOUND/Source/FARBOUND/Character/FarboundCharacter.h) | 挂载 `InteractionComponent`, `MotionWarpingComponent`, `ContextualAnimComponent`；绑定 `InteractAction` |
| `ULyraAnimInstance` | [LyraAnimInstance.h](file:///d:/ueproject/FARBOUND/Source/LyraGame/Animation/LyraAnimInstance.h) | `bInteractRightHandIKEnabled`, `InteractRightHandIKAlpha`, `InteractRightHandIKLocation`, `InteractRightHandJointTargetLocation` |
| `UFarboundInteractionSetupCommandlet` | [FarboundInteractionSetupCommandlet.h](file:///d:/ueproject/FARBOUND/Source/FarboundEditor/FarboundInteractionSetupCommandlet.h) | 离线 6 步资产生成、Splicing 与校验 Commandlet |

### 4.2 UE 资产清单
| 资产类型 | 内容路径 | 用途说明 |
| :--- | :--- | :--- |
| 角色网格 | `/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple` | 角色实际使用的 89 骨骨架网格 |
| 角色 AnimBP | `/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base` | 主动画蓝图（含后置 `Two Bone IK` 节点） |
| 角色动画 | `/Game/FARBOUND/Interaction/Animations/AS_Locker_100cm_Open_R` | 重定向后开门/开柜动画（含 `RootMotion` 与 IK 曲线） |
| 角色蒙太奇 | `/Game/FARBOUND/Interaction/Animations/AM_Locker_100cm_Open_R` | `FullBody` Slot 蒙太奇（含 `SkewWarp` 0.00–0.55s） |
| 道具 AnimBP | `/Game/FARBOUND/Interaction/Props/ABP_Locker_100cm` | 抽屉专用动画蓝图（`DefaultSlot -> OutputPose`） |
| 道具蒙太奇 | `/Game/FARBOUND/Interaction/Props/AM_LockerMesh_100cm_Open_R` / `_Close_R` | 道具开/关蒙太奇（开柜关闭 AutoBlendOut） |
| 道具蓝图 | `/Game/FARBOUND/Interaction/Props/BP_LockerTest` | 测试可交互抽屉柜实例模板 |
| 上下文角色/场景 | `/Game/FARBOUND/Interaction/ContextualAnim/CAR_Locker_100cm` / `CAS_Locker_100cm_Open` | 双端角色绑定与预计算对齐场景 |
| 智能对象定义 | `/Game/FARBOUND/Interaction/SmartObjects/SO_Locker_100cm` | Slot 站位 `(0, 113, 0) Yaw=-90°` 与行为挂载点 |
| 输入配置 | `/Game/FARBOUND/Input/IA_Interact` / `IMC_Default` | `E` 键触发交互 |
| 测试关卡 | `/Game/Map/M_Test` | 放置 `BP_LockerTest_01`（位置 `(-480, 0, 0)`，`Yaw=-90°`） |

---

## 5. 调试可视化图例（`bDrawDebug = true`）

运行 PIE 时，开启 `UInteractionComponent::bDrawDebug` 会在场景绘制以下辅助标记：

| 颜色与形状 | 出现阶段 | 含义说明 |
| :--- | :--- | :--- |
| **青色球**（半径 14cm）+ **青色箭头**（长 60cm） | `Idle` | 被动扫描选中的最佳候选 SmartObject Slot 站位与目标朝向 |
| **黄色折线 / 路径点球**（半径 8cm）+ **黄色箭头**（长 75cm） | `Approaching` | NavMesh（或直线回退）剩余走近路径点与终点朝向 |
| **绿色球**（半径 16cm）+ **绿色箭头**（长 70cm） | `Playing` | 当前已 Claim 且正在执行同步播放的 Slot 站位与朝向 |
| **粉红 / 洋红球（`FColor::Magenta`）**（半径 4cm） | `Playing`（`IKAlpha > 0.01`） | **右手 IK Effector 目标点**——道具运动骨骼上 `Socket_Handle_R` 的实时世界坐标，`hand_r` 会动态吸附到该点 |
| **橘色球（`FColor::Orange`）**（半径 3cm） | `Playing`（`IKAlpha > 0.01`） | **右手 IK 肘部极向量点（Joint Target / Pole Vector）**——基于 `upperarm_r` 加上角色局部偏移 `(-20, 35, -15)` cm 算出，指示右肘向外后下方弯曲，防止肘关节反折或穿模 |

---

## 6. 新增可交互物体指南与离线配置工具

### 6.1 接入新道具的标准清单
1. 将角色交互动作重定向至 `SKM_Manny_Simple`，开启 `bEnableRootMotion = true`，制作 `Interact_RightHand_IK_Alpha` 曲线与 `FullBody` 蒙太奇（含 `SkewWarp` 窗）。
2. 为道具网格运动骨骼添加 `Socket_Handle_R`，制作道具 `AnimBP`（`DefaultSlot -> OutputPose`）与道具 `Montage`。
3. 制作 `ContextualAnimRolesAsset` 与 `ContextualAnimSceneAsset`（注意 `Interactor.MeshToScene` 的骨骼朝向 `-90°` 补偿并执行 `PrecomputeData()`）。
4. 制作 `SmartObjectDefinition`，填入站位 Slot 与 `UInteractionBehaviorDefinition`。
5. 新建 `AInteractableSmartObjectActor` 子类蓝图，绑定 `PropMesh`、`AnimClass` 与 `SmartObjectComponent.DefinitionRef`。

### 6.2 离线 Setup Commandlet 用法
编辑器**关闭状态**下，可使用 `FarboundInteractionSetupCommandlet` 一键重跑或校验 M3–M5 标杆资产与 `ABP_Mannequin_Base` 图表接线：

```powershell
& "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "d:\ueproject\FARBOUND\FARBOUND.uproject" -run=FarboundInteractionSetup -unattended -nop4
```

详细实现见 [FarboundInteractionSetupCommandlet.cpp](file:///d:/ueproject/FARBOUND/Source/FarboundEditor/FarboundInteractionSetupCommandlet.cpp)。

---

## 7. 避坑记录与后续演进路线

### 7.1 已解决的关键踩坑
- **UE 5.8 编辑器进程控制**：不要在外部命令行后台强起 `UnrealEditor.exe`，所有需要用户观测的操作均由用户手动开关编辑器，AI 仅在编辑器关闭时执行编译或 `UnrealEditor-Cmd.exe` Commandlet。
- **UE Python API 坑点**：`unreal.Rotator(pitch=..., yaw=..., roll=...)` 必须显式命名参数；`SmartObjectComponent` 应设置 `definition_ref`；`add_socket(sock, False)` 配合 `rename_socket` 防止重复创建插槽。
- **`UInteractionBehaviorDefinition` 可编辑性**：字段统一使用 `EditAnywhere` 而非 `EditDefaultsOnly`，确保直接在 `SmartObjectDefinition` 实例面板与自动化脚本中可读可改。

### 7.2 后续待打磨与演进方向
1. **关卡导航网格补全**：在 `M_Test` 及正式关卡放置并构建 `NavMeshBoundsVolume`，即可激活 M2 的障碍物绕行寻路（当前无 Volume 时自动走直线回退）。
2. **背向摄像机退出时的视角平滑**：目前 `Playing` 退出时会直接恢复原 `bUseControllerRotationYaw = true`，若玩家背对抽屉按下交互，退出瞬间角色会立即转回摄像机方向；后续可在 `Exiting` 增加短暂混合/自由相机或延迟恢复控制朝向。
3. **轻 / 重交互分层**：当前管线针对“站定双手/单手对准类重交互”（抽屉、开门、箱子）；未来采集地面小物、快速按钮等可增加“移动中上半身 Layered Blend + 轻量化 IK”快速通道。
4. **Control Rig / FBIK 升级**：保留 `ULyraAnimInstance` 当前推送接口，把 `ABP_Mannequin_Base` 末端的 `Two Bone IK` 替换为 `Control Rig`，即可扩展脊柱跟随、双手同步与头部视线追踪。
