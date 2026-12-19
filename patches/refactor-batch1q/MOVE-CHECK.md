# Grok Batch 1q 搬移核对

基线：War3Launcher `main@1c151fa`。干净源码从共享克隆检出到 `C:\War3Build\b1q`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `RoomManager_Players.cpp` 有 31 个 `RoomManager::` 定义。拆分后仍是 31，每个恰好一次。函数体逐字节相同，差异 0。

| 新文件 | 定义数 |
|---|---:|
| `managers/RoomManager_Players.cpp` | 17 |
| `managers/RoomManager_Players_Rank.cpp` | 9 |
| `managers/RoomManager_Players_Stats.cpp` | 5 |

保留文件收玩家查询、主机判定、弹窗状态和准备状态日志。Rank 文件收段位表和天梯档案请求。Stats 文件收查看战绩、详细战绩请求和三个回包处理。各文件内部保持原相对顺序。切口处的空行归前一段。

`verify_batch1q.py` 的 Gate 2 打印了全部「函数名 → 新文件 → 起止行」。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的三个实现文件里，缺失 0。多出来的 76 行是两个新文件各自的文件头注释和重复的原 include。

字符串字面量：基线 218，拆分后 218，缺失 0，多出 0。

`managers/RoomManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 4 个文件。三个实现文件都是 UTF-8 无 BOM、CRLF。原 include 里 `MapManager.h` 仍是三次。基线文件以 `}` + CRLF 结尾；`_Stats.cpp` 保持同一结尾。保留文件和 `_Rank.cpp` 以 `}` + CRLF + 空行结束。

`verify_batch1q.py` 退出码 0，`RESULT: PASS`。

## 编译

C: 剩余空间不够放下完整 MSVC 构建，构建目录改到 `D:\War3Build-b1q`。MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，Ninja `-j2`，目标 `War3Launcher`。三个 `RoomManager_Players` 源文件先编过，没有 `warning C`。第一次全量在无关文件上遇到 `C1090`，增量重试退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `RoomManager_Players.cpp` 也没有警告。

MinGW 32-bit Release 构建目录同样在 `D:\War3Build-b1q`。Ninja 编这三个 `.obj` 时会先编依赖目标，退出码 0。三个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。`git apply` 对 `_Rank.cpp` 文件末尾空行给出 whitespace 提示，文件内容与拆分树逐字节相同。

`split_batch1q.py` 对干净基线重跑后，生成的 diff 与交付的 `Q1-launcher-roomplayers-split.diff` 逐字节相同，42156 字节。
