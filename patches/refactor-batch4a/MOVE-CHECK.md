# Batch 4a Move & Extraction Verification (`MOVE-CHECK.md`)

- **Baselines**: `War3Launcher@79e9cd5`, `War3Bot@af392f6`, `workspace@09fff31`
- **Hash Normalization**: Per-line `TrimEnd()`, joined by `\n`, UTF-8 SHA-256 (lowercase hex).

---

## 1. F3: `War3Launcher/managers/NetworkManager.cpp` Split (`79e9cd5`)

- **File-local `static` / anonymous-namespace audit**:
  - `namespace { void relayShopEvent(...); }` (`L47–56`): only used in `handleMessageResponse` (`L5379–5423`), NOT referenced in moved functions.
  - `static QHostAddress normalizedProbeAddress(...)` (`L74–81`): only used in `sendRoomPing` / `handleRoomPingResponse`, NOT referenced in moved functions.
  - Shared file-local statics with moved functions: **None (0)**.
  - Header `managers/NetworkManager.h`: **0 lines modified**.

### 1.1 Moved to `managers/NetworkManager_Ipc.cpp` (1 function, 1,575 lines)

| Function | Original Range (`NetworkManager.cpp`) | New Range (`NetworkManager_Ipc.cpp`) | SHA-256 (Before) | SHA-256 (After) | Match |
|---|---:|---:|---|---|---|
| `NetworkManager::dispatchIpcBufferMessage` | 8591–10165 | 47–1621 | `eb01e32976410378e513bb9f21c38f070ff1d75af6d4930d999a23383d9d0f5e` | `eb01e32976410378e513bb9f21c38f070ff1d75af6d4930d999a23383d9d0f5e` | **EXACT** |

### 1.2 Moved to `managers/NetworkManager_Turn.cpp` (16 functions, 874 lines)

| Function | Original Range (`NetworkManager.cpp`) | New Range (`NetworkManager_Turn.cpp`) | SHA-256 (Before) | SHA-256 (After) | Match |
|---|---:|---:|---|---|---|
| `NetworkManager::isSTUNResponse` | 10304–10354 | 47–97 | `3ee5c235e4886d14ba89315b5f3d84c2e8220ebe77b4992d4f31bca520b64c01` | `3ee5c235e4886d14ba89315b5f3d84c2e8220ebe77b4992d4f31bca520b64c01` | **EXACT** |
| `NetworkManager::isTURNResponse` | 10356–10389 | 99–132 | `1fe68253ef603596757c18b1548425aa0f276fcc5ae7758eb82a3597dda6f948` | `1fe68253ef603596757c18b1548425aa0f276fcc5ae7758eb82a3597dda6f948` | **EXACT** |
| `NetworkManager::createTurnAllocation` | 10391–10510 | 134–253 | `9b6efe211de2d50350aa39a3ae3a3dcf542f05357b5e90f2428ebd8a4c5faa35` | `9b6efe211de2d50350aa39a3ae3a3dcf542f05357b5e90f2428ebd8a4c5faa35` | **EXACT** |
| `NetworkManager::generateTransactionId` | 10512–10525 | 255–268 | `457fe6ee0488682403df04132ec710e8d299b6c96641e9dfd0407d4d340eb701` | `457fe6ee0488682403df04132ec710e8d299b6c96641e9dfd0407d4d340eb701` | **EXACT** |
| `NetworkManager::parseRelayedAddress` | 10527–10572 | 270–315 | `1ac8ee45cadf93f683b84bdc10a2e6f062e84e17ab3eee57b20deb671a110a91` | `1ac8ee45cadf93f683b84bdc10a2e6f062e84e17ab3eee57b20deb671a110a91` | **EXACT** |
| `NetworkManager::hmacSha1` | 10574–10601 | 317–344 | `addc04687ff365aee146df8434ea2e38d0083ca99d15fb0746ab9bd1cd00aea7` | `addc04687ff365aee146df8434ea2e38d0083ca99d15fb0746ab9bd1cd00aea7` | **EXACT** |
| `NetworkManager::handleTURNResponse` | 10603–10673 | 346–416 | `9055dca04c13e04393761e542bf83d289f66dca2e0fc0891381113e4cf0af038` | `9055dca04c13e04393761e542bf83d289f66dca2e0fc0891381113e4cf0af038` | **EXACT** |
| `NetworkManager::handleAllocateErrorResponse` | 10675–10777 | 418–520 | `bcc1512e6127e2e72f015530ed0de2f3ce64c1a1508c16c046f41e5a941dabae` | `bcc1512e6127e2e72f015530ed0de2f3ce64c1a1508c16c046f41e5a941dabae` | **EXACT** |
| `NetworkManager::handleAllocateResponse` | 10779–10887 | 522–630 | `862bbd72b330b4b2c693b6fc9abc01ac75bdf72b15e13c090db37a5ae3d7d994` | `862bbd72b330b4b2c693b6fc9abc01ac75bdf72b15e13c090db37a5ae3d7d994` | **EXACT** |
| `NetworkManager::handleRefreshResponse` | 10889–10940 | 632–683 | `2b216a2a9c815c97272aa8063b9d73f5440e6ffb9caf312f5ad8a60de20d9a81` | `2b216a2a9c815c97272aa8063b9d73f5440e6ffb9caf312f5ad8a60de20d9a81` | **EXACT** |
| `NetworkManager::handleCreatePermissionResponse` | 10942–10955 | 685–698 | `e06e6604d1eba942a05a99b2a94f4cf6bfb9d0cd64a7698717a98c8853096e15` | `e06e6604d1eba942a05a99b2a94f4cf6bfb9d0cd64a7698717a98c8853096e15` | **EXACT** |
| `NetworkManager::handleChannelBindResponse` | 10957–10969 | 700–712 | `7ce30c434c914ec0b49c46b621879fdcdaa3ae956838ae1df2d9b73fece649e7` | `7ce30c434c914ec0b49c46b621879fdcdaa3ae956838ae1df2d9b73fece649e7` | **EXACT** |
| `NetworkManager::handleDataIndication` | 10971–11032 | 714–775 | `8632519ef3494102376e9fbc7c48a14193d90f9424e8ff4815b1ce81c4afde4e` | `8632519ef3494102376e9fbc7c48a14193d90f9424e8ff4815b1ce81c4afde4e` | **EXACT** |
| `NetworkManager::handleSTUNRequestReady` | 11034–11077 | 777–820 | `491ce1aebffd30fcb2820750895f0b89293f4319f790576d72419a6411fe59d5` | `491ce1aebffd30fcb2820750895f0b89293f4319f790576d72419a6411fe59d5` | **EXACT** |
| `NetworkManager::handleNATTestCompleted` | 11079–11138 | 822–881 | `4209c4c2b2a172be7f4a747e968180b158b5372698580d83b7cfe12cbd92c316` | `4209c4c2b2a172be7f4a747e968180b158b5372698580d83b7cfe12cbd92c316` | **EXACT** |
| `NetworkManager::handlePublicAddressDetected` | 12545–12583 | 883–921 | `80f98c71034dab7cb536ae32b7e9274809a7eec94d822af0f99aa958d6e2ff4c` | `80f98c71034dab7cb536ae32b7e9274809a7eec94d822af0f99aa958d6e2ff4c` | **EXACT** |

---

## 2. F5: `War3Bot/src/client.cpp` Split (`af392f6`)

- **File-local `static` audit**: **None (0)** shared with moved functions.
- **Header `include/client.h`**: **0 lines modified**.
- **Sensitive blocks NOT moved (retained in `src/client.cpp`)**:
  - `Client::createPlatformPacket` (`client.cpp:3287–3298`): **未搬：含敏感行**（平台封包签名代码）。
  - `Client::handleSRPLoginResponse` (`client.cpp:3743–3804`): **未搬：含敏感行**。
  - `Client::settleMatchResult` 底部签名上报段 (`client.cpp:10701–10812`): **未搬：含敏感行**。

### 2.1 Moved to `src/client_bncs.cpp` (1 function, 528 lines)

| Function | Original Range (`client.cpp`) | New Range (`client_bncs.cpp`) | SHA-256 (Before) | SHA-256 (After) | Match |
|---|---:|---:|---|---|---|
| `Client::handleBNETTcpPacket` | 734–1261 | 47–574 | `a5597939e455322d85980c1edbe5f9b96e3cd49bb01e8c2a7391c6c9b16f4932` | `a5597939e455322d85980c1edbe5f9b96e3cd49bb01e8c2a7391c6c9b16f4932` | **EXACT** |

### 2.2 Moved to `src/client_w3gs_codec.cpp` (16 functions, 451 lines; prior to F6 `W3GSWriter` replacement)

| Function | Original Range (`client.cpp`) | New Range (`client_w3gs_codec.cpp`) | SHA-256 (Before) | SHA-256 (After) | Match |
|---|---:|---:|---|---|---|
| `Client::createW3GSPingFromHostPacket` | 4926–4947 | 47–68 | `c073bdd5b6324e9aea880489b79f4fafff02ae66e99e67a354b81708173bbf31` | `c073bdd5b6324e9aea880489b79f4fafff02ae66e99e67a354b81708173bbf31` | **EXACT** |
| `Client::createW3GSSlotInfoJoinPacket` | 4949–4990 | 70–111 | `20ea1b797016647ecc1e139623305ebdecdc76edcefd055f9b1b550d80f224a0` | `20ea1b797016647ecc1e139623305ebdecdc76edcefd055f9b1b550d80f224a0` | **EXACT** |
| `Client::createW3GSRejectJoinPacket` | 4992–5010 | 113–131 | `97d8e3b0537b112b65c5666fbd4f167b416b9ae819c279f98930b67b30263c62` | `97d8e3b0537b112b65c5666fbd4f167b416b9ae819c279f98930b67b30263c62` | **EXACT** |
| `Client::createPlayerInfoPacket` | 5012–5052 | 133–173 | `e9d916388998f011ce2a9f108cff17ed478ddaed0bd843cbb38dcbbf5cac12a8` | `e9d916388998f011ce2a9f108cff17ed478ddaed0bd843cbb38dcbbf5cac12a8` | **EXACT** |
| `Client::createW3GSPlayerLeftPacket` | 5054–5079 | 175–200 | `821b241442d05259deaadc96c4106820a32a9e51594bc38f44e8cf4d396bdeaa` | `821b241442d05259deaadc96c4106820a32a9e51594bc38f44e8cf4d396bdeaa` | **EXACT** |
| `Client::createW3GSSlotInfoPacket` | 5081–5115 | 202–236 | `159f33b3d8ad7dad77156dd5e62e83c831f003502ef4deb30dbd3235d5cc302c` | `159f33b3d8ad7dad77156dd5e62e83c831f003502ef4deb30dbd3235d5cc302c` | **EXACT** |
| `Client::createW3GSPlayerLoadedPacket` | 5117–5127 | 238–248 | `e116ab5554de56450b2fb1a1c8fe034eb88029d9745f3d9e72df01834f20b6f8` | `e116ab5554de56450b2fb1a1c8fe034eb88029d9745f3d9e72df01834f20b6f8` | **EXACT** |
| `Client::createW3GSCountdownStartPacket` | 5129–5137 | 250–258 | `d408acc35d81ebfe499db6877c5ba7196fccbcd8e1ea4330a0ad74e45fb314f6` | `d408acc35d81ebfe499db6877c5ba7196fccbcd8e1ea4330a0ad74e45fb314f6` | **EXACT** |
| `Client::createW3GSCountdownEndPacket` | 5139–5147 | 260–268 | `7301fac9d69a83b978e3ed0e2b7cc78e0e57e91de6ce28fdf46ed2f83c11248f` | `7301fac9d69a83b978e3ed0e2b7cc78e0e57e91de6ce28fdf46ed2f83c11248f` | **EXACT** |
| `Client::createW3GSIncomingActionPacket` | 5149–5192 | 270–313 | `6618f91c87d3b846c29e9dabb5a957f15d4f23fb0140b31fe9a7664f1dd39226` | `6618f91c87d3b846c29e9dabb5a957f15d4f23fb0140b31fe9a7664f1dd39226` | **EXACT** |
| `Client::createW3GSChatFromHostPacket` | 5194–5241 | 315–362 | `62de1168d36d81e9deaa3808d44cfa814780d890f08acccd070088e7b72afa0a` | `62de1168d36d81e9deaa3808d44cfa814780d890f08acccd070088e7b72afa0a` | **EXACT** |
| `Client::createW3GSMapCheckPacket` | 5243–5282 | 364–403 | `fbda06a80509a55d19ab202b2ea5e0ed263bfe0762b5469b3db9919367323a99` | `fbda06a80509a55d19ab202b2ea5e0ed263bfe0762b5469b3db9919367323a99` | **EXACT** |
| `Client::createW3GSStartDownloadPacket` | 5284–5304 | 405–425 | `230365d58077391385ea5c60b39efafc228ad2e189b5922674ea2ff0b21daacf` | `230365d58077391385ea5c60b39efafc228ad2e189b5922674ea2ff0b21daacf` | **EXACT** |
| `Client::createW3GSMapPartPacket` | 5306–5343 | 427–464 | `a5b5b69bb0c37029c5bd37f531465f19bdbe9069eb8669d969a201f208e7c11b` | `a5b5b69bb0c37029c5bd37f531465f19bdbe9069eb8669d969a201f208e7c11b` | **EXACT** |
| `Client::createChatCommandPacket` | 5345–5357 | 466–478 | `f66f5cc3f031655e3002a02e45a40a3dac98736adfefb26d0b8fa3cdd5bf10b0` | `f66f5cc3f031655e3002a02e45a40a3dac98736adfefb26d0b8fa3cdd5bf10b0` | **EXACT** |
| `Client::sendChatCommand` | 5359–5376 | 480–497 | `237aafbfc814c5cf7c777cfd56b171bf66d9f68570b437daaa46b73695f4552c` | `237aafbfc814c5cf7c777cfd56b171bf66d9f68570b437daaa46b73695f4552c` | **EXACT** |

---

## 3. F1 / F2 / F4 QML Extractions & Explicit External-Reference Lists

### 3.1 F1: `War3Launcher/components/SettingsComponent.qml` (`79e9cd5`)

| Extracted Block | Original Lines | New File | Explicit Interface / External References |
|---|---:|---|---|
| `basicSettingsComponent` ("基本" tab: Language + Game Path) | 450–964 | `components/settings/SettingsPathTab.qml` | **Explicit props**: `compactMode`, `windowOverlay`. **Singletons**: `ThemeManager`, `PathHelper`, `SettingsManager`, `RoomManager`, `AnimationManager`, `MessageType`. **Sibling QML (`import ".."`)**: `SettingLabelComponent`, `LanguageComponent`. **Qt modules**: `Platform.StandardPaths`, `Platform.FileDialog`, `DropShadow`. **Dynamic parent refs**: **0**. |
| `updatesSettingsComponent` ("更新" tab: Auto-update + Current Version `GlobalConfig.buildNumber` + Progress) | 10542–11314 | `components/settings/SettingsAboutTab.qml` | **Explicit props**: `compactMode`, `updatesSettings`, `settingsObj`, `viewportHeight` (`flickableForSettingsComponent.height`). **Singletons**: `ThemeManager`, `UpdatesManager`, `GlobalConfig`. **Sibling QML (`import ".."`, `import "../../animations"`)**: `SettingLabelComponent`, `HelpIconComponent`, `CustomSwitchComponent`, `CustomScrollBarComponent`, `ClickAnimation`. **Dynamic parent refs**: **0**. |

### 3.2 F2: `War3Launcher/components/RoomComponent.qml` (`79e9cd5`)

| Extracted Block | Original Lines | New File | Explicit Interface / External References |
|---|---:|---|---|
| 6 Pulsing Floating Buttons (`roomScorePopupBtn`, `roomChatBtn`, `gameScorePopupBtn`, `gameChatBtn`, `pickScorePopupBtn`, `pickChatBtn`) | 5284–5328, 5995–6039, 6529–6572, 6575–6618, 7627–7672, 7674–7719 | `components/room/FloatingPulseButton.qml` | **Explicit props**: `iconText`, `iconPixelSize`, `normalColor`, `hoverColor`, `borderNormalColor`, `minOpacity`, `maxOpacity`, `pulseDuration`. **Signal**: `clicked()`. **Singleton**: `ThemeManager`. **Dynamic parent refs**: **0**. |
| `createRoomView` (Create Room Modal Dialog) | 7724–8499 | `components/room/CreateRoomDialog.qml` | **Explicit props**: `serverRegionOptions`, `serverRegionSwitching`, `muteModeIndex`, `createPasswordEnabled`, `createPasswordDraft`, `isVip`, `onlyAuthenticated`, `authConditionsDesc`, `limitConfig`, 8 limit fields (`currentMinScore`, `minGameTime`, `minKda`, `minGpm`, `minWinRate`, `maxEscapeRate`, `minParticipation`, `minSocialScore`), `currentRankIndex`, `rankScoreMap`, `mapAliasResolver`, `readLimitFn`, `syncLimitInputFn`, `writeLimitFn`. **Explicit signals**: `pushFocusRequested`, `popAndRestoreFocusRequested`, `debugFocusRequested`, `exitRoomRequested(int)`, `createRoomRequested`, `serverRegionSwitchStarted`, `createPasswordEnabledChangedByUser(bool)`, `createPasswordDraftChangedByUser(string)`, `onlyAuthenticatedChangedByUser(bool)`, `rankIndexChangedByUser(int)`. **Exposed aliases (reverse deps)**: `confirmCreateBtn`, `createRoomPasswordInput`, `createRoomNameInput`, `safetyTimeoutTimer`. **Singletons**: `RoomManager`, `NetworkManager`, `NetworkDetector`, `AnimationManager`, `SettingsManager`, `GlobalConfig`, `ThemeManager`, `MessagePopupComponent`, `MessageType`. **Sibling QML (`import ".."`)**: `ScrollingLabelComponent`, `CustomComboBoxComponent`, `CustomSwitchComponent`, `CustomScrollBarComponent`, `VipLogoComponent`, `VipLimitedSwitchComponent`, `VipMaskComponent`, `NumberInputComponent`, `RippleButtonComponent`. **Dynamic parent refs**: **0**. |

### 3.3 F4: `War3Bot/main.qml` (`af392f6`)

| Extracted Shell | Original Lines (5 Dialogs) | New File | Explicit Interface / External References |
|---|---:|---|---|
| 5 Dark Modal Dialogs (`startupIdentityDialog`, `stopConfirmDialog`, `massDisconnectDialog`, `botDisconnectDialog`, `exitConfirmDialog`) | 8632–8804, 8807–8925, 8928–9074, 9077–9311, 9314–9446 | `components/DarkModalDialog.qml` | **Explicit props**: `cardColor`, `borderColor`, `accentColor`, `accentHeight`, `cardRadius`, `animatedEnter`, `hostWindow`, `hideWhenHostHidden`. **Dynamic parent refs**: **0**. |
