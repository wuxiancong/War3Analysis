# War3Launcher 崩溃：系统提交内存耗尽，QML JS 堆分配失败（0xBBADBEEF）

| 项 | 内容 |
| :--- | :--- |
| **分析模型** | Claude Opus 5.5 |
| **分析目的** | 2026-12-04 01:38:14 进局时 Launcher 崩溃（`crash_launcher.dmp`，另一个 `crash_20261204_013814_232.dmp` 为 0 字节），找原因 |
| **命名方式** | `launcher-crash-commit-limit-qv4-oom` |
| **分析时间** | 2026-12-04 |
| **验证状态** | dump 栈 + Qt5Qml 导出符号对照 + 系统提交内存计数（`Win32_OperatingSystem` / `\Memory\Committed Bytes`）。修复（加大页面文件）未做，需用户同意 |

## 1. 现场

- 主线程（tid 16068），`0xC0000005` 写 `0xBBADBEEF`，EIP `Qt5Qml.dll+0x1CADFB`（Qt 内置 WTF 的 `CRASH()`）。
- 栈（按 Qt5Qml 导出符号就近对照）：`QQmlData::signalEmitted` → `QQmlBinding::refresh/update/evaluate` → `QQmlJavaScriptExpression::evaluate` → `QV4::Function::call` → `QQmlTypeWrapper::lookupSingletonProperty` → `QObjectWrapper::getProperty` → `QObjectMethod::create` → `MemoryManager::allocObjectWithMemberData / allocString` → **`MemoryManager::allocate`** → `CRASH()`。
- 也就是：一个普通绑定刷新时 JS 堆要新块，向系统申请内存失败，Qt 直接 `CRASH()`。
- 与 2026-12-03 21:40 那次 Launcher 崩溃签名相同（`Qt5Qml.dll+0x1CADFB`、`0xBBADBEEF`），那次还没有 Mesa / 后台冻结改动。
- `War3Launcher.exe` 已带 LARGEADDRESSAWARE（32 位进程有 4 GB 地址空间），不是地址空间耗尽。

## 2. 系统提交内存（01:4x，war3 / Launcher 都没在跑）

| 项 | 值 |
| :--- | ---: |
| 物理内存 | 8191 MB（空闲 1313 MB） |
| 页面文件 | `C:\pagefile.sys` 2048 MB（峰值用 1336 MB） |
| 提交上限 | 10239 MB |
| 已提交 | **9163 MB**（剩约 1 GB） |

按进程私有提交：claude ×12 ≈ 1723 MB，Code ×9 ≈ 1354 MB，explorer 611 MB，node ×6 ≈ 400 MB，svchost ×75 ≈ 388 MB，IceDisplay（云桌面显示）385 MB。

进局时 war3 再提交约 500 MB 以上，Launcher 同时收大量 IPC 消息、刷新界面 → 提交接近上限，`VirtualAlloc(MEM_COMMIT)` 失败。

## 3. 同一根因能解释的其它崩溃

| 时间 | 进程 | 现象 |
| :--- | :--- | :--- |
| 12-03 21:40 | Launcher | 同签名 `Qt5Qml+0x1CADFB` |
| 12-03 22:51:40 | war3 | `game.dll+0x53114E`，D3D 顶点缓冲 `Lock` 返回 NULL |
| 12-04 00:40:20 | Launcher | ANGLE/WARP 渲染线程 `libGLESv2+0x12E4E6` 读 `[0x20]`（分配失败后的空指针） |
| 12-04 01:38:14 | Launcher | 本次 |

都发生在进局 / 局内高负载时；都是「分配失败 → 空指针或主动 CRASH」。根因推断为提交内存耗尽，未在崩溃瞬间直接测到提交值（dump 不含内存区域信息）。

## 4. 建议

1. **加大页面文件**（系统设置，需用户同意）：`C:\pagefile.sys` 2 GB → 系统管理，或初始 8 GB / 最大 16 GB。增大一般不用重启即可生效。
2. 测试时关掉不用的 VS Code 窗口（≈1.35 GB）；explorer 611 MB 偏高，可重启资源管理器。
3. Launcher 侧：加一个提交内存告警（剩余 < 1 GB 时写日志），下次崩溃能直接对上。
