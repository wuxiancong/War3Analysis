# Refactor Grok Batch 1d — 设计说明 (`DESIGN.md`)

- **批次**：把 `War3Bot/components/StatsPage.qml` 后半段三个内联组件拆成独立 QML，零可见行为变化
- **基线**：`War3Bot main@7d1e3fc`
- **不改**：`War3Launcher`、任何 `.cpp` / `.h`、`CMakeLists.txt`、其他 QML

## 1. 模块划分

| 新文件 | 根元素 | 根 id | 职责 |
|---|---|---|---|
| `components/stats/HeroSkillEquipPanel.qml` | `Rectangle` | `hsep` | 当前秒的技能格、加点高亮和 6 格物品栏 |
| `components/stats/PacketStreamPanel.qml` | `Rectangle` | `psp` | 动作包过滤、统计概览、列表滚动，以及最大化弹窗 |
| `components/stats/TrajMap.qml` | `Rectangle` | `tm` | 小地图轨迹、缩放平移、时间窗口，以及最大化弹窗里的播放条 |

`StatsPage.qml` 顶部增加 `import "stats"`。三个类型名不变，原来的实例化语句保持原样。`resources.qrc` 在 `components/StatsPage.qml` 后面登记这三个文件。

拆完后 `StatsPage.qml` 为 2787 行。前半段的 JS 计算函数和主布局留在原文件。

## 2. 外层依赖怎么注入

三个组件原本写在 `StatsPage.qml` 里面，除了已经显式传入的 `page`，还直接看见外层的颜色和 `rootWindow`：

| 组件 | 原来裸用的外层名字 |
|---|---|
| `HeroSkillEquipPanel` | `clrBorder`、`clrPrimary`、`rootWindow` |
| `PacketStreamPanel` | `clrBorder`、`clrPrimary`、`clrTextDim`、`rootWindow` |
| `TrajMap` | `clrBorder`、`clrPrimary`、`clrTextMain`、`clrTextDim`、`rootWindow` |

拆出后这些名字改成组件自己的根属性，数值仍绑到 `page`。`page` 为空时用与 `StatsPage` 相同的初始值，避免加载瞬间多出一条空对象告警。五个实例化点本来就写着 `page: statsPage`，调用处不用再加绑定。

其余对局数据、时间轴和格式化函数本来就是 `page.xxx` / `hsep.page.xxx` / `psp.page.xxx` / `tm.page.xxx`，没有改调用形式。

`TrajMap` 画布函数里还有一个同名的本地 `getRealMovement`，函数体只有一行，转调 `page.getRealMovement`。它挡住了外层同名函数，所以没有把它改成裸调用，也没有再声明一份属性。

C++ 上下文属性白名单（本批三个新文件都没有直接用到，校验脚本仍按这个名单放行）：`war3bot`、`logger`、`matchStats`、`dbAdmin`、`testResults`。

## 3. 反向接口

外层继续调用的成员都留在新文件根元素上：

| 调用点 | 成员 | 根上的声明 |
|---|---|---|
| `popupPsp.resetScrollOnOpen()` | 方法 | `function resetScrollOnOpen` |
| `mapBox.topBarH` / `mapBox.botBarH` / `mapBox.height` | 属性 | `topBarH`、`botBarH`；`height` 是 `Rectangle` 自带的 |
| `onMaximizeRequested` | 信号 | `signal maximizeRequested` |
| `page` / `maxi` | 属性 | 原来就有，原样保留 |

根元素仍然只有原来的那一个 `id`，没有再加第二个。

## 4. 导入和资源路径

导入顺序与 `StatsPage.qml` 的版本号一致：`QtQuick 2.15`、需要时 `QtQuick.Controls 2.15`、`QtQuick.Layouts 1.15`，最后才是相对导入。

- `HeroSkillEquipPanel` 只用 QtQuick 和 Layouts。
- `PacketStreamPanel` 和 `TrajMap` 还用 Controls，并通过 `import ".."` 使用 `components/` 里的 `CusButton`、`CustomComboBoxComponent`。
- 小地图贴图本来就是 `qrc:/images/dota683_minimap.png`，移到 `components/stats/` 后路径不用改。三个新文件里没有指向 `images/` 的相对路径。

`import ".."` 会看到 `StatsPage.qml`，但新文件不创建 `StatsPage`，类型是用到才加载，不会在加载面板时把页面再拉进来。

## 5. 疑似 bug（原样保留，未改）

1. **画布里的 `getRealMovement` 只是转发。** `TrajMap` 在绘制函数内部又声明了一个同名函数，体只有 `return page.getRealMovement(mvList, maxTime)`。真正的轨迹计算仍在 `StatsPage` 的同名函数里。拆分时两边都原样保留。
2. **颜色属性在 `page` 为空时用初始字面量。** 这是为了保住「未赋值时不读空对象」。五个实例都传入了 `page`，正常路径读的是宿主页上的颜色，不是这些字面量。

## 6. 需要审核人实机验证的点

合入后执行。任一项不通过则整批不合入。本批没有启动 bnetd、War3Bot、War3Launcher 或 war3。

- `War3Bot\test\scripts\Test-BotPages.ps1`：全部 9 个主页面加载，截图不空白，0 条 QML 运行时警告或报错。
- 手动打开「对局统计」，点选一条历史对局：
  - `HeroSkillEquipPanel` 能画出技能和装备。
  - `PacketStreamPanel` 和 `pktPopup` 能滚动、过滤。
  - `TrajMap` 和 `mapPopup` 能绘制、缩放、重置。
