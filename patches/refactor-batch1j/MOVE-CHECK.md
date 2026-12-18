# Grok Batch 1j 搬移核对

基线：War3Launcher `main@2411da0`。干净源码从 `git archive 2411da0` 解到 `C:\War3Build\b1j`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `ClientManager.cpp` 实际有 59 个 `ClientManager::` 定义（含构造与析构），任务粗量写的是 57。另有 2 个文件内自由函数。拆分后仍是 59 + 2，每个恰好一次。函数体连同紧贴的前置注释逐字节相同，差异 0。唯一改动的定义行是 `applyDirectConnectForLocalHost` 去掉 `static`。

| 新文件 | 定义数 |
|---|---:|
| `managers/ClientManager.cpp` | 17 |
| `managers/ClientManager_Rooms.cpp` | 17 |
| `managers/ClientManager_Chat.cpp` | 10 |
| `managers/ClientManager_Auth.cpp` | 11 |
| `managers/ClientManager_Bnftp.cpp` | 6 |

`ClientManager_Rooms.cpp` 收 `displayedBotServerName`（保持 `static`）以及房间列表、Ping、状态解析。`ClientManager_Chat.cpp` 收 `createChatCommandPacket` 和 `handleChatEvent` 到 `joinChannel`。`ClientManager_Auth.cpp` 收认证流程，以及 `checkRevisionFlat`、`extractMPQNumber`。`ClientManager_Bnftp.cpp` 收图标/文件时间处理和 BNFTP 横幅后的下载函数。各文件内部保持原相对顺序。

原文件末尾没有换行。最后一行 `}` 属于 `statusToString`，因此 `ClientManager_Rooms.cpp` 同样不以换行结束。

## 跨文件自由函数

`applyDirectConnectForLocalHost` 在基线里只定义于 `ClientManager.cpp`，调用点是 `login`、`registerAccount`、`startBnftpDownload`。拆分后定义留在保留文件，声明放进 `managers/ClientManager_internal.h`。保留文件和 `ClientManager_Bnftp.cpp` 都包含该头。`displayedBotServerName` 只被 `onBotInfosUpdated` 使用，跟着进入 Rooms 文件，仍是 `static`。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的实现文件里。缺失的一行是原来的 `static void applyDirectConnectForLocalHost(...)`，由去掉 `static` 的同名定义接替。多出来的行是文件头注释、重复的原 include / 已注释的性能宏块、新头内容，以及两处 `#include "../managers/ClientManager_internal.h"`。

字符串字面量：基线 466，拆分后 466，缺失 0，多出 0。

`managers/ClientManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 7 个文件。

`verify_batch1j.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。第一次全量编译在五个 `ClientManager` 源文件编过之后，因 PDB 接口错误中断。随后增量重编退出码 0，生成 `War3Launcher.exe`。重编日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `ClientManager.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这五个 `.obj` 时会先编依赖目标，退出码 0。五个 `ClientManager` 源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。应用后的 `CMakeLists.txt`、五个实现文件和新头与拆分树逐字节相同。`git apply` 报告两处原有行尾空白，没有改内容。

`split_batch1j.py` 对干净基线重跑后，生成的 diff 与交付的 `J1-launcher-clientmanager-split.diff` 逐字节相同，181214 字节。
