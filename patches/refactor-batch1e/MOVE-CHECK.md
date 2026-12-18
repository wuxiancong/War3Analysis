# Grok Batch 1e 搬移核对

基线：War3Bot `main@3a3f813ae376e42761075c116ffbe6c849eb49dc`。样本 100 个 `match_*.dat`，从 `C:\War3Run\War3Bot\data\player_actions` 只读复制到工作树，保留玩家子目录。比较时设置 `QT_HASH_SEED=0`。

## K0 逐步比较

| 步骤 | 内容 | 样本 | 与基线比较 |
|---|---|---:|---|
| 基线 | 未拆分的 `loadMatch` | 100 | 留下 `index-baseline.txt` |
| P1 | 反作弊辅助统计与玩家名预扫挪到 `loadMatchP1` | 100 | `files=100 identical`，退出码 0 |
| P2 | 物品栏、技能栏、运动学初始状态挪到 `loadMatchP2` | 100 | `files=100 identical`，退出码 0 |
| P3 | 主循环挪到 `loadMatchP3`，动作分支和聊天/同步尾段拆成函数 | 100 | `files=100 identical`，退出码 0 |
| P4–P7 | 时间序列、经济、APM 报告、距离序列分别成段 | 100 | `files=100 identical`，退出码 0 |

100 局里有 1 局 `loadMatch` 返回带 `error` 的结果。基线和每一步都一样，比较结果仍是 100 个文件全部相同。`index-baseline.txt` 与 `index-after.txt` 字节相同。

## 字符串字面量

原 `loadMatch` 函数体的字符串字面量多重集与拆分后的 `loadMatch`、`matchstatsprovider_load.cpp`、正则访问函数合计比较：953 / 953，缺失 0，多出 0。

## 编译

MSVC 32-bit Release，Ninja `-j2`，构建目录 `C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release`。整个 War3Bot 0 error，日志里没有 `warning C`。原样输出在 `README.md`。

P1、P2、P3、P4–P7 每一步都重新编译了校验工具，该工具编译同一份 `matchstatsprovider.cpp` 与 `matchstatsprovider_load.cpp`，四次都成功。

## 补丁

干净基线 worktree 上 `git apply --check` 退出码 0，标准输出和标准错误为空。`git apply` 退出码 0。应用后的四个文件与拆分工作树逐字节相同。`git apply` 报告了原文里已有的行尾空白，没有改补丁内容。原样输出在 `README.md`。
