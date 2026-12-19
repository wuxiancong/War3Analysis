# Grok Batch 1n 搬移核对

基线：War3Launcher `main@4c7e4bd`。干净源码从共享克隆检出到 `C:\War3Build\b1n`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `NetworkManager_Helpers.cpp` 有 38 个 `NetworkManager::` 定义。拆分后仍是 38，每个恰好一次。函数体逐字节相同，差异 0。`getRegistrationStateString` 的返回类型 `QString` 单独在定义上一行，核对时把这一行算进该函数。

| 新文件 | 定义数 |
|---|---:|
| `managers/NetworkManager_Helpers.cpp` | 18 |
| `managers/NetworkManager_Helpers_Strings.cpp` | 10 |
| `managers/NetworkManager_Helpers_BotStatus.cpp` | 10 |

保留文件收 CRC、地址、房间游戏状态、套接字事件槽、`dumpGlobalConstStringMap`，以及 `ENABLE_TEST_HOOKS` 整块。Strings 文件收注册状态、消息类型判断、指令标志、游戏 / 机器人状态、游戏模式、错误码转字符串。BotStatus 文件收服务器标签、机器人信息行、状态文本、推到游戏界面、回复查询。各文件内部保持原相对顺序。切口处的空行归前一段。`replyBotStatusQuery` 后面的两个空行跟着进入 BotStatus 文件。

`verify_batch1n.py` 的 Gate 2 打印了全部「函数名 → 新文件 → 起止行」。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的三个实现文件里，缺失 0。多出来的 96 行是两个新文件各自的文件头注释、重复的原 include，以及 include 后的分隔空行。

字符串字面量：基线 278，拆分后 278，缺失 0，多出 0。

`managers/NetworkManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 4 个文件。三个实现文件都是 UTF-8 无 BOM、CRLF。原 47–48 两行注释留在保留文件。

`verify_batch1n.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。三个 `NetworkManager_Helpers` 源文件先编过，没有 `warning C`。第一次全量在无关文件上遇到 `C1051`，删掉过期 PDB 后增量重试退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `NetworkManager_Helpers.cpp` 也没有警告。保留文件在去掉 `ENABLE_TEST_HOOKS` 后单独编译，退出码 0，没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这三个 `.obj` 时会先编依赖目标，退出码 0。三个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。`git apply` 对两个带文件末尾空行的新文件给出 whitespace 提示，文件内容与拆分树逐字节相同。

`split_batch1n.py` 对干净基线重跑后，生成的 diff 与交付的 `N1-launcher-netmgr-helpers-split.diff` 逐字节相同，59782 字节。
