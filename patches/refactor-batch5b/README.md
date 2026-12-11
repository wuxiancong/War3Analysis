# Refactor Batch 5b — Apply, Build, Verify & Rollback Guide

## 1. Patch Apply Order

All patches are stacked per repository against exact baselines:

### War3Bot (baseline `main@0d9ea61`)
```powershell
cd D:\Qt\workspace\War3Bot
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g1-bot-typed-config.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g2-bot-client-slots.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-bot-timeouts.diff
```

### War3Launcher (baseline `main@f05dd3b`)
```powershell
cd D:\Qt\workspace\War3Launcher
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g3-launcher-settings.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-launcher-timeouts.diff
git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g5-launcher-networkmanager-split.diff
```

---

## 2. Build Commands

Use MSVC 32-bit (`vcvars32.bat`), Ninja, and Qt 5.15.2 (`D:/Qt/5.15.2/msvc2019`):

### War3Bot (Release)
```powershell
$env:PATH = "D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;$env:PATH"
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <War3BotDir> -B <BuildBotDir> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 && cmake --build <BuildBotDir> --parallel'
```

### War3Launcher + War3Hook (`ENABLE_TEST_HOOKS=ON` and `OFF`)
```powershell
$env:PATH = "D:\Qt\Tools\Ninja;D:\Qt\Tools\CMake_64\bin;$env:PATH"
# ON build:
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildLauncherOn> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=ON && cmake --build <BuildLauncherOn> --target War3Hook War3Launcher --parallel'

# OFF build (production / no test hooks):
cmd /c 'call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars32.bat" >nul && cmake -S <LauncherDir> -B <BuildLauncherOff> -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=D:/Qt/5.15.2/msvc2019 -DENABLE_TEST_HOOKS=OFF && cmake --build <BuildLauncherOff> --target War3Hook War3Launcher --parallel'
```

---

## 3. Verification Procedures

### G1 — `ui configcheck` & Runtime Re-read Check
1. Start `War3Bot` via `C:\War3Run` and send IPC command `ui configcheck` (same channel as `ui inipath`).
2. Confirm output starts with `OK path=... exists=true ...`, lists all sections/keys, and prints `mysql/pass=<set>` or `<empty>` and `ladder/bot_secret_key=<set>` or `<empty>` (never plaintext secrets).
3. Edit a runtime-reread key in `war3bot.ini` (e.g., `[anticheat] order_apm_limit`), re-run `ui configcheck`, and confirm the updated value is reflected immediately without restarting `War3Bot`.

### G2 & G5 — Function-Body Byte-Identity Verification
```powershell
# G2 (War3Bot):
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\tools\verify_split.py `
  --class Client `
  --before <pre_g2_client.cpp> `
  --after <War3Bot>\src\client.cpp <War3Bot>\src\client_slots.cpp

# G5 (War3Launcher):
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\tools\verify_split.py `
  --class NetworkManager `
  --before <pre_g5_NetworkManager.cpp> <pre_g5_NetworkManager_Ipc.cpp> `
  --after <War3Launcher>\managers\NetworkManager.cpp <War3Launcher>\managers\NetworkManager_Ipc.cpp <War3Launcher>\managers\NetworkManager_Chat.cpp <War3Launcher>\managers\NetworkManager_Responses.cpp `
  --allow-promoted normalizedProbeAddress
```

### G3 — `SettingsManager` UI / `GameConfig.ini` 3-Tier Persistence Check
1. Open Launcher Settings → change Language / Display / Custom Server IP:Port → restart Launcher and verify values persist across Local `GameConfig.ini`, Registry, and AppData.
2. Verify switching between preset servers (`CN1`) and `Custom` updates `Bot/name` and adds/removes `Bot/custom_ip` & `Bot/custom_port` identically to baseline.

### G4 — Numeric Preservation & `Protocol.h` Sync Check
```powershell
python D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\tools\verify_timeouts.py `
  --bot-diff D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-bot-timeouts.diff `
  --launcher-diff D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-launcher-timeouts.diff

Get-FileHash <War3Bot>\include\protocol.h, <War3Launcher>\Protocol.h -Algorithm SHA256
# Expected identical SHA256: F50791FB0D042A01AF7B5D331DB8032F7948E5238226248D37E6248749373F68
```

---

## 4. 7-Suite Regression Reasoning

| Suite | Affected Patch(es) | Why Zero Behavior Regression |
|---|---|---|
| `Check-ProtocolSync` | G4 | `War3Bot/include/protocol.h` and `War3Launcher/Protocol.h` have identical SHA256 and zero wire-struct changes (`static_assert` sizes/offsets unchanged). |
| `Test-RoomLifecycle` | G1, G2, G4, G5 | `Client::onClient*` bodies and `NetworkManager` response/IPC handlers are 100% byte-identical; room timeouts (`12000`/`10000` ms) keep exact values. |
| `Test-Matchmaking` | G4 | `MATCH_JOIN_TIMEOUT_MS` (`60000`) and `MATCH_DECLINE_COOLDOWN_MS` (`30000`) match baseline `MatchManager` constants exactly. |
| `Test-ServerSwitch` | G3, G5 | `SettingsManager` static Bot helpers replicate the exact 3-tier order (`Local → Registry → AppData`) and key add/remove semantics; `handleCustomServer` is byte-identical. |
| `Test-BotPool` | G1, G2, G4 | `BotManager` periodic check (`1000`), creating/finishing stale (`15000`/`20000`), cooling down (`10000`), keepalive (`60000`), and `BotConfig` defaults (`list_number=0`) are unchanged. |
| `Test-LauncherSettings` | G3 | All 16 Category (A) `GameConfig.ini` sites preserve exact fallback defaults (`MainUIFunction` `1024`/`768`, `LanguageManager` `"简体中文"`), while Category (B)/(C) and `GlobalConfig` are untouched. |
| `Test-AiGame` | G1, G3, G4 | All 11 `hooker/war3hook_ai*` files are completely untouched; `AiControl` ini read/write keys and `DebugConfig.ini` sync are unchanged. |

---

## 5. Rollback

Reverse-apply in reverse order:

```powershell
# War3Bot:
cd D:\Qt\workspace\War3Bot
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-bot-timeouts.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g2-bot-client-slots.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g1-bot-typed-config.diff

# War3Launcher:
cd D:\Qt\workspace\War3Launcher
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g5-launcher-networkmanager-split.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g4-launcher-timeouts.diff
git apply -R D:\Qt\workspace\War3Analysis\patches\refactor-batch5b\g3-launcher-settings.diff
```
