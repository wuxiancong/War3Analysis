# AI 测试模式下英雄信息面板缺少英雄名与等级经验条（`SimpleHeroLevelBar`）

- **分析时间**：2026-12-05
- **适用版本**：Warcraft III 1.26.0.6401（英文版客户端 `iCCup Warcraft III` + 中文版地图 `DotA v6.83d.w3x`）
- **状态**：已定位根因、已修复并实测截图验证通过

---

## 一、现象

在 AI 测试模式下进入 `DotA v6.83d.w3x` 选出斧王后，底部单位信息面板中：

- 英雄头像、血蓝（`625/625`、`234/234`）、攻击（`Damage`）、护甲（`Armor`）、三围（`Strength/Agility/Intelligence`）、状态栏（`Status`）、物品栏、技能栏均正常显示；
- **唯独属性面板上方（`Damage` / `Strength` 之上，约 `y=788~820`）为一片纯黑（`RGB(0,0,0)`），英雄名（`SimpleNameValue`）和紫色等级经验条（`SimpleHeroLevelBar`）完全不显示**；
- 同屏其他原生 UI 中文文本同样缺失：左上角按钮只显示 `(F9)`（少了「地图信息」）、右上角只显示 `v6.83d`（少了「中文版」）、点击泉水时泉水名称（「生命之泉」）也为空白。

---

## 二、排除过程（A/B 实测推翻早期假设）

早期猜测认为该问题是 AI 路径（`aiSelectHero`）只加选不清选造成的多选态所致，经实测截图逐项排除：

| 对照实验 | 现象 | 排除结论 |
|---|---|---|
| `pick axe` 后、**未开启 `-ai on`** | 已无英雄名与 `SimpleHeroLevelBar` | 与 `-ai on` / `aiSelectHero` 无关 |
| 按 `F1` 单选英雄 | 仍无英雄名与 `SimpleHeroLevelBar` | 与多选态无关 |
| 未开 AI + `-ui off` / `-ui free`（关闭全部 hook 自定义 D3D 绘制并释放贴图） | `y=788~820` 仍为 100% 纯黑 | 与 `hook.dll` 自定义 UI 遮挡 / D3D8 状态污染无关 |
| 手动点击泉水 | 泉水名字（「生命之泉」）同样消失 | 非英雄专属问题，所有纯中文单位名均丢失 |
| 从泉水切回、手动点击左上角英雄头像（纯原生单选） | 仍无英雄名与 `SimpleHeroLevelBar` | 彻底排除选区残留 |

---

## 三、根因定位（`game.dll` 反汇编 + 运行时内存实证）

### 3.1 `game.dll`（1.26.0.6401）对象结构

- `CGameUI + 0x3C4` → `CInfoPanel`
- `CInfoPanel + 0x130` → `CInfoPanelUnitDetail`（在 `0x6F37145E` 创建）
- `CInfoPanelUnitDetail` 内部成员（`0x6F36018B`~`0x6F3601F9`）：
  - `+0x124`：`CUnit*`（当前选中单位）
  - `+0x128`：`SimpleNameValue`（单位名文本帧）
  - `+0x12C`：`SimpleClassValue`（等级/职业文本帧）
  - `+0x148`：`SimpleHeroLevelBar`（英雄经验条帧）

### 3.2 运行时内存探测结果（选中斧王 `'Opgh'` 时）

直接读取运行中 `war3.exe` 内存：

```text
CGameUI (+0x3C4) -> CInfoPanel (vis=1) -> CInfoPanelUnitDetail (+0x130, vis=1)
[UnitDetail]         rect = (left=0.3094, top=0.1141, right=0.4975, bottom=0.0000)
[SimpleNameValue]    text = '蒙哥．别摸我'   rect = (0.0000, 0.0000, 0.0000, 0.0000)
[SimpleClassValue]   text = 'Level 1 斧王'  rect = (0.0000, 0.0000, 0.0000, 0.0000)
[SimpleHeroLevelBar] vis(+0x90) = 1, size = (0.1800 x 0.0156), rect = (0.0000, 0.0000, 0.0000, 0.0000)
```

### 3.3 完整因果链

1. **英文版客户端缺中文字形**：AI 测试模式使用的是英文版客户端（`C:\War3Run\iCCup Warcraft III\war3.exe`），其内置默认字体 `FRIZQT__.TTF` 不包含中文字形。
2. **`SimpleNameValue` 矩形塌缩为 0**：中文版 DotA 6.83d 中斧王的名称为纯中文 `'蒙哥．别摸我'`（不含任何 ASCII 字符），英文 `FRIZQT__.TTF` 测量不到任何可用字形，导致 `SimpleNameValue` 布局结果塌缩为 `(0, 0, 0, 0)`。
3. **依赖锚点的 `SimpleHeroLevelBar` 与 `SimpleClassValue` 连带失效**：
   - 在 `SimpleInfoPanel.fdf` 中，`SimpleHeroLevelBar` 与 `SimpleClassValue` 均以 `SetPoint TOP, "SimpleNameValue", BOTTOM` 直接锚定在 `SimpleNameValue` 下方；
   - 虽然引擎已正常设置 `SimpleHeroLevelBar->visible (+0x90) = 1` 且其配置尺寸正常（`0.1800 × 0.0156`），但因锚点父帧 `SimpleNameValue` 的矩形为 `(0, 0, 0, 0)`，最终布局计算出的屏幕矩形仍为 `(0, 0, 0, 0)`，导致经验条边框、紫色填充与 `'Level 1 '` 文本全部不绘制。
4. 下方的 `Damage` / `Armor` / `Strength` / `Agility` / `Intelligence` 直接锚定在 `SimpleInfoPanelUnitDetail`（有效矩形 `0.3094..0.4975 × 0.0000..0.1141`）上，因此不受影响。

---

## 四、修复方案与验证

### 修复步骤

1. 在 War3 目录创建 `Fonts` 文件夹并放入支持中文的 TrueType 字体（注意 1.26 原生字体加载器需 `.ttf`，如系统自带黑体 `simhei.ttf`）：
   ```powershell
   New-Item -ItemType Directory -Path "C:\War3Run\iCCup Warcraft III\Fonts" -Force
   Copy-Item "C:\Windows\Fonts\simhei.ttf" "C:\War3Run\iCCup Warcraft III\Fonts\FRIZQT__.TTF" -Force
   ```
2. 在注册表开启本地文件覆盖：
   ```powershell
   Set-ItemProperty -Path "HKCU:\Software\Blizzard Entertainment\Warcraft III" -Name "Allow Local Files" -Value 1 -Type DWord
   ```

> 备选方案：直接使用中文版 War3 1.26 客户端（或英文版 DotA 地图）。

### 验证结果

重启游戏选出斧王后截图确认：
- 属性面板上方已完整显示英雄名 **「蒙哥.卡恩」** 与带金框的 **`Level 1 斧王` 经验条（`SimpleHeroLevelBar`）**；
- 左上角 **「地图信息 (F9)」**、右上角 **「v6.83d 中文版」** 及游戏内中文系统提示全部恢复正常。
