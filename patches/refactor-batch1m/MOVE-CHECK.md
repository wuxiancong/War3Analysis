# Grok Batch 1m 搬移核对

基线：War3Launcher `main@9a17f2e`。干净源码从共享克隆检出到 `C:\War3Build\b1m`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `NetworkManager_Commands.cpp` 有 30 个 `NetworkManager::` 定义。拆分后仍是 30，每个恰好一次。函数体逐字节相同，差异 0。返回类型包括 `void`、`bool`、`QString`、`quint32`。

| 新文件 | 定义数 |
|---|---:|
| `managers/NetworkManager_Commands.cpp` | 7 |
| `managers/NetworkManager_Commands_Room.cpp` | 7 |
| `managers/NetworkManager_Commands_Shop.cpp` | 8 |
| `managers/NetworkManager_Commands_Game.cpp` | 8 |

保留文件收注册、心跳、通用指令。Room 文件收房间 Ping、预进房、换位、指定动作、地图 CRC、启动 War3。Shop 文件收商店、头像上传、匹配。Game 文件收启动 / 读图进度、选英雄、局内聊天、翻译消息。各文件内部保持原相对顺序。切口处的空行归前一段。原文件末尾的空行跟着 `sendTranslatedMessage` 进 Game 文件。

`verify_batch1m.py` 的 Gate 2 打印了全部「函数名 → 新文件 → 起止行」。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的四个实现文件里，缺失 0。多出来的 144 行是三个新文件各自的文件头注释、重复的原 include，以及 include 后的分隔空行。

字符串字面量：基线 248，拆分后 248，缺失 0，多出 0。

`managers/NetworkManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 5 个文件。四个实现文件都是 UTF-8 无 BOM、CRLF。原 47–48 两行注释留在保留文件。

`verify_batch1m.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。四个 `NetworkManager_Commands` 源文件先编过，没有 `warning C`。第一次全量在无关文件上遇到既有的 `C1090` PDB 错误，增量重试后退出码 0，生成 `War3Launcher.exe`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `NetworkManager_Commands.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这四个 `.obj` 时会先编依赖目标，退出码 0。四个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0。`git apply` 对三个带文件末尾空行的新文件给出 whitespace 提示，文件内容与拆分树逐字节相同。

`split_batch1m.py` 对干净基线重跑后，生成的 diff 与交付的 `M1-launcher-netmgr-commands-split.diff` 逐字节相同，92686 字节。
