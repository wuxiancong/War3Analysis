# Launcher 崩溃（提交内存耗尽）思维导图

- 模型：Claude Opus 5.5 ｜ 目的：01:38:14 Launcher 崩溃原因 ｜ 命名：launcher-crash-commit-limit-qv4-oom ｜ 时间：2026-12-04

```mermaid
mindmap
  root((Launcher 崩溃 Qt5Qml+0x1CADFB 0xBBADBEEF))
    栈
      绑定刷新
      lookupSingletonProperty
      QV4 MemoryManager allocate
      分配失败 CRASH
    排除
      主线程 不是跨线程 JS
      LARGEADDRESSAWARE 4GB
      QML 没有无限拼接字符串
    系统提交内存
      上限 10239 MB
      已提交 9163 MB 无游戏时
      页面文件只有 2 GB
      claude 1.7G Code 1.35G explorer 611M
    同根因
      12-03 21:40 Launcher 同签名
      12-03 22:51 war3 D3D Lock NULL
      12-04 00:40 ANGLE 空指针
    建议
      页面文件 改系统管理或 8~16 GB
      关不用的 VS Code
      Launcher 提交内存告警日志
```
