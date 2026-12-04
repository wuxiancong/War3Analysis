# 退出 war3 崩溃（主菜单失效子树）思维导图

- 模型：Claude Opus 5.5 ｜ 目的：定位并修复退出崩溃 ｜ 命名：war3-exit-crash-mainmenu-stale-subtree ｜ 时间：2026-12-03

```mermaid
mindmap
  root((退出崩溃 game.dll+0x5F83F5 读 NULL+8))
    现场
      crash_20261203_220201_435.dmp
      主线程 MasterCleanupProcess
      hook.dll 不在栈顶
    时间线
      21:48:19 构造主菜单 0x0FCA00B0
      21:48:21 静默拦截注销 引用 16→17
      之后 Launcher setSilentMode false
      22:02:00 destroyMainMenuFrame 因 silentMode=false 直接 return
      22:02:01 卸掉 MainMenuUIUnregister 钩子
      22:02:01.435 崩溃
    链路 1.26
      0x601160 根帧遍历 D8(1)
      0x606918 call Unregister 0x601520
      0x5FF890 子帧递归 D8(0)
      0x5FA790 帧名注销
      0x5F9260 找节点 返回 NULL
      0x5F83F0 unlink 读 [NULL+8]
    全版本
      1.0.17~1.21 内联 0x01126E
      1.22~1.26 独立 unlink 函数
      1.27 0x0A08A0
      全部不判空 与版本无关
    修复
      g_mainMenuDestroyIntercepted 记住拦截过
      退出时继续拦截 return 1
      退出时保留 Unregister 钩子
      拦截过就跳过 destroyMainMenuFrame
      FreeLibrary 路径不变
```
