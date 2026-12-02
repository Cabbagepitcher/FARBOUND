# FARBOUND

UE 5.8 C++ 工程，目标是把 **Lyra Starter Game 的动画系统**迁移过来，并尽可能把状态更新、武器层、脚步等逻辑 C++ 化。

迁移依据：`lyra-animation-migration` skill 文档（阶段 0 → A → B → C → D → E）。

## 环境

- 引擎：UE 5.8（`D:\Epic Games\UE_5.8`）
- 源工程：`D:\UE_Project\LyraStarterGame`
- 本工程：`D:\ueproject\FARBOUND`

## 模块

| 模块 | 类型 | 作用 |
|---|---|---|
| `FARBOUND` | Runtime | 主模块：角色、GameMode、武器动画组件、脚步组件、调试工具 |
| `LyraGame` | Runtime | 兼容模块：`ULyraAnimInstance`、`ULyraCharacterMovementComponent`、`UPhysicalMaterialWithTags` |
| `FarboundEditor` | Editor | 编辑器工具：图导出 / 图修改命令集 |

> `LyraGame` 的模块名和类名**不要改**：迁移来的 11 个 AnimBP 父类写死为 `/Script/LyraGame.LyraAnimInstance`。

## 编译

```powershell
& 'D:\Epic Games\UE_5.8\Engine\Build\BatchFiles\Build.bat' FARBOUNDEditor Win64 Development `
  -Project="D:\ueproject\FARBOUND\FARBOUND.uproject" -WaitMutex -NoHotReload -NoHotReloadFromIDE
```

编辑器开着时会触发 Live Coding 互斥，必须带 `-NoHotReloadFromIDE`。

## 运行

```powershell
& 'D:\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe' `
  'D:\ueproject\FARBOUND\FARBOUND.uproject' -game -windowed -resx=1280 -resy=720
```

操作：`WASD` 移动、鼠标视角、`Space` 跳跃、`1/2/3/4` 切换 Rifle / Pistol / Shotgun / Unarmed。

## 控制台变量

| CVar | 默认 | 说明 |
|---|---|---|
| `LyraAnim.NativeAnimState` | 1 | 接管模式：C++ 原生状态写回 AnimBP 同名变量。**默认开启**，因为对应 BP 函数已被断开 |
| `LyraAnim.CompareAnimState` | 0 | 逐帧对拍原生值与 AnimBP 变量，差异输出 `[CompareAnim]` |
| `LyraAnim.Probe` | 1 | 每 60 帧输出原生状态 `[AnimProbe3]` |
| `Farbound.SpawnSurfaceTest` | 0 | 在角色前方生成三块不同物理材质的测试地板 |

## 已迁移内容

### 资产（阶段 A）
- `Characters/Heroes/Mannequin` 全部动画资产（含 22 个 TurnLeft/Right 序列）
- 武器动画蒙太奇、脚步音频、物理材质、武器骨骼网格
- 清除了 463 个序列上的 `AnimationModifiersAssetUserData` 绑定
- 批量加载校验：928 个资产全部加载，0 依赖缺失

### 动画状态层（阶段 B）
- `ULyraAnimInstance::NativeThreadSafeUpdateAnimation` 计算 16 项状态
- 已接管（BP 函数已断开）：`UpdateLocationData`、`UpdateAimingData`、`UpdateCharacterStateData`
- 未接管（仍在蓝图）：`UpdateVelocityData`、`UpdateAccelerationData` 等，因为涉及方向枚举与迟滞逻辑

### 武器层（阶段 C）
- `UWeaponAnimComponent`：切层流程 = 旧层卸下蒙太奇 → Unlink → Link → 新层装备蒙太奇
- 四把武器层实测全部挂载成功

### 脚步（阶段 D）
- `UFootstepNotify`（C++）+ `UFootstepAudioComponent`
- 表面选择：`Surface.*` Tag → 材质名关键字 → 默认集合
- 玻璃材质实测切换到 `Lyra_Plyr_Foot_Glass_*` 样本

## 内容目录约定

```
Content/
  FARBOUND/
    Characters/   BP_FarboundCharacter            # 角色蓝图（输入资产在这里赋初值）
    Player/       BP_FarboundPlayerController
                  BP_FarboundPlayerState
    Game/         BP_FarboundGameMode
                  BP_FarboundGameState
    Input/        IA_Move / IA_Look / IA_Jump / IA_Weapon1~4
                  IMC_Default                     # 默认输入映射
  Characters/
    Heroes/       Lyra 迁移过来的动画资产（Mannequin、武器、脚步等）
    Mannequins/   官方第三人称模板的骨骼网格（只保留 Meshes）
```

关卡 `M_Test` 的 `WorldSettings.DefaultGameMode` 指向 `BP_FarboundGameMode`。

## 输入

Enhanced Input，资产全部在 `Content/FARBOUND/Input`：

| IA | 键位 | 说明 |
|---|---|---|
| `IA_Move` | WASD | Axis2D，W/S 经 Swizzle 到 Y，S 取反，A 取反 |
| `IA_Look` | MouseXY | Axis2D，Y 取反 |
| `IA_Jump` | Space | Bool |
| `IA_Weapon1~4` | 1/2/3/4 | Bool，切 Rifle/Pistol/Shotgun/Unarmed |

C++ 角色用 `DefaultMappingContext` + 各 `UInputAction*`（`EditDefaultsOnly`）暴露给蓝图赋初值，不在 C++ 里硬编码资产路径。

## 工程初始化工具

```powershell
# 清理第三方模板资产（保留 Characters/Mannequins/Meshes）
UnrealEditor-Cmd.exe <uproject> -run=FarboundSetupCommandlet -action=cleanup

# 创建 FARBOUND 目录结构与蓝图/输入资产并完成默认赋值
UnrealEditor-Cmd.exe <uproject> -run=FarboundSetupCommandlet -action=create
```

## 编辑器工具

```powershell
# 导出蓝图图结构
UnrealEditor-Cmd.exe <uproject> -run=FarboundGraphCommandlet `
  -path=/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base -action=dump

# 断开指定 BP 函数调用（可多个，逗号分隔）
UnrealEditor-Cmd.exe <uproject> -run=FarboundGraphCommandlet `
  -path=/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base `
  -action=bypass -names="UpdateVelocityData,UpdateAccelerationData"
```

导出结果在 `Saved/GraphDump/`。

## 验收记录

| 项 | 结果 |
|---|---|
| 编译 | `Result: Succeeded` |
| 资产加载 | 928 / 928，无依赖缺失 |
| 对拍 | 3800+ 帧仅启动首帧 1 处差异 |
| 武器层 | 四层 `LinkAnimClassLayers ... -> ..._0` |
| 脚步 | 玻璃/默认表面音效正确切换 |
| 运行时 | 无 Fatal / Ensure |

## 已知取舍

- `UpdateVelocityData` / `UpdateAccelerationData` 仍在蓝图：方向枚举带迟滞（`CardinalDirectionDeadZone`、`UseCurrentDirection`），逐位复刻风险高
- `UpdateRootYawOffset` / `AimYaw` 依赖状态机事件，保留在蓝图（skill 文档也建议如此）
- 未接入 GAS，`GameplayTag_IsADS` / `TimeSinceFiredWeapon` 恒为默认值
