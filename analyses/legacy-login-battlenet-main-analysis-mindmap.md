# 导图：1.17–1.21 登录成功后不构造 BattleNetMain

- **分析模型**：Grok 4.7
- **目的**：登录成功到 BattleNetMain 的门闩，以及为什么 ConnectDialog `ret4` 不是断点
- **命名**：`legacy-login-battlenet-main-analysis-mindmap.md`
- **时间**：2026-12-12

```mermaid
flowchart TD
    Root["登录成功但不构造 BattleNetMain"]
    Root --> Chain["切屏链在主菜单上，不在 ConnectDialog 渲染里"]
    Root --> Refute["ret4 假设不成立"]
    Root --> Fix["修复：旧四版调用一次请求切屏 0x0F"]

    Chain --> Ev["主菜单事件 0x1F"]
    Ev --> Gate["测试 this+0x5DC"]
    Gate -->|非 0| Stay["留在连接阶段，Progress 135 为 0"]
    Gate -->|0| Push["push 0x0F"]
    Push --> Req["请求切屏：写 this+0x250，拆掉 this+0x5FC"]
    Req --> CS["ChangeScreen 0x0F"]
    CS --> Factory["BattleNetMainFrame 工厂"]
    Factory --> Ctor["构造函数 mov esi, vtable = Progress 135"]

    Refute --> Render["+0x24 是基类绘制"]
    Render --> Same["1.0.17 到 1.21 都是 0xBFC0"]
    Render --> NoCall["绘制函数不调用请求切屏"]
    Refute --> SameGate["1.22 到 1.27 也是 +0x5DC==0 再 push 0x0F"]
    SameGate --> Works["它们同样 ret4 仍能进主菜单"]

    Fix --> Only["只打 1.0.17 / 1.0.20 / 1.20.4 / 1.21.0"]
    Fix --> Once["登录证明成功且 BattleNetMain 未构造时调用一次"]
    Fix --> Guard["this+0x5D0 非 0 时该调用直接返回"]
    Fix --> NoTouch["不改 1.22–1.27，也不把 ret4 改回去"]
```
