# Grok Batch 1l 搬移核对

基线：War3Launcher `main@108ca55`。干净源码从共享克隆检出到 `C:\War3Build\b1l`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `GameManager.cpp` 有 121 个 `GameManager::` 定义，另有静态成员 `ZH_HERO_NAMES`。拆分后仍是 121 + 1，每个恰好一次。函数体逐字节相同，差异 0。构造、析构和 `GameManager &GameManager::instance()` 都在保留文件里。

| 新文件 | 定义数 |
|---|---:|
| `managers/GameManager.cpp` | 14 + `ZH_HERO_NAMES` |
| `managers/GameManager_Notify.cpp` | 23 |
| `managers/GameManager_Pick.cpp` | 45 |
| `managers/GameManager_Stats.cpp` | 27 |
| `managers/GameManager_Heroes.cpp` | 12 |

保留文件收单例、生命周期、刷新与等待计时器。Notify 文件收 DLL 通知进来、更新状态并发信号，含 `nmTeamHeroPoolTrigger`。Pick 文件收选英雄状态、CM / XL / SD / AR 查询、轮次、倒计时文字、首选阵营。Stats 文件收每个玩家的战绩、金钱、物品、死亡 / 离开时间、APM。Heroes 文件收英雄阵营、属性、名字、图标、对位。各文件内部保持原相对顺序。切口处的空行归前一段。

`verify_batch1l.py` 的 Gate 2 打印了全部「函数名 → 新文件 → 起止行」。`getHeroTeam` 落在 Heroes 文件，与 `getLocalPlayerTeam` 分开识别。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的五个实现文件里，缺失 0。多出来的 64 行是四个新文件各自的文件头注释、重复的原 include，以及分隔空行。

字符串字面量：基线 352，拆分后 352，缺失 0，多出 0。

`managers/GameManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 6 个文件。五个实现文件都是 UTF-8 无 BOM、CRLF、文件末尾换行。

`verify_batch1l.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。全量编译退出码 0，生成 `War3Launcher.exe`。五个 `GameManager` 源文件没有 `warning C`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `GameManager.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这五个 `.obj` 时会先编依赖目标，退出码 0。五个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0，stderr 为空。应用后的 `CMakeLists.txt`、`GameManager.h` 和五个实现文件与拆分树逐字节相同。

`split_batch1l.py` 对干净基线重跑后，生成的 diff 与交付的 `L1-launcher-gamemanager-split.diff` 逐字节相同，121390 字节。
