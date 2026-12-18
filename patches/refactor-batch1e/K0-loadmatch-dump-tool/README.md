# loadmatch_dump

Qt 5.15.2、MSVC 32-bit 控制台程序。对样本目录下每个 `match_*.dat` 调用 `MatchStatsProvider::loadMatch`，写出键排序、浮点 `%.9g`、列表保序的 JSON，并写 `index.txt`（文件名 + SHA-256）。

样本只读复制到工作目录后再跑，不要改 `C:\War3Run` 里的原文件。交付目录不放样本和 exe。

## 构建

在已初始化的 MSVC x86 环境里：

```bat
cmake -S K0-loadmatch-dump-tool -B C:\War3Build\b6k-dump -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DBOT_SOURCE_DIR=C:/War3Build/b6k
cmake --build C:\War3Build\b6k-dump -j 2
```

`BOT_SOURCE_DIR` 指向要测的 War3Bot 源码树。工具编译该树里的 `src/matchstatsprovider.cpp`、拆分后的 `src/matchstatsprovider_load.cpp` 和 `resources.qrc`，这样 `:/images/dota_data.json` 与 `:/images/heroes.json` 能读到。

`bot_stubs.cpp` 提供 `BotManager` / `Client` 的空实现，避免拉起真正的机器人线程。调用点见上级目录的 `DESIGN.md`。

运行前把 `D:\Qt\5.15.2\msvc2019\bin` 加进 `PATH`，并设置 `QT_HASH_SEED=0`，让 `QHash` 遍历顺序在两次运行之间保持一致。

## 用法

```bat
loadmatch_dump.exe <样本目录> <输出目录>
python compare_dumps.py <基线输出> <新输出>
```

比较脚本在任何差异时退出码为 1，并打印第一处不同的 JSON 路径。
