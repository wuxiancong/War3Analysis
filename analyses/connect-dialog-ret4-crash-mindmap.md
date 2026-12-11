# 导图：`Code:305` 连接弹窗 `ret4` 与战网连接失败崩溃（全 11 版本）

- **分析模型**：Antigravity (Gemini)
- **目的**：可视化呈现崩溃根因、`ConnectDialog` 及 4 个 `ret4` 界面的全版本核验结论与修复路径
- **命名**：`connect-dialog-ret4-crash-mindmap.md`
- **时间**：2026-12-11

```mermaid
flowchart TD
    Root["战网连接失败 2.2s 崩溃 (0xC0000005, EIP=0x1, ESP=0x0019EFB8)"]
    Root --> DumpVer["转储版本核验: SizeOfImage=0xBB5000 -> 实际为 1.26.0.6401 (非 1.27)"]
    Root --> Disprove["推翻原推测: +0x24 ret4 全 11 版本 ABI 安全"]
    Root --> TrueCause["真实根因: hookGameBnetBadPassDialog__ 5 字节截断"]

    Disprove --> V24["ConnectDialog +0x24 = CLayoutFrame::Render (void __thiscall, ret 4)"]
    Disprove --> Callers["调用点: 根渲染 & 子帧递归均不读取 EAX"]
    Disprove --> Other4["另 4 个 ret4 界面 (150/175/210/245): 全 11 版同源 +0x24 -> ABI 安全"]

    TrueCause --> Path["连接失败路径: 0x62A6FB -> 0x5B7148 -> 0x5AFE60 -> 0x5B01EA call 0x55CEB0 (DialogShow)"]
    TrueCause --> Split["1.22~1.26 入口: 56 57 8B FA 85 FF (6 字节) 被硬编码 5 字节切碎 85 FF"]
    TrueCause --> Tramp["跳板变成 56 57 8B FA 85 E9 rel32 -> 0x85 吞并 jmp 0xE9 -> 栈/控制流破坏 -> EIP=0x1"]
    TrueCause --> Safe5["1.0.17~1.21 & 1.27 入口: 55 8B EC 56 57 (5 字节) 未截断"]

    TrueCause --> Fix["G1 修复方案 (根因修复 + 方案 B 联动)"]
    Fix --> Fix1["hookGameBnetBadPassDialog__: 首字节 0x56 用 6 字节, 0x55 用 5 字节"]
    Fix --> Fix2["非 BadPass 错误弹窗且 ConnectDialog 已 ret4: 立即还原虚表 + 上报 LSC_ERR_BATTLENET_CONNECT_FAILED (439)"]
    Fix --> Fix3["看门狗因 isError=true 自动解除; Launcher G2 立即停转圈; 玩家可见真实错误弹窗"]
```
