# 静默进房弹窗

- 分析模型：Grok 4.7
- 分析目的：启动到进房的模态框怎么拦，才不会卡住静默进房
- 命名方式：沿用 `GameBnetBadPassDialog__`（24 字符）。建议名 `GameStartupPopupFilter__`，做进同一个 `DialogShow` 钩子
- 分析时间：2026-12-13
- 正文：`war3-startup-popup-dialogs.md`

```mermaid
flowchart TD
  start[进程启动] --> snd[声音初始化 1.27 的 0x339DF0]
  snd --> bits{状态字 bit0 / bit1}
  bits -->|bit0 为 0| base[SOUND_BASESERVICES_FAILED]
  bits -->|仅 bit1 为 0| d3[SOUND_3D_PROVIDER_FAILED]
  bits -->|都在且回退| fall[SOUND_BASESERVICES_FELLBACK]
  base --> show[DialogShow]
  d3 --> show
  fall --> show
  menu[主菜单] --> show
  login[战网登录回包] --> show
  join[进房] --> show
  show --> gate{isSilentMode}
  gate -->|假 含录像 loadfile| draw[原样显示]
  gate -->|真| key{调用点前的 mov ecx 键}
  key -->|三条 SOUND_*| ok[ret 0x14 当作确定 声音保持关]
  key -->|可重试的 NETERROR / 房间已满| retry[ret 0x14 并上报 Launcher]
  key -->|版本 CD-Key 地图损坏 未知键| report[不吞 显示并上报]
  key -->|ERROR_ID_BADPASSWORD| bad[现有逻辑 吞掉并上报密码错误]
  ok --> room[继续进房]
  retry --> room
```

截图那一句对应 `SOUND_BASESERVICES_FAILED`（中文未从 MPQ 对字节，推测）。没有 `-nosound`。`nosoundwarn` 在注册表里，弹窗点不读它。

11 个版本的入口都是这一处 `DialogShow`。1.22–1.26 钩 6 字节，其余钩 5 字节。不要再挂第二个钩子。

## 补核与实现（Claude Opus 5.5，2026-12-13）

```mermaid
flowchart TD
  hook[DialogShow 钩子] --> log[每个框记键名 🪟 Dialog]
  log --> s{静默 且 非录像}
  s -->|是 且 SOUND_ 三条| skip[ret 0x14 当作确定]
  s -->|否 或 其他键| old[原逻辑不变]
  skip --> v[11 版 call 后都不读 EAX 已逐版核]
```

当天 06:59 那局卡在主菜单构造之前（日志只有 Alt+B 重试），旧钩子没记键名，原因没有证实；现在每个框都会记下键名。
