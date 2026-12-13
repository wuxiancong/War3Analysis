# Refactor Batch 6d — 补丁应用与校验说明 (`README.md`)

本目录包含 Refactor Batch 6d 的 4 份 `RoomComponent.qml` 核心拆页补丁（零可见行为变化）、六重门禁自动化校验脚本与核对文档。

## 交付清单

| 顺序 | 补丁文件 | 适用仓库与基线 | 说明 |
|---|---|---|---|
| 1 | `D1-room-list-action-bar.diff` | `War3Launcher` (`main@e57ce81`) | 抽出 `bottomActionBarContainer` → `components/room/RoomListActionBar.qml` |
| 2 | `D2-room-list-view.diff` | `War3Launcher`（叠在 D1 上） | 抽出 `roomListView` → `components/room/RoomListView.qml` |
| 3 | `D3-room-referee-area.diff` | `War3Launcher`（叠在 D2 上） | 抽出 `refereeArea`（含 `launchGameTimer`）→ `components/room/RoomRefereeArea.qml` |
| 4 | `D4-room-lobby-view.diff` | `War3Launcher`（叠在 D3 上） | 抽出 `lobbyView` + `PlayerSlot` → `components/room/RoomLobbyView.qml` |
| — | `tools/verify_batch6d.py` | 通用 | 6 项硬门禁自动校验脚本（搬移等价 / LHS 左值 / 正反向作用域 / import / ListElement / 单一根 id） |
| — | `MOVE-CHECK.md` | — | D1–D4 逐块六重门禁核对记录 |
| — | `DESIGN.md` | — | 层次图、`property alias` 完整清单与实机验证清单 |

---

## 应用顺序（基于 `War3Launcher main@e57ce81`）

```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\D1-room-list-action-bar.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\D2-room-list-view.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\D3-room-referee-area.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch6d\D4-room-lobby-view.diff
```

---

## 干净基线顺序 `git apply --check` / `git apply` 原样输出

```text
HEAD is now at e57ce81 重构 Batch 6c：房间页拆出 4 个视图；QML 警告落盘；新增 ui roomview 测试命令
D1-room-list-action-bar.diff apply --check exit: 0
D1-room-list-action-bar.diff apply exit: 0
D2-room-list-view.diff apply --check exit: 0
D2-room-list-view.diff apply exit: 0
D3-room-referee-area.diff apply --check exit: 0
D3-room-referee-area.diff apply exit: 0
D4-room-lobby-view.diff apply --check exit: 0
D4-room-lobby-view.diff apply exit: 0
 M components/RoomComponent.qml
 M qml.qrc
?? components/room/RoomListActionBar.qml
?? components/room/RoomListView.qml
?? components/room/RoomLobbyView.qml
?? components/room/RoomRefereeArea.qml
```

---

## 编译与门禁汇总

- **War3Launcher**（MSVC 32-bit Release / Ninja `-j2`，目标 `War3Launcher`）：D1 全量编译（2m52s）及 D2/D3/D4 增量 `rcc` + 链接全部通过，0 error、0 新增 warning。
- **六重门禁（`verify_batch6d.py`）+ `qmllint`**：D1–D4 全部 6 项门禁 0 失败、`qmllint` 新文件与 `RoomComponent.qml` 均退出 0。

---

## 回滚方式

```powershell
git apply -R D4-room-lobby-view.diff D3-room-referee-area.diff D2-room-list-view.diff D1-room-list-action-bar.diff
```
