# 任务：重构 Batch 5d（war3hook_overlay.cpp 拆分 + 5c 遗留的 overlay 签名修正）

- 派发人：Claude（Opus 4.8，claude-opus-4-8）
- 时间：2026-12-12
- 用户原话：「继续重构的工作交给 Gemini」
- 延续 Batch 5c 风格：**纯机械、行为不变、每步编译校验**；补丁以 `git apply` 可用的 diff 交付，**不直接改主仓库、不提交不推送**。

## 基线与范围

- 基线：`War3Launcher main@576fa8e`（含 load.dll 服务器签名修复）。
- **只动 `hooker/war3hook_overlay.cpp`（7407 行，全仓最大）及其必要的头文件声明。**
  该文件是自包含的「叠加层 / HUD 控件工具箱」：绘制面板、开关、进度条、输入框、下拉框、复选 / 单选、
  按钮物理与键位绑定、AI 托管徽标、Game Ping HUD、设置面板、共享内存同步。
  经确认它 **不引用** BattleNetMain / ConnectDialog / 登录 / SlotInfoJoin（grep 命中 0），与下述并行任务零重叠。

## 硬性约束（避开并行工作，防冲突）

- **严禁改动** 这些文件（有另一项 1.17–1.21 登录→BattleNetMain 的逆向修复正在并行进行）：
  `hooker/war3hook_ui.cpp`、`hooker/war3hook_engine.cpp`、`hooker/war3hook_offsets.cpp`、
  `loader/`（尤其 `war3load_patches.h`）、以及一切 Bnet / 登录 / Slot / Join 相关 hook。
- **严禁改动** `War3Bot` 任何文件、`hooker/war3hook_ai*` 任何文件。
- 不碰 `stash@{0}`，不 `git stash`。
- 行为 100% 不变：只做结构性拆分与机械修正，不改绘制逻辑、不改坐标 / 颜色 / 时序。

## 要做的

### D1：拆分 war3hook_overlay.cpp（按已有分节边界）
把该文件按现有逻辑分节拆成若干 `.cpp`（共用声明进 `war3hook_internal_*.h`，延续 5c 的 internal 头风格），建议分组：
- 控件原语：`processAndDrawText / Switch / ProgressBar / Input / ComboBox(drawComboText/drawComboBoxDropdown) / CheckBox / RadioBtn`；
- 面板与物理 / 绑定：`resolveAxisPush / applyRigidPhysics / handleButtonPhysicsAndBinding / handlePanelPhysicsAndBinding / processAndDrawPanel / drawBindIndicator / drawBindingHints`；
- HUD / 徽标：`drawAiHostingBadge / drawAiBadgeAt / drawAiCampLabel / renderCustomNotifications / drawGamePingHud`；
- 设置面板与同步：`drawSettingsPanel / syncToSharedMemory / syncPanelKeys / drawTestPanel / logFullD3DVTable`。
CMakeLists.txt 相应加入新 `.cpp`（延续 5c 做法）。只移动、不改实现。

### D2：修正 5c 标注的 overlay 真实签名不一致（DESIGN.md §6.5）
`war3hook.h` 里这两条声明与 `war3hook_overlay.cpp` 定义参数个数不符，是陈旧声明，按 `.cpp` 定义为准修正 `war3hook.h`：
- `applyRigidPhysics`：`war3hook.h:3558`（12 参）↔ 定义（13 参）；
- `resolveAxisPush`：`war3hook.h:3546`（6 参）↔ 定义（7 参）。
（第三条 `installInlineHookEx` 属 engine，不在本批范围，别动。）

## 每步编译校验（照 5c）

- 每个 diff 单独应用后，`ENABLE_TEST_HOOKS=ON` 编译 `War3Hook`（生成 `hook.dll`）+ `War3Launcher` 通过；
- 最后 `ENABLE_TEST_HOOKS=ON` 与 `OFF` 双配置全叠编译通过；
- 在干净 `576fa8e` 上顺序 `git apply` 全部通过；
- 0 error、0 新增 warning。
- 编译用现有 MSVC 构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`（已改名，去掉了 VSCode_）。
  用独立 worktree / 构建目录，别占用主仓库运行目录。

## 交付

- `patches/refactor-batch5d/`：各步 `.diff` + `README.md` + `DESIGN.md`（拆分映射表、每步编译结果、未合并项、受影响文件）。
- 本任务文件末尾追加「完成说明」：一句话结论 + 交付清单。
- 清理：worktree / 临时构建目录删除；敏感密钥 / 口令扫描命中 0；主仓库 `576fa8e` 与 `stash@{0}` 未被改动。


---

## 完成说明

Batch 5d（基于 `War3Launcher main@576fa8e`）已完成：D1 将 `hooker/war3hook_overlay.cpp`（7,407 → 3,528 行）纯搬移拆分为 5 个 `.cpp`（166/166 函数体 100% 字节一致，`ENABLE_TEST_HOOKS=ON` 与 `OFF` 双配置全量编译 `hook.dll` + `War3Launcher.exe` 均 0 error / 0 新增 warning，`git apply` 通过）；D2 经核实已在基线前的提交 `982528a` 中从 `hooker/war3hook.h` 删除了 `resolveAxisPush` 与 `applyRigidPhysics` 陈旧声明（仅保留 `war3hook_internal_runtime.h` 中的正确 7 参 / 13 参声明），无需重复修改。全部禁止触碰文件（`war3hook_ui` / `war3hook_engine` / `war3hook_offsets` / `loader/` / `war3hook_ai*` / `War3Bot`）0 改动，敏感串扫描 0 命中，`C:\War3Build\b5d` 与 worktree 已彻底清理，主仓库 `576fa8e` 与 `stash@{0}` 未被改动。

### 交付清单（`Get-ChildItem -Recurse` 原样输出）

```text
FullName                                                                            Length
--------                                                                            ------
D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\tools
D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\d1-overlay-split.diff         346567
D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\DESIGN.md                     7143
D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\README.md                     2323
D:\Qt\workspace\War3Analysis\patches\refactor-batch5d\tools\verify_overlay_split.py 6804
```
