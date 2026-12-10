# 读图崩溃：CScreenFrame 尚未创建时 `mov edx, [eax]` 读空指针

| 项 | 内容 |
| :--- | :--- |
| **分析模型** | Grok 4.7 |
| **分析目的** | 解释 `crash_20261209_041343_801.dmp`，并把已有的 1.27 读图框架补丁扩到实际在跑的 1.26 |
| **命名方式** | `war3-loading-screen-frame-null-crash` |
| **分析时间** | 2026-12-09 |
| **验证状态** | MiniDump 异常记录 + 1.26 `game.dll` 反汇编 + `versions` 下 11 个 `game.dll` 签名扫描。补丁改为按签名打，不再写死 1.27 |
| **结论** | 读图界面初始化用参数 0 去取 `CGlueMgr+0x16C` 的 `CScreenFrame`（只取不建）。自动开局时这个框架有时还不存在，返回 NULL，下一条 `mov edx, [eax]` 崩溃。1.27 上同一处已有 `push 0 → push 1` 补丁；本局是 1.26.0.6401，旧补丁直接跳过 |

## 1. 现场

`C:\War3Run\War3Launcher\crash_20261209_041343_801.dmp`，hook VEH 写的 MiniDump。

- 异常 `0xC0000005`，读 `0x00000000`，线程 16272
- EIP `0x02B23E56` = `C:\War3Run\iCCup Warcraft III\game.dll+0x5A3E56`（基址 `0x02580000`）
- `EAX = 0`，指令是 `mov edx, [eax]`，下一条是 `mov eax, [edx+0xD0]` / `call eax`
- 该 `game.dll` 与 `versions\1.26.0.6401\game.dll` 相同（12,042,240 字节，MD5 `BA5A2FE39F08A8272DDB1A45DFB62569`）
- 时间线：04:13:33 `/start`，04:13:34 注入 hook，04:13:43 崩溃。启动器按 1.22a+ 的 `war3.exe` 偏移注入（1.27/1.28 偏移都不匹配）

崩溃点所在函数从 `game.dll+0x5A38F0` 开始（`mov eax, 0x426C` / `__chkstk`），引用字符串 `LoadingBackground`、`LoadingBar`、`LoadingBarText`、`LoadingProgressBar`。返回地址 `game.dll+0x5C94A0`，是调用方对虚表 `+0xDC` 的 `call edx` 返回处。

## 2. 空指针从哪来

优选基址 `0x6F000000` 下的指令（1.26 RVA）：

```
5A3E42  push 0
5A3E44  fstp dword ptr [imm]
5A3E4A  call 0x593390          ; CGlueMgr 单例（CGlueMgr.cpp，对象 0x1AC，全局 0x6FACCC44）
5A3E4F  mov ecx, eax
5A3E51  call 0x60A6E0          ; CScreenFrame.cpp，ret 4，吃掉上面的 push 0
5A3E56  mov edx, [eax]         ; EAX=0 时崩溃
5A3E58  mov ecx, eax
5A3E5A  mov eax, [edx+0xD0]
5A3E60  call eax
```

`0x60A6E0` 把 `ecx` 当 this，看 `[this+0x16C]`：

- 已有框架：直接返回它，不再看参数
- 还没有，且参数为 0：返回 NULL（只取不建）
- 还没有，且参数非 0：`operator new(0x1B0)` 后调用构造函数 `0x629170`，写入 `[this+0x16C]`

所以 `push 0` 的含义是「只要现成的」。框架已存在时改成 `push 1` 仍然走第一条，行为不变；不存在时才会新建。

## 3. 各版本 RVA

签名在每个 `game.dll` 里最多一处。`push` 是待改字节，`crash` 是 `mov edx, [eax]`。

| 版本 | push 0 RVA | 崩溃 RVA | 形态 |
| :--- | :--- | :--- | :--- |
| 1.0.17.5988 | — | — | 无此签名 |
| 1.0.20.6048 | — | — | 无此签名 |
| 1.20.4.6074 | — | — | 无此签名 |
| 1.21.0.6263 | — | — | 无此签名 |
| 1.22.0.6328 | `0x594052` | `0x594066` | `push 0; fstp; call; mov ecx,eax; call; mov edx,[eax]; mov ecx,eax; mov eax,[edx+0xD0]; call eax` |
| 1.23.0.6352 | `0x595B72` | `0x595B86` | 同上 |
| 1.24.1.6374 | `0x5A4562` | `0x5A4576` | 同上 |
| 1.24.4.6387 | `0x5A45E2` | `0x5A45F6` | 同上 |
| 1.25.1.6397 | `0x5A3C12` | `0x5A3C26` | 同上 |
| 1.26.0.6401 | `0x5A3E42` | `0x5A3E56` | 同上。本 dump |
| 1.27.0.52240 | `0x2BD95E` | `0x2BD982` | `push 0; 两次 mov [imm],0; call; mov ecx,eax; call; mov ecx,eax; mov edx,[eax]; call [edx+0xD0]` |

1.27 的崩溃点就是源码里原来写死的 `game.dll+0x2BD982`。那条补丁用版本字符串判断，只处理 `1.27.0.52240`，1.26 会打日志后跳过。1.0–1.21 的 `game.dll` 里也有 `LoadingBackground` / `LoadingMeleeBackground` 字符串，但没有上面两条指令序列，这次补丁不会改它们。

## 4. 修复

`patchGameLoadingScreenFrameGuard()` 改为在 `game.dll` 的 `.text` 里扫上面两条签名，命中则把 `push 0` 改成 `push 1`。1.21 及更早扫不到就跳过。已是 `push 1` 时不重复写。
