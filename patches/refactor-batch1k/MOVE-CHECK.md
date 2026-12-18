# Grok Batch 1k 搬移核对

基线：War3Launcher `main@1d562b3`。干净源码从共享克隆检出到 `C:\War3Build\b1k`，没有使用主工作区里未提交的改动。补丁在 `core.autocrlf=true` 的检出里用 `git diff` 生成。

## 方法表

基线上 `NetworkManager_Responses.cpp` 有 16 个 `NetworkManager::` 定义，含名字里带数字的 `handleStartWar3Response`。另有匿名命名空间 1 个。拆分后仍是 16 + 1，每个恰好一次。函数体逐字节相同，差异 0。函数之间原来没有注释块。

| 新文件 | 定义数 |
|---|---:|
| `managers/NetworkManager_Responses.cpp` | 5 |
| `managers/NetworkManager_Responses_Room.cpp` | 7 |
| `managers/NetworkManager_Responses_Message.cpp` | 2 |
| `managers/NetworkManager_Responses_Error.cpp` | 2 |

保留文件收注册、心跳、房间 Ping、更新进度、机器人信息。Room 文件收进房、启动 War3、房间内动作、Ping 列表、准备列表。Message 文件收匿名命名空间、`handleMessageResponse`、`handleCustomUIMessageResponse`。Error 文件收 `handleErrorResponse`、`handleCommandResponse`。各文件内部保持原相对顺序。

## 匿名命名空间

匿名命名空间整块进入 `managers/NetworkManager_Responses_Message.cpp`，仍是匿名，一行未改。里面只有 `relayShopEvent`。全仓库检索后，调用点 9 处，全部在 `handleMessageResponse` 内。没有把它改成外部链接，也没有复制两份。本批没有新建头文件。

## 行、字符串与头文件

原文件全部行（去行尾空白）都还在拆分后的四个实现文件里，缺失 0。多出来的行是三个新文件各自的文件头注释、重复的原 include，以及分隔空行。

字符串字面量：基线 404，拆分后 404，缺失 0，多出 0。

`managers/NetworkManager.h` 与基线逐字节相同。`git diff --stat` 只列出允许的 5 个文件。

`verify_batch1k.py` 退出码 0，`RESULT: PASS`。

## 编译

MSVC 32-bit Release，`ENABLED_AI_CONTROL=ON`，`ENABLE_TEST_HOOKS=ON`，构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。全量编译退出码 0，生成 `War3Launcher.exe`。四个 `NetworkManager_Responses` 源文件没有 `warning C`。日志里只有 `AiControlManager.cpp` 的两条既有 `warning C4573`。同一套 MSVC 参数单独编译基线 `NetworkManager_Responses.cpp` 也没有警告。

MinGW 32-bit Release 构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编这四个 `.obj` 时会先编依赖目标，退出码 0。四个源文件没有 `warning:`。

命令、退出码和与本批文件有关的行在 `README.md`。构建过程会改写 `translations_new/`，核对前已还原，没有进入补丁。

## 补丁

干净基线上 `git apply --check`、`git apply --cached --check` 和 `git apply` 退出码都是 0，stderr 为空。应用后的 `CMakeLists.txt` 和四个实现文件与拆分树逐字节相同。

`split_batch1k.py` 对干净基线重跑后，生成的 diff 与交付的 `K1-launcher-netmgr-responses-split.diff` 逐字节相同，155216 字节。
