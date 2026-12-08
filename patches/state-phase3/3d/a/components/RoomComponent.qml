import "."
import "../animations"
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15
import QtGraphicalEffects 1.15
import War3Launcher.Protocol 1.0
import War3Launcher.MessageType 1.0
import War3Launcher.GameMonitor 1.0
import War3Launcher.IpcManager 1.0
import War3Launcher.MapManager 1.0
import War3Launcher.PingHelper 1.0
import War3Launcher.DebugHelper 1.0
import War3Launcher.ChatManager 1.0
import War3Launcher.RoomManager 1.0
import War3Launcher.ThemeManager 1.0
import War3Launcher.GlobalConfig 1.0
import War3Launcher.GameManager 1.0
import War3Launcher.ClientManager 1.0
import War3Launcher.ProcessHelper 1.0
import War3Launcher.VersionManager 1.0
import War3Launcher.NetworkManager 1.0
import War3Launcher.MainUIFunction 1.0
import War3Launcher.SettingsManager 1.0
import War3Launcher.NetworkDetector 1.0
import War3Launcher.AnimationManager 1.0
import War3Launcher.MessagePopupComponent 1.0
import War3Launcher.AiControlManager 1.0

Item {
    id: roomComponent
    width: parent.width
    height: parent.height

    property bool showOpponentSdRandomHeroes: true
    property bool rdPoolDumpedForCurrentGame: false

    property double roomVisibilityChangedAt: 0

    function recordRoomPerformance(title, entries, warning) {
        var header = "---------------- ⏱ [房间性能诊断] [" + title + "] ----------------";
        if (warning) {
            console.warn(header);
        } else {
            console.log(header);
        }
        DebugHelper.recordTreeLog("room_performance.log", header, 0, false);

        for (var i = 0; i < entries.length; ++i) {
            var isLast = i === entries.length - 1;
            var prefix = isLast ? "└─ " : "├─ ";
            if (warning) {
                console.warn(prefix + entries[i]);
            } else {
                console.log(prefix + entries[i]);
            }
            DebugHelper.recordTreeLog("room_performance.log", entries[i], 1, isLast);
        }
        if (warning) {
            console.warn("-----------------------------------------------------");
        } else {
            console.log("-----------------------------------------------------");
        }
    }

    function recordHeroPickVisibilityLog(title, entries) {
        var header = "---------------- 🔍 [选人界面状态诊断] [" + title + "] ----------------";
        console.warn(header);
        DebugHelper.recordTreeLog("hero_pick_visibility.log", header, 0, false);

        for (var i = 0; i < entries.length; ++i) {
            var isLast = i === entries.length - 1;
            var prefix = isLast ? "└─ " : "├─ ";
            console.warn(prefix + entries[i]);
            DebugHelper.recordTreeLog("hero_pick_visibility.log", entries[i], 1, isLast);
        }
        console.warn("-----------------------------------------------------");
    }

    onVisibleChanged: {
        roomVisibilityChangedAt = Date.now();
        recordRoomPerformance("页面可见性变化", ["房间页面可见：" + (visible ? "是" : "否"), "主界面标签页：" + SettingsManager.currentMainTabIndex, "房间列表数量：" + roomModel.count, "记录时间：" + roomVisibilityChangedAt]);
        if (!visible && (RoomManager.isInGame || GameManager.isHeroPicking || GameManager.isHeroWaiting)) {
            recordHeroPickVisibilityLog("房间页面被隐藏", ["主界面标签页：" + SettingsManager.currentMainTabIndex, "当前模式：" + RoomManager.selectedMode, "游戏中：" + RoomManager.isInGame, "选人阶段：" + GameManager.isHeroPicking, "等待选人：" + GameManager.isHeroWaiting, "选人已完成：" + GameManager.isHeroPickCompleted, "已有确认英雄：" + GameManager.hasConfirmedHeroPicks, "游戏时间：" + GameManager.getGameTimeFormatted(), "记录时间：" + Date.now()]);
        }
        if (visible)
            Qt.callLater(roomComponent.consumePendingFriendJoin);
        roomVisibilityProbe.restart();
    }

    function consumePendingFriendJoin() {
        if (typeof mainWindow === "undefined" || !mainWindow.pendingFriendJoin)
            return;
        var req = mainWindow.pendingFriendJoin;
        mainWindow.pendingFriendJoin = null;
        if (req && req.room)
            roomComponent.joinFriendRoom(req.room, req.host || "");
    }

    Component.onCompleted: {
        recordRoomPerformance("页面加载完成", ["主界面标签页：" + SettingsManager.currentMainTabIndex, "房间列表数量：" + roomModel.count, "记录时间：" + Date.now()]);
    }

    Component.onDestruction: {
        recordRoomPerformance("页面组件销毁", ["记录时间：" + Date.now()]);
    }

    Timer {
        id: roomVisibilityProbe
        interval: 0
        repeat: false
        onTriggered: {
            roomComponent.recordRoomPerformance("事件循环响应", ["房间页面可见：" + (roomComponent.visible ? "是" : "否"), "响应延迟：" + (Date.now() - roomComponent.roomVisibilityChangedAt) + " 毫秒", "主界面标签页：" + SettingsManager.currentMainTabIndex, "房间列表数量：" + roomModel.count]);
        }
    }

    ListModel {
        id: sentinelModel
    }
    ListModel {
        id: scourgeModel
    }
    ListModel {
        id: roomModel
    }

    ListModel {
        id: systemMsgModel
    }

    property string latestSystemMessage: qsTr("暂无记录")

    function addSystemMessage(msg) {
        if (!msg || msg.trim() === "")
            return;
        var now = new Date();
        var timeStr = Qt.formatTime(now, "hh:mm:ss");
        systemMsgModel.append({
            "time": timeStr,
            "content": msg
        });
        latestSystemMessage = msg;
        console.log("📢 [SystemMsg] " + timeStr + " : " + msg);
    }

    UserProfileViewComponent {
        id: userProfileView
        z: 300
    }

    property var focusStack: []
    // 对局进行中点「返回大厅」：服务器不允许离房，只把界面切回房间列表
    property bool browseRoomList: false

    function debugFocus() {
        console.log("================ [焦点与状态诊断] ================");
        console.log("📊 基础状态:");
        console.log("│   ├─ 当前 Tab 索引: " + SettingsManager.currentMainTabIndex + " (预期应为 1)");
        console.log("│   ├─ 焦点深度: " + focusStack.length);
        console.log("│   ├─ 任意模态框打开: " + anyModalOpen);
        console.log("│   ├─ 是否在房间: " + RoomManager.isInRoom);
        console.log("│   ├─ 是否在游戏: " + RoomManager.isInGame);
        console.log("│   └─ 弹窗详情: 聊天:" + RoomManager.isChatPopupVisible + " | 计分板:" + RoomManager.isScorePopupVisible + " | 设置:" + RoomManager.isEditingSettings + " | 创建:" + RoomManager.isCreating);

        var item = mainWindow.activeFocusItem;

        if (!item) {
            console.log("🚫 [警告] 当前没有任何组件拥有焦点！WindowShortcut 将全部失效。");
            console.log("================================================");
            return;
        }

        var path = item.toString();
        var p = item.parent;
        while (p) {
            var name = p.objectName ? p.objectName : p.toString().split("(")[0];
            path = name + " > " + path;
            p = p.parent;
        }

        console.log("🎯 焦点锁定目标:");
        console.log("│   ├─ 组件: " + item);
        console.log("│   ├─ ObjectName: [" + item.objectName + "]");
        console.log("│   ├─ 完整路径: " + path);
        console.log("│   ├─ 状态: 可见=" + item.visible + " | 启用=" + item.enabled);
        console.log("│   └─ 焦点权重: activeFocus=" + item.activeFocus);
        console.log("================================================");
    }

    function pushFocus() {
        var currentItem = mainWindow.activeFocusItem;

        if (currentItem && (focusStack.length === 0 || focusStack[focusStack.length - 1] !== currentItem)) {
            console.log("📌 [Focus] 保存当前焦点目标:", currentItem);
            focusStack.push(currentItem);
        }
    }

    function popAndRestoreFocus() {
        if (focusStack.length > 0) {
            var targetItem = focusStack.pop();
            if (targetItem) {
                console.log("🔙 [Focus] 返还焦点给:", targetItem);
                targetItem.forceActiveFocus();
            }
        } else {
            contentContainer.forceActiveFocus();
        }
    }

    function forceHideSettingsView() {
        if (RoomManager.isEditingSettings) {
            console.log("🛠 [UI] 游戏启动/切换，强制隐藏设置窗口");
            RoomManager.isEditingSettings = false;
            roomComponent.popAndRestoreFocus();
        }
    }

    /**
     * 大厅 / 对局槽位共用右键菜单。
     * opts: { slotIndex, playerName, isEmpty, isClosed, isComputer, isHost, score, rankName, kda, winRate, escapeRate, inGame }
     */
    function openSlotActionMenu(opts, anchorItem, mouseX, mouseY) {
        if (!opts || typeof globalSlotActionPopup === "undefined")
            return;

        var isComputer = !!opts.isComputer;
        // 电脑槽位只有房主在大厅里能操作（改难度 / 移除电脑 / 关闭槽位），2026-11-25
        if (isComputer && (!RoomManager.isOnHost || !!opts.inGame))
            return;

        var isEmpty = !!opts.isEmpty;
        var isClosed = !!opts.isClosed;
        var inGame = !!opts.inGame;
        var hasValidActions = false;
        if (!inGame && RoomManager.isOnHost) {
            hasValidActions = true;
        } else if (!isEmpty && !isClosed) {
            hasValidActions = true;
        }
        if (!hasValidActions)
            return;

        globalSlotActionPopup.targetSlotIndex = (opts.slotIndex !== undefined) ? opts.slotIndex : -1;
        globalSlotActionPopup.targetPlayerName = opts.playerName || "";
        globalSlotActionPopup.targetIsEmpty = isEmpty;
        globalSlotActionPopup.targetIsClosed = isClosed;
        globalSlotActionPopup.targetIsComputer = isComputer;
        globalSlotActionPopup.targetIsHost = !!opts.isHost;
        globalSlotActionPopup.targetInGame = inGame;
        globalSlotActionPopup.targetStats = {
            "score": opts.score || "",
            "rankName": opts.rankName || "",
            "kda": opts.kda || "",
            "winRate": opts.winRate || "",
            "escapeRate": opts.escapeRate || ""
        };

        var hostItem = (typeof contentContainer !== "undefined") ? contentContainer : roomComponent;
        var mappedPos = anchorItem.mapToItem(hostItem, mouseX, mouseY);
        var menuW = globalSlotActionPopup.width || 180;
        var menuH = 220;
        var x = mappedPos.x;
        var y = mappedPos.y;
        if (x + menuW > hostItem.width)
            x = Math.max(0, hostItem.width - menuW - 8);
        if (y + menuH > hostItem.height)
            y = Math.max(0, hostItem.height - menuH - 8);
        globalSlotActionPopup.x = x;
        globalSlotActionPopup.y = y;
        globalSlotActionPopup.open();
    }

    property bool globalSafeMode: false

    // --- 全局状态 ---
    property bool isGlobalRefereeMode: false
    property int selectedRoomId: -1
    property int onlinePlayers: 1000
    property int myPoints: 1000
    property string replyTarget: ""
    property string roomTitle: "DOTA 5 V 5"
    property bool onlyAuthenticated: false
    property bool isVip: GlobalConfig.isVip
    readonly property string authConditionsDesc: {
        var titleColor = ThemeManager.textColor;
        var listColor = ThemeManager.lightGrayColor;
        return "<div align='left' style='margin-top:10px;'>" + "<font color='" + titleColor + "'><b>" + qsTr("认证条件：") + "</b></font><br/>" + "<font color='" + listColor + "'>• " + qsTr("平台账号已绑定手机号") + "</font><br/>" + "<font color='" + listColor + "'>• " + qsTr("未发现任何作弊违规行为") + "</font><br/>" + "<font color='" + listColor + "'>• " + qsTr("游戏在线时长大于 168 小时") + "</font><br/>" + "</div>";
    }
    readonly property bool anyModalOpen: RoomManager.isScorePopupVisible || RoomManager.isChatPopupVisible || RoomManager.isEditingSettings || RoomManager.isCreating
    readonly property bool anySideOpen: channelListComponentForRoom.listVisible || friendListComponentForRoom.listVisible
    // --- 基础设置变量 ---
    property int muteModeIndex: 0 // 禁言模式索引
    property bool createPasswordEnabled: false
    property bool settingsPasswordEnabled: false
    property string createPasswordDraft: ""
    property string settingsPasswordDraft: ""

    // --- 条件限制变量 ---
    property int minGameTime: 20 // 平均游戏时长
    property real minKda: 3.0 // 平均KDA
    property int minGpm: 150 // 平均GPM
    property int minWinRate: 45 // 胜率
    property int maxEscapeRate: 5 // 最高逃跑率
    property int minParticipation: 30 // 最低参战率
    property int minSocialScore: 95 // 玩家素质分
    property var settingsSnapshot: null

    property int chatCooldownSeconds: 0
    readonly property bool isChatInCooldown: chatCooldownSeconds > 0

    function triggerChatCooldown(seconds) {
        chatCooldownSeconds = seconds;
        chatCooldownTimer.restart();
    }

    function resetChatCooldown() {
        chatCooldownTimer.stop();
        chatCooldownSeconds = 0;
    }

    Timer {
        id: chatCooldownTimer
        interval: 1000
        repeat: true
        onTriggered: {
            roomComponent.chatCooldownSeconds--;
            if (roomComponent.chatCooldownSeconds <= 0) {
                chatCooldownTimer.stop();
                if (chatCommandInput.visible && chatCommandInput.enabled) {
                    chatCommandInput.forceActiveFocus();
                }
            }
        }
    }

    property int currentRoomFilter: ClientManager.All
    property var pendingRoomServerJoin: null
    property var roomServerSwitchReadyId: -1
    property string pendingJoinPassword: ""
    property bool joinPasswordPromptActive: false
    property bool serverRegionSwitching: false
    property var botServerPings: ({
            "CN1": -1,
            "CN2": -1,
            "US1": -1
        })
    property var botServerReachable: ({
            "CN1": false,
            "CN2": false,
            "US1": false
        })
    function botServerSignalLevel(serverName) {
        if (!botServerReachable[serverName])
            return 0;

        var ping = botServerPings[serverName];
        if (ping < 50)
            return 5;
        if (ping < 100)
            return 4;
        if (ping < 180)
            return 3;
        if (ping < 300)
            return 2;
        return 1;
    }
    readonly property var serverRegionOptions: [
        {
            "value": "CN1",
            "label": "CN1",
            "pingText": botServerReachable.CN1 ? botServerPings.CN1 + " ms" : "-- ms",
            "signalLevel": botServerSignalLevel("CN1")
        },
        {
            "value": "CN2",
            "label": "CN2",
            "pingText": botServerReachable.CN2 ? botServerPings.CN2 + " ms" : "-- ms",
            "signalLevel": botServerSignalLevel("CN2")
        },
        {
            "value": "US1",
            "label": "US1",
            "pingText": botServerReachable.US1 ? botServerPings.US1 + " ms" : "-- ms",
            "signalLevel": botServerSignalLevel("US1")
        },
        {
            "value": qsTr("自定义"),
            "label": qsTr("自定义")
        }
    ]

    Connections {
        target: NetworkDetector
        function onBotServerPingUpdated(serverName, latencyMs) {
            if (serverName !== "CN1" && serverName !== "CN2" && serverName !== "US1")
                return;
            var key = "bot_server_" + serverName;
            if (latencyMs >= 0) {
                var smoothedPing = PingHelper.recordPing(key, latencyMs);
                PingHelper.recordProbeResult(key, true);
                var updatedPings = {
                    "CN1": roomComponent.botServerPings.CN1,
                    "CN2": roomComponent.botServerPings.CN2,
                    "US1": roomComponent.botServerPings.US1
                };
                updatedPings[serverName] = smoothedPing > 0 ? smoothedPing : latencyMs;
                roomComponent.botServerPings = updatedPings;
            } else {
                PingHelper.recordProbeResult(key, false);
            }

            var updatedReachable = {
                "CN1": roomComponent.botServerReachable.CN1,
                "CN2": roomComponent.botServerReachable.CN2,
                "US1": roomComponent.botServerReachable.US1
            };
            updatedReachable[serverName] = latencyMs >= 0;
            roomComponent.botServerReachable = updatedReachable;
        }
    }

    readonly property bool roomJoinInProgress: pendingRoomServerJoin !== null || RoomManager.isJoining

    readonly property string transitionStatusMessage: {
        if (serverRegionSwitching || (pendingRoomServerJoin !== null && roomServerSwitchReadyId === -1)) {
            return qsTr("服务器切换中...");
        }
        if (roomJoinInProgress || roomServerSwitchReadyId !== -1) {
            return qsTr("正在加入房间...");
        }
        return "";
    }

    Binding {
        target: RoomManager
        property: "transitionMessage"
        value: roomComponent.transitionStatusMessage
    }

    Timer {
        id: serverRegionSwitchTimeout
        interval: 20000
        repeat: false
        onTriggered: {
            if (roomComponent.serverRegionSwitching) {
                console.warn("⚠ [ServerRegion] 等待服务器连接/注册超时，恢复服务器区域选择");
                roomComponent.serverRegionSwitching = false;
            }
        }
    }

    function setRoomFilter(filterEnum) {
        if (currentRoomFilter === filterEnum)
            return;
        currentRoomFilter = filterEnum;
        console.log("🔄 [RoomList] 切换房间过滤器:", filterEnum);

        // 直接传入枚举，类型严格匹配，没有任何类型转换警告！
        ClientManager.requestGameList(filterEnum);
    }

    // --- 启动状态控制变量 ---
    property int lastLogTime: 0
    property bool everyoneReady: false
    property int currentTotalHumans: 0
    property int currentScourgeCount: 0
    property int currentSentinelCount: 0
    readonly property bool canStartByCount: {
        let mode = RoomManager.selectedMode.toLowerCase();
        if (mode === "solo") {
            return currentSentinelCount >= 1 && currentScourgeCount >= 1;
        } else {
            return currentTotalHumans >= 10;
        }
    }

    readonly property int missingPlayerCount: {
        let req = (RoomManager.selectedMode.toLowerCase() === "solo") ? 2 : 10;
        let slots = RoomManager.getGameSlots;
        let count = 0;
        if (slots) {
            for (var i = 0; i < slots.length; i++) {
                if (slots[i] && slots[i].slotStatus === 2)
                    count++;
            }
        }
        return Math.max(0, req - count);
    }

    function checkStartRequirements() {
        let slots = RoomManager.getGameSlots;
        let sentinel = 0;
        let scourge = 0;
        let total = 0;

        if (slots) {
            for (var i = 0; i < slots.length; i++) {
                if (slots[i] && slots[i].slotStatus === 2) {
                    if (RoomManager.getPlayerName(slots[i].pid) !== "") {
                        total++;
                        if (slots[i].team === 0)
                            sentinel++;
                        else if (slots[i].team === 1)
                            scourge++;
                    }
                }
            }
        }

        let mode = RoomManager.selectedMode.toLowerCase();

        if (mode === "solo") {
            if (sentinel < 1 || scourge < 1) {
                MessagePopupComponent.show(qsTr("Solo 模式需要对阵双方各至少有一名玩家！\n当前状态: 近卫 %1 vs 天灾 %2").arg(sentinel).arg(scourge), MessageType.Warning, true);
                return false;
            }
        } else {
            if (total < 10) {
                MessagePopupComponent.show(qsTr("人数不足，5v5 模式需要至少 10 名玩家。"), MessageType.Warning, true);
                return false;
            }
        }
        return true;
    }

    function refreshRoomTitle() {
        if (RoomManager.selectedMode.toUpperCase() === "SOLO") {
            roomTitle = "DOTA 1 V 1";
        } else {
            roomTitle = "DOTA 5 V 5";
        }
    }

    function refreshLobbySlots() {
        var perfStartedAt = Date.now();
        let slots = RoomManager.getGameSlots;
        // 基础校验：如果没有数据，直接返回失败
        if (!slots || typeof slots === "undefined" || slots.length === 0) {
            return false;
        }

        let newSentinel = [];
        let newScourge = [];
        let readyCount = 0;
        let humanCount = 0;
        let sentinelCount = 0;
        let scourgeCount = 0;

        let meFoundAndNamed = false;
        let myName = GlobalConfig.userName;

        // 构建 PID -> 名称的快速查找表，避免在槽位刷新时进行嵌套循环
        let oldSlotsByPid = {};
        let models = [sentinelModel, scourgeModel];
        for (let modelIndex = 0; modelIndex < models.length; modelIndex++) {
            let model = models[modelIndex];
            for (let slotIndex = 0; slotIndex < model.count; slotIndex++) {
                let oldSlot = model.get(slotIndex);
                if (oldSlot && oldSlot.pid && !(oldSlot.pid in oldSlotsByPid)) {
                    oldSlotsByPid[oldSlot.pid] = oldSlot.name;
                }
            }
        }

        // 1. 遍历并解析底层数据
        for (var i = 0; i < slots.length; i++) {
            let slot = slots[i];
            if (!slot)
                continue;
            let pid = slot.pid;
            let isClosed = (slot.slotStatus === 1);
            let isOccupied = (slot.slotStatus === 2);
            let isComputer = isOccupied && slot.computer !== 0;
            let isHuman = isOccupied && !isComputer;
            let playerName = isHuman ? RoomManager.getPlayerName(pid) : "";
            let hasName = (playerName !== "");
            // let oldName = (i < sentinelModel.count && slot.team === 0) ? sentinelModel.get(i).name : ""
            // if (!hasName && oldName && oldName !== qsTr("正在获取...") && oldName !== qsTr("等待玩家加入")) {
            //     playerName = oldName;
            //     hasName = true;
            // }
            let oldName = "";
            if (isHuman && pid in oldSlotsByPid) {
                oldName = oldSlotsByPid[pid];
            }
            if (!hasName && oldName && oldName !== qsTr("正在获取...") && oldName !== qsTr("等待玩家加入")) {
                playerName = oldName;
                hasName = true;
            }

            if (isOccupied && hasName && playerName === myName) {
                meFoundAndNamed = true;
            }

            // --- 数据提取逻辑 ---
            let displayPlayerName = isClosed ? qsTr("房主") : (hasName ? playerName : (isOccupied ? qsTr("正在获取...") : ""));
            if (isComputer) {
                switch (slot.computerType) {
                case 0:
                    displayPlayerName = qsTr("电脑（简单的）");
                    break;
                case 1:
                    displayPlayerName = qsTr("电脑（中等的）");
                    break;
                case 2:
                    displayPlayerName = qsTr("电脑（疯狂的）");
                    break;
                }
            }
            let stats = (isHuman && hasName) ? RoomManager.getPlayerStats(playerName) : null;
            let pingVal = isHuman ? RoomManager.getPlayerGamePing(pid) : 0;
            let displayPingText = isHuman ? PingHelper.formatPing(pingVal, "") : "";
            let isReady = isHuman ? RoomManager.getPlayerReady(pid) : false;
            let countdownVal = isHuman ? RoomManager.getPlayerCountdown(pid) : 0;
            let isRoomHost = (isOccupied && hasName && playerName === RoomManager.hostName);

            // 如果是本地玩家，同步 UI 准备状态
            if (isOccupied && playerName === myName) {
                if (lobbyView.myReadyStatus !== isReady) {
                    lobbyView.myReadyStatus = isReady;
                }
            }

            if (isHuman && hasName && pid !== 2) {
                humanCount++;
                if (isReady)
                    readyCount++;
                if (slot.team === 0)
                    sentinelCount++;
                else if (slot.team === 1)
                    scourgeCount++;
            }

            let slotObject = {
                "slotIndex": i,
                "pid": isHuman ? pid : 0,
                "warcraftPlayerIndex": isOccupied ? RoomManager.getPlayerSlot(pid) : -1,
                "name": displayPlayerName,
                "isEmpty": !isOccupied && !isClosed,
                "isClosed": isClosed,
                "isComputer": isComputer,
                "isHost": isRoomHost,
                "isReady": (isOccupied && hasName && !isClosed) ? isReady : false,
                "countdown": countdownVal,
                "score": (stats && stats.score) ? stats.score : "",
                "rankName": (stats && stats.rank_name) ? stats.rank_name : "",
                "kda": (stats && stats.kda) ? stats.kda : "",
                "winRate": (stats && stats.winRate) ? stats.winRate : "",
                "escapeRate": (stats && stats.escapeRate) ? stats.escapeRate : "",
                "ping": displayPingText
            };

            if (slot.team === 0) {
                if (newSentinel.length < 5)
                    newSentinel.push(slotObject);
            } else if (slot.team === 1) {
                if (newScourge.length < 5)
                    newScourge.push(slotObject);
            }
        }

        // 2. 更新房间全局状态变量 (总是更新，以便判断人数)
        roomComponent.currentTotalHumans = humanCount;
        roomComponent.currentSentinelCount = sentinelCount;
        roomComponent.currentScourgeCount = scourgeCount;
        roomComponent.everyoneReady = (humanCount > 0 && readyCount === humanCount);

        while (newSentinel.length < 5)
            newSentinel.push(emptySlotTemplate);
        while (newScourge.length < 5)
            newScourge.push(emptySlotTemplate);

        // 3. 决定是否更新 ListModel 的核心逻辑
        let shouldUpdateUI = RoomManager.isInRoom || RoomManager.isInGame || RoomManager.isLaunching || meFoundAndNamed;

        if (shouldUpdateUI) {
            var syncModel = function (model, dataArray) {
                while (model.count < dataArray.length)
                    model.append(emptySlotTemplate);
                while (model.count > dataArray.length)
                    model.remove(model.count - 1);
                for (var j = 0; j < dataArray.length; j++) {
                    var src = dataArray[j];
                    model.setProperty(j, "slotIndex", src.slotIndex);
                    model.setProperty(j, "pid", src.pid);
                    model.setProperty(j, "warcraftPlayerIndex", src.warcraftPlayerIndex);
                    model.setProperty(j, "name", src.name);
                    model.setProperty(j, "isEmpty", src.isEmpty);
                    model.setProperty(j, "isClosed", src.isClosed);
                    model.setProperty(j, "isComputer", src.isComputer);
                    model.setProperty(j, "isHost", src.isHost);
                    model.setProperty(j, "isReady", src.isReady);
                    model.setProperty(j, "countdown", src.countdown);
                    model.setProperty(j, "score", src.score);
                    model.setProperty(j, "rankName", src.rankName);
                    model.setProperty(j, "kda", src.kda);
                    model.setProperty(j, "winRate", src.winRate);
                    model.setProperty(j, "escapeRate", src.escapeRate);
                    model.setProperty(j, "ping", src.ping);
                }
            };
            syncModel(sentinelModel, newSentinel);
            syncModel(scourgeModel, newScourge);
        }

        var perfDurationMs = Date.now() - perfStartedAt;
        if (perfDurationMs >= 16) {
            recordRoomPerformance("槽位刷新耗时较长", ["处理耗时：" + perfDurationMs + " 毫秒", "槽位总数：" + slots.length, "近卫模型数量：" + sentinelModel.count, "天灾模型数量：" + scourgeModel.count, "界面数据已更新：" + (shouldUpdateUI ? "是" : "否")], true);
        }

        return meFoundAndNamed;
    }

    function isMapDownloading(mapName) {
        var list = MapManager.taskList;
        for (var i = 0; i < list.length; i++) {
            if (list[i].name.toLowerCase() === mapName.toLowerCase()) {
                return true;
            }
        }
        return false;
    }

    function hasLocalMap(mapName) {
        DebugHelper.recordSimpleLog("map_verify.log", "--- [QML] 发起地图预检: " + mapName + " ---");

        // 1. 基础路径检查
        if (!RoomManager.checkGamePathValid()) {
            DebugHelper.recordSimpleLog("map_verify.log", "❌ [QML] 预检失败: 游戏路径未设置");
            return false;
        }

        // 2. 设置当前地图
        var realMapFile = getRealFileName(mapName);
        RoomManager.selectedMap = realMapFile;

        // 3. 检查下载状态
        if (isMapDownloading(realMapFile)) {
            DebugHelper.recordSimpleLog("map_verify.log", "⚠ [QML] 跳过校验: 地图正在下载中");
            MessagePopupComponent.show(qsTr("该地图正在下载中，请等待下载完成后再操作"), MessageType.Warning, true);
            return false;
        }

        var targetCrc = RoomManager.serverMapCrc;

        DebugHelper.recordSimpleLog("map_verify.log", "📥 [QML] 当前房间要求的 CRC:", "0x" + targetCrc.toString(16).toUpperCase());

        // 4. 调用 C++ 校验函数
        var success = RoomManager.verifyMapCrc(targetCrc);

        if (success) {
            DebugHelper.recordSimpleLog("map_verify.log", "✅ [QML] 预检通过");
            return true;
        } else {
            DebugHelper.recordSimpleLog("map_verify.log", "❌ [QML] 预检失败: C++ 逻辑返回 false");
            return false;
        }
    }

    function setButtonStatus(flag) {
        var isRunning = GameMonitor.checkGameStatus();
        RoomManager.isGameRunning = isRunning;
        RoomManager.launchProgress = isRunning ? 1.0 : 0.0;
        RoomManager.launchStatusText = isRunning ? qsTr("运行中") : flag ? qsTr("开始游戏") : qsTr("准备");
        launchFinishTimer.stop();
    }

    function setJoinSource() {
        var isWar3Running = GameMonitor.checkGameStatus();
        if (isWar3Running) {
            var gameState = IpcManager.getSceneState();
            console.log("🔍 [JoinSource] 状态分析 - 进程运行: " + isWar3Running + " | 游戏场景码: " + gameState);
            if (gameState !== 0) {
                console.log("ℹ [JoinSource] 游戏已进入战网环境，强制切换至旁听模式 (War3Client)");
                RoomManager.joinSource = RoomManager.War3Client;
            } else {
                console.log("🚀 [JoinSource] 游戏处于主菜单，设置为平台自动化模式 (Launcher)");
                RoomManager.joinSource = RoomManager.Launcher;
            }
        } else {
            console.log("🚀 [JoinSource] 游戏未运行，设置为平台自动化模式 (Launcher)");
            RoomManager.joinSource = RoomManager.Launcher;
        }
    }

    function createRoomAction() {
        if (!RoomManager.isCreating)
            return;
        if (!confirmCreateBtn.enabled)
            return;
        setButtonStatus(true);

        // 1. 验证本地地图
        if (!hasLocalMap(RoomManager.selectedMap)) {
            return;
        }

        // 2. 获取基础数据
        var customName = RoomManager.sendName.trim();
        var modePart = RoomManager.selectedMode.toLowerCase();
        var mapPart = getMapAlias(RoomManager.selectedMap);

        var prefix = "";
        var suffix = "";

        if (modePart === "solo") {
            prefix = "solo";
            suffix = "";
        } else if (modePart.length > 2) {
            prefix = modePart.substring(0, 2);
            suffix = modePart.substring(2);
        } else {
            prefix = modePart;
            suffix = "";
        }

        var modeAndMap = (prefix + mapPart + suffix).toUpperCase();
        console.log("验证通过，最终指令:", modeAndMap);

        AnimationManager.stopRoomNameError();
        // 3. 非空校验
        if (customName === "") {
            MessagePopupComponent.show(qsTr("请输入房间名称"), MessageType.Warning, true);
            AnimationManager.startRoomNameError();
            return;
        }

        // 4. ASCII 校验
        var asciiRegex = /^[\x20-\x7E]+$/;
        if (!asciiRegex.test(customName) || customName.indexOf("|") !== -1) {
            MessagePopupComponent.show(qsTr("房间名仅支持英文、数字和半角符号，且不能包含 |"), MessageType.Error, true);
            AnimationManager.startRoomNameError();
            return;
        }

        // 5. 长度校验
        var maxLength = 15;
        if (customName.length > maxLength) {
            MessagePopupComponent.show(qsTr("房间名过长（最大%1个字符，当前：%2）").arg(maxLength).arg(customName.length), MessageType.Error, true);
            AnimationManager.startRoomNameError();
            return;
        }

        var roomPass = "";
        if (roomComponent.createPasswordEnabled) {
            roomPass = (createRoomPasswordInput ? createRoomPasswordInput.text : roomComponent.createPasswordDraft).trim();
            if (roomPass === "") {
                MessagePopupComponent.show(qsTr("已启用房间密码，请输入密码"), MessageType.Warning, true);
                if (createRoomPasswordInput)
                    createRoomPasswordInput.forceActiveFocus();
                return;
            }
            if (roomPass.indexOf("|") !== -1) {
                MessagePopupComponent.show(qsTr("房间密码不能包含 | 字符"), MessageType.Error, true);
                return;
            }
            var passAsciiRegex = /^[\x20-\x7E]+$/;
            if (!passAsciiRegex.test(roomPass)) {
                MessagePopupComponent.show(qsTr("房间密码仅支持英文、数字和半角符号"), MessageType.Error, true);
                return;
            }
            if (roomPass.length > 16) {
                MessagePopupComponent.show(qsTr("房间密码过长（最大16个字符）"), MessageType.Error, true);
                return;
            }
        }

        console.log("验证通过，指令模式:", modeAndMap, " 房间名:", customName, " 密码:", roomPass === "" ? "无" : "有");
        // 6. 验证通过，执行创建逻辑
        RoomManager.joinSource = RoomManager.Launcher;
        RoomManager.sendPassword = roomPass;
        RoomManager.createGameRoom(modeAndMap, customName, roomPass);

        console.log("🚀 指令已发出，等待服务器响应确认...");
    }

    function buildModeAndMapToken() {
        var modePart = RoomManager.selectedMode.toLowerCase();
        var mapPart = getMapAlias(RoomManager.selectedMap);
        var prefix = "";
        var suffix = "";

        if (modePart === "solo") {
            prefix = "solo";
            suffix = "";
        } else if (modePart.length > 2) {
            prefix = modePart.substring(0, 2);
            suffix = modePart.substring(2);
        } else {
            prefix = modePart;
            suffix = "";
        }
        return (prefix + mapPart + suffix).toUpperCase();
    }

    function applyRoomSettingsUpdate() {
        if (!RoomManager.isOnHost)
            return false;

        var customName = (settingsInput.text || RoomManager.sendName || "").trim();
        var roomPass = "";
        var modeAndMap = buildModeAndMapToken();

        if (customName === "") {
            MessagePopupComponent.show(qsTr("请输入房间名称"), MessageType.Warning, true);
            AnimationManager.startRoomNameError();
            return false;
        }

        var asciiRegex = /^[\x20-\x7E]+$/;
        if (!asciiRegex.test(customName) || customName.indexOf("|") !== -1) {
            MessagePopupComponent.show(qsTr("房间名仅支持英文、数字和半角符号，且不能包含 |"), MessageType.Error, true);
            AnimationManager.startRoomNameError();
            return false;
        }

        if (customName.length > 15) {
            MessagePopupComponent.show(qsTr("房间名过长（最大%1个字符，当前：%2）").arg(15).arg(customName.length), MessageType.Error, true);
            AnimationManager.startRoomNameError();
            return false;
        }

        if (roomComponent.settingsPasswordEnabled) {
            roomPass = (settingsPasswordInput ? settingsPasswordInput.text : roomComponent.settingsPasswordDraft).trim();
            if (roomPass === "") {
                MessagePopupComponent.show(qsTr("已启用房间密码，请输入密码"), MessageType.Warning, true);
                if (settingsPasswordInput)
                    settingsPasswordInput.forceActiveFocus();
                return false;
            }
            if (roomPass.indexOf("|") !== -1) {
                MessagePopupComponent.show(qsTr("房间密码不能包含 | 字符"), MessageType.Error, true);
                return false;
            }
            if (!asciiRegex.test(roomPass)) {
                MessagePopupComponent.show(qsTr("房间密码仅支持英文、数字和半角符号"), MessageType.Error, true);
                return false;
            }
            if (roomPass.length > 16) {
                MessagePopupComponent.show(qsTr("房间密码过长（最大16个字符）"), MessageType.Error, true);
                return false;
            }
        }

        RoomManager.updateGameRoomSettings(modeAndMap, customName, roomPass);
        return true;
    }

    function internalJoinRoom() {
        roomComponent.browseRoomList = false;
        if (listView.currentIndex === -1) {
            MessagePopupComponent.show(qsTr("请先选择一个房间"), MessageType.Warning, true);
            return;
        }

        setButtonStatus(false);

        // 1. 本地地图检查
        if (!hasLocalMap(RoomManager.selectedMap)) {
            return;
        }

        // 2. 基础信息同步
        var roomData = roomModel.get(listView.currentIndex);
        if (!roomData)
            return;
        if (RoomManager.isRoomInCooldown(roomData.name)) {
            console.log("🛡 [UI] 本地拦截: 重入冷却中 -> " + roomData.name);
            return;
        }

        if (roomServerSwitchReadyId === roomData.id) {
            roomServerSwitchReadyId = -1;
        } else {
            var serverLabel = (roomData.server || "").trim();
            var isMissingServer = serverLabel === "" || serverLabel === "—";
            var customLabelWithoutIp = /^(?:Custom|自定义)\s*$/i.test(serverLabel);
            if (isMissingServer || customLabelWithoutIp) {
                var mappedServer = GlobalConfig.serverNameForAddress(roomData.ip || "");
                serverLabel = mappedServer || "";
                console.log("🌐 [RoomList] 标签缺失/无 IP，按房间服务器 IP 映射:", roomData.ip, "->", serverLabel || "未命中，将使用控制端口");
            }

            // NetworkManager.switchServerForRoom(serverLabel, roomData.ip || "", roomData.port || 0)
            pendingRoomServerJoin = {
                "id": roomData.id,
                "name": roomData.name,
                "host": roomData.host,
                "ip": roomData.ip,
                "port": roomData.port,
                "server": roomData.server || ""
            };
            console.log("🌐 [RoomList] 请求验证/切换服务器:", serverLabel || "按房间 IP", roomData.ip, "房间端口:", roomData.port);
            RoomManager.switchServerForRoom(serverLabel, roomData.ip || "");
            return;
        }

        setJoinSource();

        var currentMap = roomData.map || qsTr("未知地图");
        var currentMode = roomData.mode || qsTr("未知模式");
        var currentHost = roomData.host || qsTr("未知房主");
        var currentName = roomData.name || qsTr("未知房间");
        var needsPassword = !!roomData.hasPassword;

        // 加密房：切服完成后再弹密码框
        if (needsPassword && roomComponent.pendingJoinPassword === "") {
            if (roomComponent.joinPasswordPromptActive)
                return;
            roomComponent.joinPasswordPromptActive = true;
            MessagePopupComponent.showPassword(qsTr("房间 [%1] 已加密，请输入密码").arg(currentName), qsTr("请输入房间密码..."), function (password) {
                roomComponent.joinPasswordPromptActive = false;
                var entered = (password || "").trim();
                if (entered === "") {
                    MessagePopupComponent.show(qsTr("请输入房间密码"), MessageType.Warning, true);
                    roomComponent.setButtonStatus(true);
                    return;
                }
                if (typeof ClientManager.verifyRoomPassword === "function" && ClientManager.roomRequiresPassword(currentName) && !ClientManager.verifyRoomPassword(currentName, entered)) {
                    MessagePopupComponent.show(qsTr("房间密码错误"), MessageType.Error, true);
                    roomComponent.setButtonStatus(true);
                    return;
                }
                roomComponent.pendingJoinPassword = entered;
                roomComponent.roomServerSwitchReadyId = roomData.id;
                Qt.callLater(function () {
                    roomComponent.internalJoinRoom();
                });
            }, function () {
                roomComponent.joinPasswordPromptActive = false;
                roomComponent.pendingJoinPassword = "";
                roomComponent.roomServerSwitchReadyId = -1;
                roomComponent.setButtonStatus(true);
                console.log("❌ 用户取消输入房间密码");
            });
            return;
        }

        var joinPass = roomComponent.pendingJoinPassword;
        roomComponent.pendingJoinPassword = "";
        roomComponent.joinPasswordPromptActive = false;

        console.log("🚀 [UI] 准备加入房间");
        console.log("│   ├─ 🗺 地图: " + currentMap);
        console.log("│   ├─ 🕹 模式: " + currentMode);
        console.log("│   ├─ 🏠 房名: " + currentName);
        console.log("│   ├─ 👑 房主: " + currentHost);
        console.log("│   ├─ 🔐 密码: " + (needsPassword ? "有" : "无"));
        console.log("│   └─ 🔢 索引: " + listView.currentIndex);

        mainWindow.globalCancelMatching();

        RoomManager.roomName = currentName;
        RoomManager.selectedMap = getRealFileName(currentMap);
        RoomManager.selectedMode = currentMode;
        RoomManager.requestPreJoin(roomData.ip, roomData.port, GlobalConfig.userName, roomData.host, roomData.name, joinPass);

        console.log("🚀 成功进入房间: " + roomData.name);
        roomComponent.refreshRoomTitle();
    }

    function joinFriendRoom(roomName, hostName) {
        var target = (roomName || "").trim();
        if (!target) {
            MessagePopupComponent.show(qsTr("好友房间信息无效"), MessageType.Warning, true);
            return;
        }
        if (RoomManager.isInRoom && RoomManager.roomName === target) {
            MessagePopupComponent.show(qsTr("你已在该房间中"), MessageType.Info, true);
            return;
        }
        if (RoomManager.isJoining || RoomManager.isInGame) {
            MessagePopupComponent.show(qsTr("当前无法加入房间"), MessageType.Warning, true);
            return;
        }

        var found = null;
        for (var i = 0; i < roomModel.count; i++) {
            var item = roomModel.get(i);
            if (item && item.name === target) {
                found = item;
                break;
            }
        }
        // 名称大小写不敏感兜底
        if (!found) {
            var lower = target.toLowerCase();
            for (var j = 0; j < roomModel.count; j++) {
                var it2 = roomModel.get(j);
                if (it2 && String(it2.name).toLowerCase() === lower) {
                    found = it2;
                    break;
                }
            }
        }

        if (!found) {
            MessagePopupComponent.show(qsTr("未在房间列表中找到「%1」，请稍后刷新再试").arg(target), MessageType.Warning, true);
            return;
        }

        console.log("🔗 [好友进房] 跟踪/接受邀请 →", found.name, found.host || hostName);
        mainWindow.globalCancelMatching();
        RoomManager.roomName = found.name;
        RoomManager.selectedMap = getRealFileName(found.map || "");
        RoomManager.selectedMode = found.mode || "";
        RoomManager.requestPreJoin(found.ip, found.port, GlobalConfig.userName, found.host || hostName || "", found.name, found.passWord || "");
        roomComponent.refreshRoomTitle();
        friendListComponentForRoom.hide();
    }

    function joinRoomAction() {
        if (pendingRoomServerJoin !== null) {
            console.log("⏳ [RoomList] 正在切换房间服务器，忽略重复加入请求");
            return;
        }

        // A. 重复点击拦截
        if (RoomManager.isJoining) {
            console.log("⚠ [UI] 正在加入中，忽略重复点击");
            return;
        }

        // B. 进程运行检查
        if (ProcessHelper.isProcessRunning("war3.exe") && !RoomManager.isLaunching) {
            console.log("⚠ [UI] 检测到进程正在运行，弹出确认窗口");

            MessagePopupComponent.showConfirm(qsTr("检测到游戏正在运行，是否强制关闭并继续加入房间？"), function () {
                console.log("✅ 用户确认：强制关闭并加入");
                if (ProcessHelper.forceTerminateAllProcesses("war3.exe")) {
                    RoomManager.isInGame = false;
                }
                GameManager.cleanup();
                Qt.callLater(function () {
                    internalJoinRoom();
                });
            }, function () {
                console.log("❌ 用户取消：仅更新 UI 状态");
                RoomManager.isGameRunning = true;
                RoomManager.launchStatusText = qsTr("运行中");
            });
            return;
        }

        internalJoinRoom();
    }

    Connections {
        target: RoomManager

        function onRoomServerSwitchCompleted(success, serverName, error) {
            var pending = roomComponent.pendingRoomServerJoin;
            if (pending === null)
                return;
            roomComponent.pendingRoomServerJoin = null;
            if (!success) {
                roomServerSwitchReadyId = -1;
                roomComponent.pendingJoinPassword = "";
                roomComponent.joinPasswordPromptActive = false;
                console.warn("⚠ [RoomList] 切换房间服务器失败，已取消自动加入:", serverName, error);
                return;
            }

            for (var i = 0; i < roomModel.count; i++) {
                var roomData = roomModel.get(i);
                if (roomData.id === pending.id && roomData.name === pending.name && roomData.host === pending.host && roomData.ip === pending.ip && roomData.port === pending.port) {
                    listView.currentIndex = i;
                    roomComponent.selectedRoomId = roomData.id;
                    roomServerSwitchReadyId = roomData.id;
                    RoomManager.selectedMap = getRealFileName(roomData.map);
                    Qt.callLater(function () {
                        roomComponent.internalJoinRoom();
                    });
                    return;
                }
            }

            roomServerSwitchReadyId = -1;
            console.warn("⚠ [RoomList] 切服期间房间已从列表移除或服务器信息改变，取消自动加入");
        }

        function onRegistrationStatusChanged(success, details) {
            if (roomComponent.serverRegionSwitching) {
                serverRegionSwitchTimeout.stop();
                roomComponent.serverRegionSwitching = false;
            }
        }
    }

    function exitRoomAction(actionFlag, launchExitConfirmed) {
        console.log("🔘 [UI] 点击返回大厅/退出房间触发 - 检查状态:");
        console.log("│   ├─ isInRoom:", RoomManager.isInRoom);
        console.log("│   ├─ isOnHost:", RoomManager.isOnHost);
        console.log("│   ├─ isLaunching:", RoomManager.isLaunching);
        console.log("│   ├─ isCreateProcessing:", RoomManager.isCreateProcessing);
        console.log("│   └─ isCreating:", RoomManager.isCreating);

        // 安全获取 Flag，防止枚举未注册时报错导致代码中断
        var qmlLeaveFlag = (typeof NetworkManager.Flag_QmlLeave !== "undefined") ? NetworkManager.Flag_QmlLeave : 3;
        var qmlLeaveKeyEscFlag = (typeof NetworkManager.Flag_QmlLeaveKeyEsc !== "undefined") ? NetworkManager.Flag_QmlLeaveKeyEsc : 4;
        var qmlUnhostFlag = (typeof NetworkManager.Flag_QmlUnhost !== "undefined") ? NetworkManager.Flag_QmlUnhost : 6;
        var qmlUnhostKeyEscFlag = (typeof NetworkManager.Flag_QmlUnhostKeyEsc !== "undefined") ? NetworkManager.Flag_QmlUnhostKeyEsc : 7;
        var cancelBtnFlag = (typeof NetworkManager.Flag_QmlCreateCancelBtn !== "undefined") ? NetworkManager.Flag_QmlCreateCancelBtn : 8;

        var finalFlag = (typeof actionFlag !== "undefined" && actionFlag !== null) ? actionFlag : null;

        var isActualHost = RoomManager.isOnHost; // 不强制依赖 isInRoom，只要标记是房主就允许解散
        var isCreatingNow = RoomManager.isCreateProcessing || RoomManager.isCreating;
        var isUserLeave = finalFlag === null || finalFlag === qmlLeaveFlag || finalFlag === qmlLeaveKeyEscFlag || finalFlag === qmlUnhostFlag || finalFlag === qmlUnhostKeyEscFlag;

        // 对局已经开始时服务器会拒绝 /leave。界面仍回到房间列表，不结束 war3。
        var inRunningGame = (RoomManager.isInGame || RoomManager.isGameRunning) && !isCreatingNow;
        if (inRunningGame && isUserLeave && !launchExitConfirmed) {
            console.log("↩ [UI] 对局进行中，返回房间列表（保留游戏进程）");
            roomComponent.browseRoomList = true;
            return;
        }

        // 游戏正在启动时，玩家主动返回大厅不算普通离房。先确认，取消则保留房间。
        if (!launchExitConfirmed && RoomManager.isLaunching && !isCreatingNow && isUserLeave) {
            console.log("⚠ [UI] 游戏启动中，返回大厅需要确认（秒退惩罚）");
            MessagePopupComponent.showConfirm(qsTr("游戏正在启动，此时退出将视为秒退并受到惩罚。确定要返回大厅吗？"), function () {
                console.log("✅ 用户确认：启动中返回大厅，按秒退处理");
                // 确认秒退：进程在跑则强杀，再继续离房清理
                if (ProcessHelper.isProcessRunning("war3.exe")) {
                    console.log("🛑 [UI] 秒退确认：强制结束 war3.exe");
                    if (ProcessHelper.forceTerminateAllProcesses("war3.exe")) {
                        RoomManager.isInGame = false;
                        RoomManager.isGameRunning = false;
                    }
                    GameManager.cleanup();
                }
                roomComponent.exitRoomAction(actionFlag, true);
            }, function () {
                console.log("ℹ 用户取消：保留房间与启动状态");
            });
            return;
        }

        var humanCount = 0;
        var slots = typeof RoomManager.getGameSlots === "function" ? RoomManager.getGameSlots() : RoomManager.getGameSlots;
        if (slots && slots.length > 0) {
            for (var i = 0; i < slots.length; i++) {
                if (slots[i] && slots[i].slotStatus === 2) {
                    var playerName = RoomManager.getPlayerName(slots[i].pid);
                    if (playerName !== "") {
                        humanCount++;
                    }
                }
            }
        }

        // 1. 如果正在建房阶段
        if (isCreatingNow) {
            var unhostFlag1 = finalFlag !== null ? finalFlag : cancelBtnFlag;
            console.log("🛑 取消创建房间... Flag:", unhostFlag1);
            NetworkManager.handleChatCommand("/unhost", GlobalConfig.userName, "Cancel Room Creation", unhostFlag1);
        } else
        // 2. 如果是房主退出
        if (isActualHost) {
            if (humanCount > 1) {
                var leaveFlag1 = finalFlag !== null ? finalFlag : qmlLeaveFlag;
                console.log("🚶 房主退出 (有多人，移交房主)... Flag:", leaveFlag1);
                NetworkManager.handleChatCommand("/leave", GlobalConfig.userName, "Host Leaves With Players Remaining", leaveFlag1);
            } else {
                var unhostFlag2 = finalFlag !== null ? finalFlag : qmlUnhostFlag;
                console.log("🛑 房主退出 (空房解散)... Flag:", unhostFlag2);
                NetworkManager.handleChatCommand("/unhost", GlobalConfig.userName, "Host Leaves Empty Room", unhostFlag2);
            }
        } else
        // 3. 普通玩家退出 / 兜底退出
        {
            var leaveFlag2 = finalFlag !== null ? finalFlag : qmlLeaveFlag;
            console.log("🚶 退出房间/离开... Flag:", leaveFlag2);
            NetworkManager.handleChatCommand("/leave", GlobalConfig.userName, "Player Leaves Room", leaveFlag2);
        }

        // 主动点击返回大厅时，清理本地 UI 并退回房间列表
        RoomManager.isLaunching = false;
        // cleanupRoomUIState();
        cleanupRoomUIState(false, true);
    }

    function exitGameAction() {
        MessagePopupComponent.showConfirm(qsTr("检测到游戏正在运行，确定要强制退出游戏并返回大厅吗？"), function () {
            console.log("🛑 [Action] 开始执行强制退出游戏程序...");

            // 1. 先向服务器通知退出/解散
            if (RoomManager.isOnHost) {
                console.log("👑 [Exit] 房主正在离开 (发送 /unhost 并携带 Flag_QmlUnhost)...");
                NetworkManager.handleChatCommand("/unhost", GlobalConfig.userName, "Force Exit While Game Running As Host", NetworkManager.Flag_QmlUnhost);
            } else {
                console.log("🚶 [Exit] 玩家正在离开 (发送 /leave 并携带 Flag_QmlLeave)...");
                NetworkManager.handleChatCommand("/leave", GlobalConfig.userName, "Force Exit While Game Running As Player", NetworkManager.Flag_QmlLeave);
            }

            // 2. 物理杀掉游戏进程
            if (ProcessHelper.forceTerminateAllProcesses("war3.exe")) {
                RoomManager.isInGame = false;
            }
            GameManager.cleanup();

            // 3. 断开网络连接与本地状态清理
            RoomManager.requestLeave();

            MessagePopupComponent.show(qsTr("已强制断开游戏并返回大厅"), MessageType.Success, true);
        }, function () {
            console.log("ℹ 用户取消了退出操作");
        });
    }

    function handleReadyAction() {
        lobbyClickAnimation.start();

        // 如果当前处于启动失败状态，点击直接重新调起游戏
        if (RoomManager.isLaunchFailed) {
            console.log("🔄 [UI] 玩家点击 [重新启动]，正在重新调起游戏启动流程...");
            RoomManager.isLaunchFailed = false;
            RoomManager.isLaunching = true;
            RoomManager.launchProgress = 0.0;
            RoomManager.launchStatusText = qsTr("启动中...");
            GlobalConfig.silentMode = true;
            MainUIFunction.launchGame(MainUIFunction.Room);
            return;
        }

        if (RoomManager.isOnHost) {
            if (roomComponent.checkStartRequirements()) {
                console.log("🚀 [UI] 房主发起启动申请");
                launchGameTimer.restart();
            }
        } else {
            console.log("⏳ [UI] 操作进入 1s 冷却锁定");
            startClickCooldownTimer.start();

            let cmd = lobbyView.myReadyStatus ? "/unready" : "/ready";
            let reason = lobbyView.myReadyStatus ? "Player Toggle Unready In Lobby" : "Player Toggle Ready In Lobby";

            NetworkManager.handleChatCommand(cmd, GlobalConfig.userName, reason);
        }
    }

    function finishEnteringRoom() {
        if (!RoomManager.isInRoom)
            return;

        // 如果没有在处理创建/加入，且超时定时器也没在跑，说明早已进入房间大厅，直接返回
        if (!RoomManager.isCreateProcessing && !safetyTimeoutTimer.running)
            return;

        // 设置状态
        RoomManager.isCreateProcessing = false;
        RoomManager.isJoining = false;
        // 停止超时保护
        safetyTimeoutTimer.stop();
        roomComponent.resetChatCooldown();
        console.log("🚀 [UI] 视觉与逻辑同步完成，正式展示房间大厅");
    }

    function cleanupRoomUIState(force = false, preserveRoomFilter = false) {
        // 如果是非强制清理，且当前正在启动或游戏中，连 QML 自身的状态也严禁洗掉！
        if (!force && (RoomManager.isLaunching || RoomManager.isInGame || RoomManager.isReplacingSlot)) {
            console.log("🛡 [QML保护] 正在启动或游戏中，拦截常规 UI 清理！");
            return;
        }

        var keepCreateDialog = !force && RoomManager.isWar3Exiting && RoomManager.isCreating;
        console.log("🧹 [UI彻底清理] 执行清空房间UI状态并退回列表大厅 (force=" + force + ", keepCreateDialog=" + keepCreateDialog + ")...");

        // 1. 将 force 参数透传给 C++
        RoomManager.cleanup(force);

        // 2. 清理 QML 属性与状态。退出 war3 / 战网重登期间保留创建游戏模态框和已填房名。
        if (!keepCreateDialog) {
            RoomManager.sendName = "";
            RoomManager.isCreating = false;
        }
        RoomManager.roomName = "";
        RoomManager.isInRoom = false;
        RoomManager.isInGame = false;
        RoomManager.isJoining = false;
        RoomManager.isLaunching = false;
        RoomManager.isMapMissing = false;
        RoomManager.isEditingSettings = false;
        RoomManager.isVersionSwitching = false;
        RoomManager.isCreateProcessing = false;
        RoomManager.isChatPopupVisible = false;
        RoomManager.isScorePopupVisible = false;
        RoomManager.launchProgress = 0;
        RoomManager.launchStatusText = qsTr("开始游戏");

        roomComponent.pendingRoomServerJoin = null;
        roomComponent.roomServerSwitchReadyId = -1;
        roomComponent.pendingJoinPassword = "";
        roomComponent.joinPasswordPromptActive = false;

        AnimationManager.stopRoomNameError();

        if (preserveRoomFilter) {
            ClientManager.requestGameList(roomComponent.currentRoomFilter);
        } else {
            roomComponent.currentRoomFilter = ClientManager.All;
            ClientManager.requestGameList(ClientManager.All);
        }
        roomComponent.refreshRoomTitle();
        lobbyView.myReadyStatus = false;
        safetyTimeoutTimer.stop();
        launchFinishTimer.stop();
        launchGameTimer.stop();
        GameManager.cleanup();

        if (typeof globalSlotActionPopup !== "undefined" && globalSlotActionPopup.visible) {
            globalSlotActionPopup.close();
        }

        roomComponent.resetChatCooldown();
    }

    // 对局中：Launcher 聊天 → DLL 注入游戏（方案二）；房间中仍走 W3GS
    function dispatchOutgoingChat(txt, sourceDesc) {
        txt = (txt || "").trim();
        if (txt === "")
            return false;

        sourceDesc = sourceDesc || "Room Chat";
        if (txt.startsWith("/")) {
            console.log("⚡ 执行指令:", txt, "|", sourceDesc);
            NetworkManager.handleChatCommand(txt, GlobalConfig.userName, sourceDesc);
            ChatManager.sendMessage(txt, qsTr("我"));
            return true;
        }

        if (RoomManager.isInGame) {
            // 方案二（主路径）：任意文本同步进游戏；方案一宏开启时 AP/NM 的 -random 会在 C++ 内改走 0x60
            // replyTarget: ""=任何人 / __allies__ / __observers__ / 玩家名
            // 历史由 hook 发送回调（TRANSLATE direction=1）记为「我：…」，此处不再重复写入
            console.log("🎮 [Launcher→游戏] 同步聊天:", txt, "|", sourceDesc, "| target=", roomComponent.replyTarget || "任何人", "| randomAction=", NetworkManager.launcherRandomChatActionEnabled(), "| mode=", RoomManager.effectiveMode);
            NetworkManager.sendInGameChat(txt, roomComponent.replyTarget);
            return true;
        }

        // 房间内：盟军/观察者在开局前无对应协议，按公聊处理；玩家名仍走私聊
        var target = roomComponent.replyTarget;
        if (target === "__allies__" || target === "__observers__")
            target = "";

        if (target === "") {
            console.log("📢 发送公聊消息:", txt);
            RoomManager.sendRoomMessage(txt, "");
        } else {
            console.log("🔒 发送私聊消息给:", target, "内容:", txt);
            ClientManager.createChatCommandPacket(txt, target);
        }
        ChatManager.sendMessage(txt, qsTr("我"));
        return true;
    }

    function sendRoomMessage() {
        var txt = modalChatInput.text.trim();
        if (txt === "")
            return;
        dispatchOutgoingChat(txt, "Manual Input From Room Chat Box");
        modalChatInput.text = "";
    }

    // 与大厅发送按钮同一条链路，供真人操作与 AiControl 复用
    function submitLobbyChatCommand(txt, sourceDesc) {
        txt = (txt || "").trim();
        if (txt === "")
            return false;

        var lowTxt = txt.toLowerCase();
        var isBotCommand = lowTxt.startsWith("/bots") || lowTxt.startsWith("/bot");
        var isHostCommand = lowTxt.startsWith("/host");
        sourceDesc = sourceDesc || "Lobby Command Input Send Button";

        if (!RoomManager.isNetworkConnected && !isBotCommand) {
            MessagePopupComponent.show(qsTr("当前未连接到服务器，无法发送消息"), MessageType.Warning, true);
            return false;
        }

        if (!isBotCommand) {
            roomComponent.triggerChatCooldown(isHostCommand ? 12 : 3);
        }

        if (isBotCommand) {
            var botParts = txt.split(/\s+/);
            if (botParts.length >= 2) {
                var server = botParts[1].toUpperCase();
                RoomManager.selectedServer = server;
                console.log("🌐 通过指令同步服务器区域为:", server);
            }
            sourceDesc = "Lobby Command Input For Bot Switch";
        } else if (isHostCommand) {
            var cmdInfo = parseHostCommand(txt);
            if (cmdInfo) {
                if (RoomManager.isCreating) {
                    console.log("⚠ [UI] 正在创建中，忽略重复点击");
                    return false;
                }
                if (!hasLocalMap(cmdInfo.realMapName)) {
                    console.log("🛑 指令建房：地图检查未通过，指令已拦截");
                    return false;
                }

                RoomManager.isCreateProcessing = true;
                lobbyView.myReadyStatus = false;

                var hostParts = txt.split(/\s+/);
                RoomManager.selectedMap = cmdInfo.realMapName;
                RoomManager.selectedMode = cmdInfo.mode;
                RoomManager.sendName = hostParts.slice(2).join(" ");
                RoomManager.roomName = cmdInfo.fullRoomName;
                RoomManager.joinSource = RoomManager.Launcher;

                roomComponent.refreshRoomTitle();
                roomComponent.resetRoomSettingsToDefault();
                console.log("🚀 指令建房环境初始化完成: ", cmdInfo.fullRoomName);
            }
            sourceDesc = sourceDesc.indexOf("AiControl") >= 0 ? sourceDesc : "Lobby Command Input For Host Creation";
        }

        ChatManager.sendMessage(txt, qsTr("我"));
        NetworkManager.handleChatCommand(txt, GlobalConfig.userName, sourceDesc);

        if (typeof chatCommandInput !== "undefined")
            chatCommandInput.text = "";
        return true;
    }

    // 房间内输入指令（与聊天框/快捷输入同一链路）
    function submitRoomChatCommand(txt, sourceDesc) {
        txt = (txt || "").trim();
        if (txt === "")
            return false;

        sourceDesc = sourceDesc || "Manual Input From Room Chat Box";
        dispatchOutgoingChat(txt, sourceDesc);
        if (typeof modalChatInput !== "undefined")
            modalChatInput.text = "";
        if (typeof quickChatInput !== "undefined")
            quickChatInput.text = "";
        return true;
    }

    function handleAiControlChatCommand(command) {
        var txt = (command || "").trim();
        if (txt === "") {
            AiControlManager.notifyLobbyCommandHandled(false, "empty command");
            return;
        }

        var low = txt.toLowerCase();
        var ok = false;
        if (low.startsWith("/host")) {
            // 模拟在大厅聊天框输入 /host
            if (typeof chatCommandInput !== "undefined") {
                chatCommandInput.text = txt;
                chatCommandInput.forceActiveFocus();
            }
            ok = submitLobbyChatCommand(txt, "AiControl Simulated Lobby Chat");
        } else if (low === "/start" || low.startsWith("/start ")) {
            // 模拟进入房间视图后，在房间聊天框输入 /start
            if (typeof quickChatInput !== "undefined") {
                quickChatInput.text = txt;
                quickChatInput.forceActiveFocus();
            }
            ok = submitRoomChatCommand(txt, "AiControl Simulated Room Chat");
        } else if (low === "/minimap" || low.startsWith("/minimap ") || low === "-minimap" || low.startsWith("-minimap ")) {
            // 调试：小地图信号 / 移动镜头。优先用 RemoteControl `minimap ping|move x y`；聊天路径经 NetworkManager → IPC → war3hook 主线程
            // 例：/minimap ping -1500 1200   -minimap ping -1500 1200 0   /minimap move -1500 1200
            ok = RoomManager.isInRoom ? submitRoomChatCommand(txt, "AiControl Minimap") : submitLobbyChatCommand(txt, "AiControl Minimap");
        } else if (low === "/pick" || low.startsWith("/pick ") || low === "-pick" || low.startsWith("-pick ")) {
            // 调试选英雄。例：-pick sf
            ok = RoomManager.isInRoom ? submitRoomChatCommand(txt, "AiControl Pick Hero") : submitLobbyChatCommand(txt, "AiControl Pick Hero");
        } else if (low === "/shop" || low.startsWith("/shop ") || low === "-shop" || low.startsWith("-shop ")) {
            // 调试选酒馆：-shop sentinel_str / -shop 5；底层 0x1B Select（sendTargetClickAction）
            ok = RoomManager.isInRoom ? submitRoomChatCommand(txt, "AiControl Select Shop") : submitLobbyChatCommand(txt, "AiControl Select Shop");
        } else if (low === "/random" || low === "-random") {
            // 调试随机：等同游戏内 -random（NetworkManager → ACTION IPC）
            ok = RoomManager.isInRoom ? submitRoomChatCommand(txt, "AiControl Random Hero") : submitLobbyChatCommand(txt, "AiControl Random Hero");
        } else {
            ok = RoomManager.isInRoom ? submitRoomChatCommand(txt, "AiControl Simulated Room Chat") : submitLobbyChatCommand(txt, "AiControl Simulated Lobby Chat");
        }

        AiControlManager.notifyLobbyCommandHandled(ok, txt);
    }

    function getMapAlias(mapName) {
        if (mapName.includes("6.83d"))
            return "83";
        return "83";
    }

    function getRealFileName(mapName) {
        if (mapName.includes("6.83d"))
            return "DotA v6.83d.w3x";
        return mapName;
    }

    function parseHostCommand(txt) {
        var payload = (txt || "").trim();
        var pipeIdx = payload.indexOf("|");
        if (pipeIdx !== -1)
            payload = payload.substring(0, pipeIdx).trim();

        var parts = payload.split(/\s+/);

        if (parts.length < 2 || parts[0].toLowerCase() !== "/host") {
            return null;
        }

        var modeMapPart = parts[1];
        var rawNamePart = parts.slice(2).join(" ");

        var result = {
            "realMapName": "",
            "mode": "",
            "fullRoomName": ""
        };

        if (modeMapPart.indexOf("83") !== -1) {
            result.realMapName = "DotA v6.83d.w3x";
        } else {
            result.realMapName = RoomManager.selectedMap;
        }

        result.mode = modeMapPart.replace("83", "").toUpperCase();

        if (rawNamePart.length > 0) {
            result.fullRoomName = "[" + modeMapPart + "] " + rawNamePart;
        } else {
            result.fullRoomName = "[" + modeMapPart + "] " + GlobalConfig.userName;
        }

        return result;
    }

    function getMapCleanName(mapName) {
        if (!mapName)
            return qsTr("未知地图");

        let match = mapName.match(/\d+\.\d+[a-z]?/i);

        return match ? "Dota " + match[0] : "Dota";
    }

    function takeSettingsSnapshot() {
        var hasPass = !!(RoomManager.sendPassword && RoomManager.sendPassword.length > 0);
        roomComponent.settingsPasswordEnabled = hasPass;
        roomComponent.settingsPasswordDraft = RoomManager.sendPassword || "";
        settingsSnapshot = {
            "server": RoomManager.selectedServer,
            "mode": RoomManager.selectedMode,
            "map": RoomManager.selectedMap,
            "sendName": RoomManager.sendName,
            "sendPassword": RoomManager.sendPassword,
            "passwordEnabled": hasPass,
            "muteMode": muteModeIndex,
            "onlyAuth": onlyAuthenticated,
            "minScore": currentMinScore,
            "rankIndex": currentRankIndex,
            "minGameTime": minGameTime,
            "minKda": minKda,
            "minGpm": minGpm,
            "minWinRate": minWinRate,
            "maxEscapeRate": maxEscapeRate,
            "minParticipation": minParticipation,
            "minSocialScore": minSocialScore
        };
        console.log("📸 已记录当前房间设置快照");
    }

    function hasSettingsChanged() {
        if (!settingsSnapshot)
            return false;

        var currentName = settingsInput ? settingsInput.text : RoomManager.sendName;
        var currentPassEnabled = roomComponent.settingsPasswordEnabled;
        var currentPass = currentPassEnabled ? ((settingsPasswordInput ? settingsPasswordInput.text : roomComponent.settingsPasswordDraft) || "") : "";
        var snapshotPass = settingsSnapshot.passwordEnabled ? (settingsSnapshot.sendPassword || "") : "";

        return RoomManager.selectedServer !== settingsSnapshot.server || RoomManager.selectedMode !== settingsSnapshot.mode || RoomManager.selectedMap !== settingsSnapshot.map || currentName !== settingsSnapshot.sendName || currentPassEnabled !== !!settingsSnapshot.passwordEnabled || currentPass !== snapshotPass || onlyAuthenticated !== settingsSnapshot.onlyAuth || muteModeIndex !== settingsSnapshot.muteMode || currentMinScore !== settingsSnapshot.minScore || currentRankIndex !== settingsSnapshot.rankIndex || minGameTime !== settingsSnapshot.minGameTime || Math.abs(minKda - settingsSnapshot.minKda) > 0.01 || minGpm !== settingsSnapshot.minGpm || minWinRate !== settingsSnapshot.minWinRate || maxEscapeRate !== settingsSnapshot.maxEscapeRate || minParticipation !== settingsSnapshot.minParticipation || minSocialScore !== settingsSnapshot.minSocialScore;
    }

    function revertSettings() {
        if (!settingsSnapshot)
            return;
        RoomManager.selectedServer = settingsSnapshot.server;
        RoomManager.selectedMode = settingsSnapshot.mode;
        RoomManager.selectedMap = settingsSnapshot.map;
        RoomManager.sendName = settingsSnapshot.sendName;
        RoomManager.sendPassword = settingsSnapshot.sendPassword;
        roomComponent.settingsPasswordEnabled = !!settingsSnapshot.passwordEnabled;
        roomComponent.settingsPasswordDraft = settingsSnapshot.sendPassword || "";
        onlyAuthenticated = settingsSnapshot.onlyAuth;
        muteModeIndex = settingsSnapshot.muteMode;
        currentMinScore = settingsSnapshot.minScore;
        currentRankIndex = settingsSnapshot.rankIndex;
        minGameTime = settingsSnapshot.minGameTime;
        minKda = settingsSnapshot.minKda;
        minGpm = settingsSnapshot.minGpm;
        minWinRate = settingsSnapshot.minWinRate;
        maxEscapeRate = settingsSnapshot.maxEscapeRate;
        minParticipation = settingsSnapshot.minParticipation;
        minSocialScore = settingsSnapshot.minSocialScore;

        RoomManager.isEditingSettings = false;
    }

    function resetRoomSettingsToDefault() {
        console.log("♻ [UI] 重置房间所有限制条件为默认值");

        // 基础开关
        onlyAuthenticated = false;
        muteModeIndex = 0;
        createPasswordEnabled = false;
        createPasswordDraft = "";
        settingsPasswordEnabled = false;
        settingsPasswordDraft = "";

        // 数值限制
        currentMinScore = 0;
        currentRankIndex = 0;
        minGameTime = 20;
        minKda = 0.0;
        minGpm = 0;
        minWinRate = 0;
        maxEscapeRate = 0;
        minParticipation = 0;
        minSocialScore = 0;
    }

    property int currentMinScore: 0
    property int currentRankIndex: 0
    // 权威来源: RoomManager 段位阈值 / 代码 / 称号
    readonly property var rankScoreMap: RoomManager.rankScoreMap
    readonly property var rankCodes: RoomManager.rankCodes
    readonly property var rankTitles: RoomManager.rankTitles
    readonly property var rankFullTitles: RoomManager.rankFullTitles

    function updateRankByScore(score) {
        for (var i = rankScoreMap.length - 1; i >= 0; i--) {
            if (score >= rankScoreMap[i]) {
                currentRankIndex = i;
                return;
            }
        }
    }

    Connections {
        target: ClientManager

        function onGameListUpdated(newList) {
            var perfStartedAt = Date.now();
            var oldCountAtStart = roomModel.count;
            if (newList !== undefined && newList !== null) {
                var activeRoomList = [];
                for (var i = 0; i < newList.length; i++) {
                    var playersText = String(newList[i].players === undefined || newList[i].players === null ? "" : newList[i].players);
                    var playerCount = parseInt(playersText.split("/")[0], 10);
                    if (playerCount !== 0)
                        activeRoomList.push(newList[i]);
                }
                newList = activeRoomList;
            }
            // 0. 判定空数据并清空模型
            if (newList === undefined || newList === null || newList.length === 0) {
                roomModel.clear();
                roomComponent.selectedRoomId = -1;
                listView.currentIndex = -1;
                roomComponent.recordRoomPerformance("空房间列表刷新", ["刷新前房间数量：" + oldCountAtStart, "处理耗时：" + (Date.now() - perfStartedAt) + " 毫秒"]);
                return;
            }
            // 1. 记录当前选中的 ID，用于更新后恢复选中状态
            var targetId = roomComponent.selectedRoomId;

            // --- 优化：构建快速查找表，避免嵌套循环 ---
            // 将新列表转换为 Map，以 ID 为键，实现 O(1) 查找
            var newListMap = {};
            for (var i = 0; i < newList.length; i++) {
                newListMap[newList[i].id] = newList[i];
            }
            var newMapDurationMs = Date.now() - perfStartedAt;
            var phaseStartedAt = Date.now();

            // 2. 差量更新：删除 newList 中已经不存在的旧房间（时间复杂度优化为 O(n)）
            for (var i = roomModel.count - 1; i >= 0; i--) {
                var oldItem = roomModel.get(i);
                if (!oldItem)
                    continue;
                if (!(oldItem.id in newListMap)) {
                    roomModel.remove(i);
                }
            }
            var removeDurationMs = Date.now() - phaseStartedAt;
            phaseStartedAt = Date.now();

            // 3. 更新或添加新数据（时间复杂度优化为 O(n)）
            // 先构建旧列表的快速查找表
            var oldListMap = {};
            for (var i = 0; i < roomModel.count; i++) {
                var item = roomModel.get(i);
                if (item) {
                    oldListMap[item.id] = i;
                }
            }
            var oldMapDurationMs = Date.now() - phaseStartedAt;
            phaseStartedAt = Date.now();

            for (var k = 0; k < newList.length; k++) {
                var newItem = newList[k];
                var foundIndex = oldListMap[newItem.id] !== undefined ? oldListMap[newItem.id] : -1;

                if (foundIndex !== -1) {
                    var itemInModel = roomModel.get(foundIndex);
                    var syncFields = ["ping", "players", "host", "name", "server", "status", "isStarted", "mode", "map", "hasPassword"];

                    syncFields.forEach(function (field) {
                        var newVal = newItem[field] ?? (field === "hasPassword" ? false : "");
                        if (itemInModel[field] !== newVal) {
                            roomModel.setProperty(foundIndex, field, newVal);
                        }
                    });
                } else {
                    roomModel.append(newItem);
                }
            }

            // 4. 恢复选中项（时间复杂度优化为 O(1)，通过使用缓存的 oldListMap）
            if (targetId !== -1) {
                if (targetId in oldListMap) {
                    var selectedIndex = oldListMap[targetId];
                    listView.currentIndex = selectedIndex;
                } else {
                    roomComponent.selectedRoomId = -1;
                    listView.currentIndex = -1;
                }
            }
            var updateDurationMs = Date.now() - phaseStartedAt;
            roomComponent.recordRoomPerformance("房间列表刷新耗时", ["新房间数量：" + newList.length, "刷新前房间数量：" + oldCountAtStart, "刷新后房间数量：" + roomModel.count, "构建新列表索引耗时：" + newMapDurationMs + " 毫秒", "移除旧房间耗时：" + removeDurationMs + " 毫秒", "构建旧列表索引耗时：" + oldMapDurationMs + " 毫秒", "更新房间模型耗时：" + updateDurationMs + " 毫秒", "总处理耗时：" + (Date.now() - perfStartedAt) + " 毫秒"]);
        }

        function onRoomNameChanged(newName) {
            if (newName !== "") {
                console.log("✨ [ClientManager] 房名同步触发:", newName);
            }
        }
    }

    Connections {
        target: RoomManager

        // 系统消息
        function onSystemMessageReceived(message) {
            roomComponent.addSystemMessage(message);
        }

        // 房间人员进出、换位
        function onSlotUpdated() {
            if (RoomManager.isInRoom || RoomManager.isInGame || RoomManager.isLaunching) {
                let isDataReady = roomComponent.refreshLobbySlots();

                if (isDataReady && (RoomManager.isCreateProcessing || RoomManager.isCreating || RoomManager.isJoining)) {
                    roomComponent.finishEnteringRoom();
                }
            }
        }

        // 异步获取到玩家的天梯积分、KDA 等战绩
        function onPlayerStatsUpdated() {
            console.log("📊 [RoomEvent] 战绩详情异步回传");
            console.log("│   └─ 🔄 动作: 更新玩家数据展示");
            let isDataReady = roomComponent.refreshLobbySlots();

            if (isDataReady && (RoomManager.isCreating || RoomManager.isCreateProcessing)) {
                roomComponent.finishEnteringRoom();
            }
        }

        // 加入房间/连接过程中的响应
        function onRoomJoined(success, msg) {
            console.log("🚀 [RoomEvent] 连接状态变更信号");
            console.log("│   ├─ 结果: " + (success ? "✅ 成功" : "❌ 失败"));

            if (success) {
                console.log("🚀 [UI] 连接物理成功，等待同步槽位数据...");
            } else {
                console.log("│   └─ 📝 错误: " + msg);
                cleanupRoomUIState(false, true);
                MessagePopupComponent.show(msg, MessageType.Error, true);
            }
        }

        // 房间虚拟连接断开
        function onDisconnected() {
            console.log("🔌 [RoomEvent] 房间虚拟连接已断开 | isInGame:", RoomManager.isInGame, "isLaunching:", RoomManager.isLaunching);
            lobbyView.myReadyStatus = false;

            // 如果当前正在启动游戏，或者已经处在游戏对局中，这是正常的网络接管，严禁洗掉大厅数据！
            if (RoomManager.isLaunching || RoomManager.isInGame || RoomManager.isReplacingSlot) {
                console.log("☕ [保护] 正在进入游戏流程中，保留大厅槽位与玩家名单，跳过 cleanupRoomUIState");
                return;
            }

            // 只有在真正离开房间、非游戏流程下，才彻底清理
            cleanupRoomUIState(false, true);
        }

        // 平台控制连接断开
        function onNetworkDisconnected() {
            console.log("🔌 [RoomEvent] 房间控制连接已断开");
            cleanupRoomUIState(false, true);
        }

        // 同步房主身份状态
        function onIsOnHostChanged(isOnHost) {
            console.log("👑 [权限同步] 是否为房主: " + isOnHost ? "是" : "不是");
        }

        // 同步房间存续状态
        function onIsInRoomChanged(isInRoom) {
            console.log("🏠 [逻辑同步] 后端通知房间状态: " + (isInRoom ? "已进入" : "已离开"));

            roomComponent.browseRoomList = false;
            if (isInRoom) {
                if (roomComponent.refreshLobbySlots()) {
                    roomComponent.finishEnteringRoom();
                } else {
                    console.log("⏳ [UI] 逻辑已准入，正在等待 W3GS 槽位包到达...");
                }
            }
        }

        // 同步房间存续状态
        function onIsInGameChanged(isInGame) {
            console.log("🏠 [逻辑同步] 后端通知游戏状态: " + (isInGame ? "游戏中" : "已离开"));

            if (typeof globalSlotActionPopup !== "undefined") {
                globalSlotActionPopup.close();
            }

            if (isInGame) {
                forceHideSettingsView();
            } else {
                if (RoomManager.isChatPopupVisible) {
                    RoomManager.isChatPopupVisible = false;
                    roomComponent.popAndRestoreFocus();
                }
                if (RoomManager.isScorePopupVisible) {
                    RoomManager.isScorePopupVisible = false;
                    roomComponent.popAndRestoreFocus();
                }
            }
        }

        // 连接状态改变
        function onIsNetworkConnectedChanged(isConnected) {
            if (!isConnected) {
                if (RoomManager.isWar3Exiting && RoomManager.isCreating) {
                    safetyTimeoutTimer.stop();
                    roomComponent.resetChatCooldown();
                    RoomManager.isCreateProcessing = false;
                    console.log("🚩 [War3Exit] 战网重登中，保留创建游戏模态框");
                    return;
                }
                if (RoomManager.isCreateProcessing) {
                    safetyTimeoutTimer.stop();
                    RoomManager.isCreateProcessing = false;
                    // 明确打上网络断开回滚标记！
                    roomComponent.exitRoomAction(NetworkManager.Flag_QmlNetworkDisconnect);
                }
                console.log("⚡ [Fast-Fail] 检测到网络断开，立即清除发言/建房倒计时锁定！");
                roomComponent.resetChatCooldown();
            }
        }

        // 切换页面
        function onSwitchToSetPath() {
            if (mainWindow) {
                mainWindow.switchToSettingsTab(0);
                AnimationManager.startGamePathError();
            }
        }

        // 版本准换
        function onSwitchToTargetVersion() {
            console.log("🛠 正在进行版本转换，UI 已锁定...");
            RoomManager.isVersionSwitching = true;
        }

        // 发出命令
        function onCreateRoomCommandSent() {
            console.log("🚀 版本校验通过，创建房间指令发出...");
            RoomManager.isVersionSwitching = false;
            RoomManager.isCreateProcessing = true;
        }

        // 创建成功
        function onRoomCreatedSuccessfully(isMigration) {
            console.log(isMigration ? "👑 [UI] 房主权限交接完成" : "✅ [UI] 房间创建成功");
            RoomManager.isCreateProcessing = false;
            safetyTimeoutTimer.stop();
            if (!isMigration && RoomManager.joinSource === RoomManager.Launcher) {
                if (RoomManager.roomName === "") {
                    var modeStr = RoomManager.selectedMode.toUpperCase() + getMapAlias(RoomManager.selectedMap);
                    var finalName = "[" + modeStr + "] " + RoomManager.sendName;

                    console.log("🚀 [UI] 初始创建，设置预设房名: " + finalName);
                    RoomManager.roomName = finalName;
                } else {
                    console.log("ℹ [UI] DLL 已先行同步真实房名 [" + RoomManager.roomName + "]，跳过预设赋值");
                }
            } else {
                console.log("✨ [UI] 来源为魔兽争霸3内部或权限迁移，保持当前房名: " + RoomManager.roomName);
            }

            AnimationManager.stopRoomNameError();

            if (isMigration || roomComponent.refreshLobbySlots()) {
                roomComponent.finishEnteringRoom();
            } else {
                console.log("⏳ [UI] 房间已在服务端建立，等待底层 W3GS 协议入座确认...");
            }

            if (isMigration) {
                console.log("👑 [UI] " + qsTr("原房主已离开，你成为了新的房主"));
            } else {
                console.log("✅ [UI] " + qsTr("房间创建指令发送成功，等待数据就绪"));
            }
        }

        // 房间设置热更新确认（服务端下发 MSG_ROOM_SETTINGS_CHANGED）
        function onRoomSettingsUpdated(serverRoomName, hasPassword) {
            roomComponent.refreshRoomTitle();
            if (settingsView.isSavingSettings) {
                roomSettingsSaveTimer.stop();
                settingsView.isSavingSettings = false;
                MessagePopupComponent.show(qsTr("房间设置已更新"), MessageType.Success, true);
                RoomManager.isEditingSettings = false;
                roomComponent.popAndRestoreFocus();
            }
        }

        // 房间设置热更新失败（保留弹窗与用户输入）；错误提示由 C++ showMessage 统一弹出，这里不重复弹
        function onRoomSettingsUpdateFailed(errorMessage, errorCode) {
            if (settingsView.isSavingSettings) {
                roomSettingsSaveTimer.stop();
                settingsView.isSavingSettings = false;
            }
        }

        // 创建失败
        function onRoomCreatedFailed(errorMessage, errorCode) {
            console.log("❌ 创建失败:", errorMessage, "错误码:", errorCode);
            RoomManager.isCreateProcessing = false;
            roomComponent.resetChatCooldown();
            safetyTimeoutTimer.stop();

            // 使用枚举常量比对，语义明确！
            if (errorCode === ErrorCode.ERR_NAME_TOO_LONG || errorCode === ErrorCode.ERR_GAME_NAME_EXISTS) {
                console.log("⚠ 触发房间名红框警告");
                if (createRoomView.opacity > 0) {
                    console.log("🛠 [UI] 保留创建窗口供用户修改");
                    RoomManager.isCreating = true;
                    AnimationManager.startRoomNameError();
                    createRoomNameInput.forceActiveFocus();
                } else {
                    console.log("ℹ [UI] 用户已关闭界面，忽略状态恢复");
                }
            } else {
                AnimationManager.stopRoomNameError();
            }

            // 弹窗提示直接展示文本 errorMessage
            MessagePopupComponent.show(errorMessage, MessageType.Error, true);

            // 统一 QML 清理
            if (!RoomManager.isInRoom) {
                cleanupRoomUIState();
            }
        }

        function onMapVerifyFailed(message, errorCode) {
            console.log("🗺 地图校验异常:", message, "错误码:", errorCode);
            MessagePopupComponent.show(message, MessageType.Warning, true);
            // 明确打上地图校验失败退出标记！
            roomComponent.exitRoomAction(NetworkManager.Flag_QmlMapVerifyFail);
        }

        // 加入失败
        function onRoomJoinedFailed(reason) {
            console.log("❌ 加入失败:", reason);
            MessagePopupComponent.show(reason, MessageType.Error, true);

            // 统一 QML 清理
            cleanupRoomUIState(false, true);
        }

        // 监听服务器确认解散房间的信号
        function onUnhostCommandConfirmed() {
            console.log("✅ [RoomEvent] 收到服务器解散确认，执行 UI 重置");
            // cleanupRoomUIState()
            cleanupRoomUIState(false, true);
        }

        // 拒绝重入
        function onRejoinRejected(remainingMs) {
            console.log("📥 [RoomEvent] 收到重入拒绝信号，剩余:", remainingMs, "ms");
            let sec = (remainingMs / 1000).toFixed(1);
            MessagePopupComponent.show(qsTr("您刚离开此房间，请等待 %1 秒后再重新进入").arg(sec), MessageType.Warning, true);
        }

        // 房主变更
        function onRoomHostChanged(isMe, newHostName) {
            console.log("📥 [RoomEvent] 收到房主变更信号. isMe:", isMe, " Name:", newHostName);
            if (isMe) {
                MessagePopupComponent.show(qsTr("原房主已离开，你成为了新的房主"), MessageType.Success, true);
            } else {
                MessagePopupComponent.show(qsTr("原房主已离开，玩家 [%1] 成为了新的房主").arg(newHostName || qsTr("未知")), MessageType.Info, true);
            }
        }

        // 房间名称变更
        function onRoomNameChanged(newName) {
            if (newName !== "") {
                console.log("✨ [RoomManager] 房名同步触发:", newName);
            }
        }

        // 启动游戏检测
        function onStartWar3Received(success, errorMsg, playerList) {
            if (success) {
                roomComponent.forceHideSettingsView();
                console.log("✅ 准入检查通过，服务器同步名单: " + JSON.stringify(playerList));

                RoomManager.isLaunching = true;

                // 复用条件：war3 在跑 + 平台拉起 + 钩子已装 + isLaunching（普通/AI 共用）
                if (MainUIFunction.shouldReuseRunningWar3Process()) {
                    console.log("☕ [启动过滤] 复用平台已启动的 war3（joinSource=" + RoomManager.joinSource + ", hook=" + MainUIFunction.isWar3HookPresent() + ", launching=" + RoomManager.isLaunching + ")");
                    RoomManager.launchProgress = 1.0;
                    RoomManager.launchStatusText = qsTr("运行中");
                    RoomManager.isGameRunning = true;
                    RoomManager.isLaunching = false;
                } else if (RoomManager.joinSource === RoomManager.War3Client && ProcessHelper.isProcessRunning("war3.exe")) {
                    // 魔兽客户端列表进房：进程本就由游戏侧打开，跳过平台二次拉起
                    console.log("☕ [启动过滤] War3Client 入局且 war3 已在运行，跳过平台调起");
                    RoomManager.launchProgress = 1.0;
                    RoomManager.launchStatusText = qsTr("运行中");
                    RoomManager.isGameRunning = true;
                    RoomManager.isLaunching = false;
                } else {
                    console.log("🚀 [启动过滤] 执行物理调起（joinSource=" + RoomManager.joinSource + ", war3=" + ProcessHelper.isProcessRunning("war3.exe") + ", hook=" + MainUIFunction.isWar3HookPresent() + ")");
                    GlobalConfig.silentMode = true;
                    MainUIFunction.launchGame(MainUIFunction.Room);
                }
            } else {
                console.log("❌ 启动被拦截: " + errorMsg);
                RoomManager.isLaunching = false;
                RoomManager.launchProgress = 0.0;
                if (RoomManager.isOnHost) {
                    RoomManager.launchStatusText = qsTr("开始游戏");
                } else {
                    RoomManager.launchStatusText = lobbyView.myReadyStatus ? qsTr("取消准备") : qsTr("准备");
                }

                MessagePopupComponent.show(errorMsg, MessageType.Error, true);
            }
        }

        // 收到建主指令
        function onHostCommandReceived(fullText) {
            console.log("🎮 [UI同步] 收到来自游戏内的建主指令:", fullText);
            var cmdInfo = roomComponent.parseHostCommand(fullText);

            if (cmdInfo) {
                RoomManager.isCreateProcessing = true;
                lobbyView.myReadyStatus = false;

                RoomManager.selectedMap = cmdInfo.realMapName;
                RoomManager.selectedMode = cmdInfo.mode;
                roomComponent.refreshRoomTitle();

                var parts = fullText.split(/\s+/);
                RoomManager.sendName = parts.slice(2).join(" ");
                RoomManager.roomName = cmdInfo.fullRoomName;

                console.log("✅ [UI同步] 界面已同步为游戏内建主状态");
            }
        }

        // 收到反馈消息
        function onShowMessage(message, type, pathAnimation) {
            console.log("收到消息:", message, "类型:", type);
            if (pathAnimation) {
                AnimationManager.startGamePathError();
            }

            if (message) {
                MessagePopupComponent.show(message, type, true);
            }

            if (type === MessageType.Error || type === MessageType.Warning) {
                if (RoomManager.isCreateProcessing || safetyTimeoutTimer.running) {
                    console.log("🛑 [UI] 收到错误/警告反馈，立即停止 10s 建房超时保护定时器，防止二次弹窗");
                    safetyTimeoutTimer.stop();
                    roomComponent.resetChatCooldown();
                    RoomManager.isCreateProcessing = false;
                }
            }
        }
    }

    Connections {
        target: GameManager

        function onIsHeroPickingChanged() {
            if (GameManager.isHeroPicking && !GameManager.isHeroPickCompleted) {
                heroPickView.confirmedLocalHeroId = -1;
                if (heroPickView.pendingHeroPickId !== -1)
                    heroPickView.pendingHeroPickId = -1;
            }
            if (GameManager.isHeroPicking && !RoomManager.isInGame) {
                console.log("🔄 [状态自动纠偏] 选人开始，同步置 RoomManager.isInGame = true");
                RoomManager.setIsInGame(true, "GameManager::onIsHeroPickingChanged");
            }

            if (GameManager.isHeroPicking) {
                // heroPickView.localPickedHeroId = -1;
                // heroPickView.selectedAttributeFilter = 0;
                // console.log("🚀 [时机正确] 进入正式选人阶段 (isHeroPicking = true)，开始统计 RD 英雄池：");
                // dumpRDPool();
                console.log("🚀 [时机正确] 进入正式选人阶段 (isHeroPicking = true)");
            }
        }

        function onIsHeroPickCompletedChanged() {
            if (GameManager.isHeroPickCompleted && heroPickView.pendingHeroPickId !== -1) {
                heroPickView.pendingHeroPickId = -1;
            }
        }

        function onHeroPickChangedTriggerChanged() {
            var confirmedHeroId = GameManager.getLastPickedHeroIndex();
            if (heroPickView.pendingHeroPickId !== -1 && heroPickView.pendingHeroPickId === confirmedHeroId && GameManager.isHeroPicked(confirmedHeroId)) {
                if (!heroPickView.isCmMode)
                    heroPickView.confirmedLocalHeroId = confirmedHeroId;
                heroPickView.pendingHeroPickId = -1;
            }
        }

        function onAiHeroPickRequested(heroIndex) {
            if (heroIndex < 0 || heroPickView.isCmMode)
                return;
            if (GameManager.isHeroPicked(heroIndex)) {
                heroPickView.confirmedLocalHeroId = heroIndex;
                heroPickView.pendingHeroPickId = -1;
            } else {
                heroPickView.pendingHeroPickId = heroIndex;
            }
        }

        function onIsHeroWaitingChanged() {
            if (GameManager.isHeroWaiting && !RoomManager.isInGame) {
                console.log("🔄 [状态自动纠偏] 进入等待阶段，同步置 RoomManager.isInGame = true");
                RoomManager.setIsInGame(true, "GameManager::onIsHeroWaitingChanged");
            }
        }

        function onHeroWaitTimerStart() {
            GameManager.setPreviewHeroIndex(-1);
            heroPickView.selectedAttributeFilter = 0;
            heroPickView.pendingHeroPickId = -1;
            heroPickView.confirmedLocalHeroId = -1;
            if (!RoomManager.isInGame) {
                console.log("🔄 [状态自动纠偏] 收到 heroWaitTimerStart，同步置 RoomManager.isInGame = true");
                RoomManager.setIsInGame(true, "GameManager::onHeroWaitTimerStart");
            }
        }

        function onHeroPoolRandomChanged() {
            var currentCount = 0;
            var maxHeroes = GameManager.maxDota83Hero || 112;
            for (var i = 1; i <= maxHeroes; i++) {
                if (GameManager.isHeroInRandomPool(i))
                    currentCount++;
            }
            console.log("📥 [RD池动态写入] 收到 heroPoolRandomChanged 信号 ➔ 当前累计英雄数: " + currentCount);

            if (currentCount === 0) {
                roomComponent.rdPoolDumpedForCurrentGame = false;
            }

            if (currentCount === 24 && !roomComponent.rdPoolDumpedForCurrentGame) {
                roomComponent.rdPoolDumpedForCurrentGame = true;
                console.log("🔔 [关键节点到达] 当前池子已达 " + currentCount + " 个英雄：");
                dumpRDPool();
            }
        }

        function onNotYourTurnPickReceived() {
            console.log("🚫 [QML] 收到未轮到选人信号，重置选中状态并弹出提示");

            heroPickView.pendingHeroPickId = -1;
            heroPickView.confirmedLocalHeroId = -1;
            // 1. 取消当前本地选中的高亮英雄，恢复为未选状态
            GameManager.setPreviewHeroIndex(-1);

            // 2. 弹出黄色警告弹窗提示用户
            var cmPhaseTrigger = GameManager.cmDraftUiTrigger;
            var isCmBanPhase = heroPickView.isCmMode && GameManager.getCmDraftPhase() === 1;
            var notTurnMessage = isCmBanPhase ? qsTr("没有轮到你禁用") : qsTr("没有轮到你选择");
            console.log("🚫 [未轮到提示] CM禁用阶段: " + isCmBanPhase + " | 文案: " + notTurnMessage);
            MessagePopupComponent.show(notTurnMessage, MessageType.Warning, true);
        }

        function dumpRDPool() {
            var poolHeroes = [];
            var totalCount = 0;
            var maxHeroes = GameManager.maxDota83Hero || 112;

            for (var i = 1; i <= maxHeroes; i++) {
                if (GameManager.isHeroInRandomPool(i)) {
                    totalCount++;
                    var heroName = GameManager.getHeroName(i);
                    var attr = GameManager.getHeroAttribute(i);
                    var attrStr = attr === 1 ? "力" : (attr === 2 ? "敏" : "智");
                    poolHeroes.push("[" + i + "] " + heroName + "(" + attrStr + ")");
                }
            }

            console.log("---------------- 🎲 [RD 英雄池最终统计] ----------------");
            console.log("│ ├─ 统计总数: " + totalCount + " 个 (期望: 24 个)");
            console.log("│ ├─ 详细名单:");
            for (var k = 0; k < poolHeroes.length; k++) {
                var branch = (k === poolHeroes.length - 1) ? "│ └─ " : "│ ├─ ";
                console.log(branch + (k + 1) + ". " + poolHeroes[k]);
            }

            console.log("---------------- 🔍 [RD 原始 24 槽位排查] ----------------");
            for (var slot = 1; slot <= 24; slot++) {
                var hId = GameManager.getHeroPoolRandomValue(slot);
                var hName = GameManager.getHeroName(hId);
                var hAttr = GameManager.getHeroAttribute(hId);
                console.log("槽位 [" + slot + "] ➔ HeroId: " + hId + " (" + hName + ") | 属性: " + hAttr);
            }

            console.log("-----------------------------------------------------");
        }
    }

    Connections {
        target: VersionManager

        function onSwitchStarted(versionName) {
            RoomManager.isVersionSwitching = true;
        }

        function onSwitchFinished(success, version, message, flags, needContinue, isCreating) {
            console.log("消息标志：", flags);
            RoomManager.isVersionSwitching = false;
            if (success) {
                if (flags & MessageType.ShowSuccess) {
                    MessagePopupComponent.show(qsTr("版本转换成功: ") + message, MessageType.Success, true);
                }
            } else {
                if (flags & MessageType.ShowError) {
                    if (message !== "") {
                        MessagePopupComponent.show(qsTr("版本转换失败: ") + message, MessageType.Error, true);
                    }
                }
                RoomManager.isCreateProcessing = false;
            }
        }
    }

    property var limitConfig: [
        {
            "label": qsTr("天梯积分下限"),
            "min": 0,
            "max": 10000,
            "decimals": 0,
            "ph": "3000",
            "unit": qsTr("分")
        },
        {
            "label": qsTr("平台等级限制"),
            "options": RoomManager.rankCodes,
            "titles": RoomManager.rankTitles,
            "fullTitles": RoomManager.rankFullTitles,
            "unit": qsTr("级")
        },
        {
            "label": qsTr("平均游戏时长"),
            "min": 0,
            "max": 60.0,
            "decimals": 0,
            "ph": "20",
            "unit": qsTr("分钟")
        },
        {
            "label": qsTr("平均KDA要求"),
            "min": 0,
            "max": 50.0,
            "decimals": 1,
            "ph": "3.0",
            "unit": ""
        },
        {
            "label": qsTr("平均GPM要求"),
            "min": 0,
            "max": 1000,
            "decimals": 0,
            "ph": "150",
            "unit": ""
        },
        {
            "label": qsTr("胜率要求"),
            "min": 0,
            "max": 100,
            "decimals": 0,
            "ph": "45",
            "unit": "%"
        },
        {
            "label": qsTr("最高逃跑率"),
            "min": 0,
            "max": 100,
            "decimals": 0,
            "ph": "5",
            "unit": "%"
        },
        {
            "label": qsTr("最低参战率"),
            "min": 0,
            "max": 100,
            "decimals": 0,
            "ph": "30",
            "unit": "%"
        },
        {
            "label": qsTr("玩家素质分"),
            "min": 0,
            "max": 100,
            "decimals": 0,
            "ph": "95",
            "unit": qsTr("分")
        }
    ]

    readonly property var emptySlotTemplate: {
        return {
            "slotIndex": -1,
            "pid": 0,
            "warcraftPlayerIndex": -1,
            "name": "",
            "isEmpty": true,
            "isClosed": false,
            "isComputer": false,
            "isHost": false,
            "isReady": false,
            "countdown": 0,
            "score": "",
            "rankName": "",
            "kda": "",
            "winRate": "",
            "escapeRate": "",
            "ping": ""
        };
    }

    property var sentinelData: [emptySlotTemplate, emptySlotTemplate, emptySlotTemplate, emptySlotTemplate, emptySlotTemplate]
    property var scourgeData: [emptySlotTemplate, emptySlotTemplate, emptySlotTemplate, emptySlotTemplate, emptySlotTemplate]

    Timer {
        id: launchFinishTimer
        interval: 600
        repeat: false
        onTriggered: {
            console.log("🏁 启动动画播放完毕，连接接管状态由后端事件维护");
            RoomManager.launchProgress = 1.0;
            RoomManager.launchStatusText = qsTr("运行中");
        }
    }

    Timer {
        id: startClickCooldownTimer
        interval: 1000
        repeat: false
    }

    Timer {
        id: delayAskTimer
        interval: 100
        repeat: false
        onTriggered: {
            if (!RoomManager.isInRoom || RoomManager.isLaunching) {
                console.log("状态校验：当前正在合法启动流程中，忽略弹窗");
                return;
            }
            // 平台已拉起且钩子在线：视为合法会话，不弹清理框（普通/AI 共用）
            if (MainUIFunction.shouldReuseRunningWar3Process() || (ProcessHelper.isProcessRunning("war3.exe") && MainUIFunction.isWar3HookPresent() && (RoomManager.isInGame || RoomManager.isGameRunning))) {
                console.log("状态校验：平台钩子会话仍在，忽略残留进程清理弹窗");
                return;
            }

            console.log("状态校验：非启动流程检测到游戏运行，弹出清理请求");
            MessagePopupComponent.showConfirm(qsTr("检测到游戏正在运行，为避免启动冲突并确保功能生效，是否强制关闭当前进程？"), function () {
                if (ProcessHelper.forceTerminateAllProcesses("war3.exe")) {
                    RoomManager.isInGame = false;
                }
                GameManager.cleanup();
            }, function () {
                console.log("用户取消关闭");
            });
        }
    }

    Connections {
        target: GlobalConfig

        function onClearedSessionSuccessfully() {
            roomComponent.latestSystemMessage = qsTr("暂无记录");
            systemMsgModel.clear();
            sentinelModel.clear();
            scourgeModel.clear();
            roomModel.clear();
            cleanupRoomUIState(true);
            console.log("🧼 [UI] 全局会话已清除。");
            console.log("│   └─ ℹ 房间状态（InRoom/Creating/Joining/Settings）已由 C++ RoomManager 底层自动重置，UI 已同步同步。");
        }
    }

    Connections {
        target: MapManager

        function onMapMissing(mapName) {
            console.log("收到地图缺失信号:", mapName);
            RoomManager.isMapMissing = true;

            MessagePopupComponent.showConfirm(qsTr("本地未检测到地图文件 %1，是否立即从服务器下载？").arg(mapName), function () {
                console.log("用户确认下载:", mapName);
                MapManager.startDownload(mapName);
            }, function () {
                console.log("用户拒绝下载");
                RoomManager.isCreateProcessing = false;
            });
        }

        // 第二个参数为地图文件名（MapManager 已依次尝试 CN1/CN2/US1/当前服务器/自定义保底源）
        function onDownloadFinished(success, mapName) {
            if (success) {
                RoomManager.isMapMissing = false;
                MessagePopupComponent.show(qsTr("地图下载成功！"), MessageType.Success, true);
            } else {
                MessagePopupComponent.show(qsTr("地图 %1 下载失败：所有下载源均不可用").arg(mapName), MessageType.Error, true);
            }
        }
    }

    Connections {
        target: MainUIFunction

        function onLaunchProgress(percent, status, source) {
            if (source !== MainUIFunction.Room)
                return;
            console.log("启动进度:", percent, "% - ", status);
            if (percent === 0) {
                RoomManager.isLaunching = false;
                RoomManager.isGameRunning = false;
                RoomManager.launchProgress = 0.0;
                RoomManager.launchStatusText = qsTr("开始游戏");
                launchFinishTimer.stop();
            } else if (percent > 0 && percent < 100) {
                if (RoomManager.isGameRunning)
                    return;
                if (launchFinishTimer.running)
                    return;
                RoomManager.launchProgress = percent / 100.0;
                RoomManager.launchStatusText = status ? status : qsTr("启动中 %1%").arg(percent);
            } else if (percent >= 100) {
                // 1. 进度满格
                RoomManager.launchProgress = 1.0;
                RoomManager.launchStatusText = qsTr("启动完成");

                // 2. 启动延时计时器，让 100% 满格动画完整播完
                if (!launchFinishTimer.running) {
                    launchFinishTimer.restart();
                }
            }
        }

        function onGameStateChanged(isRunning, stateFlag) {
            if (stateFlag === 0) {} else if (stateFlag === 1) {
                RoomManager.launchProgress = 1.0;
            } else {
                RoomManager.launchProgress = 0.0;
            }

            if (!isRunning) {
                var currentTime = Date.now();
                var interval = 5000;
                if (currentTime - lastLogTime >= interval) {
                    console.log("游戏未运行，同步UI（退房/重开策略由 RoomManager.handleWar3ProcessExited 决定）");
                    lastLogTime = currentTime;
                }

                // C++ 已按启动阶段/120s 保护决定留房重开或退房；QML 只停动画，避免覆盖「重新启动」。
                launchFinishTimer.stop();
                if (RoomManager.isLaunchFailed) {
                    RoomManager.isGameRunning = false;
                } else if (!RoomManager.isInRoom) {
                    RoomManager.isGameRunning = false;
                    RoomManager.isInGame = false;
                    RoomManager.launchProgress = 0.0;
                    RoomManager.launchStatusText = qsTr("开始游戏");
                } else if (!RoomManager.isLaunching) {
                    RoomManager.isGameRunning = false;
                    RoomManager.launchProgress = 0.0;
                    if (!RoomManager.launchStatusText || RoomManager.launchStatusText.length === 0)
                        RoomManager.launchStatusText = qsTr("开始游戏");
                }
            } else {
                console.log("游戏已启动，进度条拉满并等待完成动画...");
                RoomManager.launchProgress = 1.0;
                if (!launchFinishTimer.running && RoomManager.isGameRunning) {
                    launchFinishTimer.restart();
                }
                lastLogTime = 0;
            }
        }

        function onShowMessage(message, type, pathAnimation) {
            console.log("收到消息:", message, "类型:", type);
            if (message) {
                MessagePopupComponent.show(message, type, true);
            }
            if (pathAnimation) {
                AnimationManager.startGamePathError();
            }
        }

        function onAskToTerminateProcessWhenWait() {
            console.log("收到游戏启动信号，准备延迟校验...");
            delayAskTimer.restart();
        }

        function onAskToTerminateProcessWhenLaunch() {
            console.log("收到清理进程请求");
            // 普通/AI 共用：仅当平台拉起 + 钩子已装 + isLaunching 时复用，不弹窗
            if (MainUIFunction.shouldReuseRunningWar3Process()) {
                console.log("☕ [启动复用] 平台 war3+钩子会话有效，跳过确认弹窗与二次启动");
                RoomManager.isLaunching = false;
                RoomManager.isGameRunning = true;
                RoomManager.launchProgress = 1.0;
                RoomManager.launchStatusText = qsTr("运行中");
                launchFinishTimer.stop();
                return;
            }
            MessagePopupComponent.showConfirm(qsTr("检测到游戏正在运行，是否强制关闭并继续启动？"), function () {
                MainUIFunction.forceKillAndLaunch();
            }, function () {
                console.log("用户取消启动，由于游戏已在运行，更新UI为运行中状态");
                RoomManager.isLaunching = false;
                RoomManager.isGameRunning = true;
                RoomManager.launchProgress = 1.0;
                RoomManager.launchStatusText = qsTr("运行中");
                launchFinishTimer.stop();
            });
        }

        function onGameLaunchedSuccessfully(source) {
            if (source !== MainUIFunction.Room)
                return;
            RoomManager.launchProgress = 1.0;
            RoomManager.launchStatusText = qsTr("运行中");
            console.log("游戏进程启动成功，等待房间连接接管");
        }

        function onSwitchToSetPath() {
            if (mainWindow) {
                mainWindow.switchToSettingsTab(0);
                AnimationManager.startGamePathError();
            }
        }
    }

    Connections {
        target: AiControlManager
        enabled: AiControlManager.enabled

        function onPrepareUiRequested() {
            // 房间页已加载时，确认 Tab 焦点并回告准备完成
            if (typeof chatCommandInput !== "undefined" && chatCommandInput.visible) {
                chatCommandInput.forceActiveFocus();
            }
            Qt.callLater(function () {
                if (AiControlManager.running)
                    AiControlManager.notifyUiPrepared();
            });
        }

        function onLobbyChatCommandRequested(command) {
            console.log("🤖 [AiControl] 房间页收到模拟聊天指令:", command);
            roomComponent.handleAiControlChatCommand(command);
        }
    }

    // 在线玩家邀请模态框（房间空位 / 侧栏邀请 共用）
    OnlinePlayerComponent {
        id: onlinePlayerComponent
        parent: Overlay.overlay
        onInviteRequested: function (playerId, playerName, slotIndex) {
            if (!RoomManager.isInRoom || !RoomManager.roomName) {
                MessagePopupComponent.show(qsTr("请先进入房间后再邀请好友"), MessageType.Warning, true);
                return;
            }
            friendListComponentForRoom.inviteFriendToRoom(playerName, RoomManager.roomName, RoomManager.hostName || GlobalConfig.userName);
        }
    }

    // 1. 侧边栏
    FriendListComponent {
        id: friendListComponentForRoom
        x: -300
        y: 0
        width: 300
        height: parent.height
        clip: true
        z: 100

        onFriendInvited: function (friendId, friendName) {
            if (!RoomManager.isInRoom || !RoomManager.roomName) {
                MessagePopupComponent.show(qsTr("请先进入房间后再邀请好友"), MessageType.Warning, true);
                return;
            }
            friendListComponentForRoom.inviteFriendToRoom(friendName, RoomManager.roomName, RoomManager.hostName || GlobalConfig.userName);
        }

        onJoinRoomRequested: function (roomName, hostName) {
            // 已在房间页：直接进房；否则交给 mainWindow 跨 Tab 暂存
            if (roomComponent.visible)
                roomComponent.joinFriendRoom(roomName, hostName);
            else if (typeof mainWindow !== "undefined" && mainWindow.requestFriendRoomJoin)
                mainWindow.requestFriendRoomJoin(roomName, hostName);
        }

        onFriendTracked: function (friendId, friendName) {
            console.log("跟踪好友:", friendName, friendId);
        }

        onFriendStatsRequested: (friendId, friendName) => {
            console.log("正在准备玩家数据:", friendName);
            if (typeof RoomManager !== "undefined" && RoomManager.viewPlayerStats)
                RoomManager.viewPlayerStats(friendName || friendId);
            else if (typeof mainWindow !== "undefined" && mainWindow.switchToTab)
                mainWindow.switchToTab(0);
        }
    }

    ChannelListComponent {
        id: channelListComponentForRoom
        x: parent.width
        y: 0
        z: 100
        width: 300
        height: parent.height
        clip: true
    }

    // 2. 中间挤压容器 (手风琴效果)
    Item {
        id: accordionContainerForRoom
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left

        // 计算偏移量
        property int leftMarginValue: friendListComponentForRoom.listVisible ? 300 : 0
        property int rightMarginValue: channelListComponentForRoom.listVisible ? 300 : 0

        anchors.leftMargin: leftMarginValue
        width: parent.width - leftMarginValue - rightMarginValue

        clip: true

        // 动画
        Behavior on anchors.leftMargin {
            NumberAnimation {
                duration: 300
                easing.type: Easing.OutCubic
            }
        }
        Behavior on width {
            NumberAnimation {
                duration: 300
                easing.type: Easing.OutCubic
            }
        }

        Rectangle {
            id: mainRoomOuterShell
            visible: RoomManager.isInRoom || RoomManager.isInGame || RoomManager.isLaunching

            opacity: visible ? 1.0 : 0.0
            Behavior on opacity {
                NumberAnimation {
                    duration: 250
                }
            }

            anchors.fill: parent
            z: -5
            radius: 0
            color: ThemeManager.cardBackgroundColor
            border.color: ThemeManager.glassBorderHighlight
            border.width: 1
        }

        // 2.1 顶部栏
        Item {
            id: topBarForMatchContainer
            anchors {
                top: parent.top
                left: parent.left
                right: parent.right
            }
            height: 60

            TopBarComponent {
                id: topBarForRoom
                anchors.fill: parent
                myPoints: roomComponent.myPoints
                onlinePlayers: roomComponent.onlinePlayers
                // 传递引用，让TopBar能控制它们
                friendListComponent: friendListComponentForRoom
                shoppingBagComponent: channelListComponentForRoom
            }
        }

        // 2.2 主要内容区 (房间列表 OR 游戏大厅)
        Item {
            id: contentContainer
            anchors {
                top: topBarForMatchContainer.bottom
                left: parent.left
                right: parent.right
                bottom: parent.bottom
            }

            // ------------------------------------------
            // A. 房间列表视图
            // ------------------------------------------
            Item {
                id: roomListView
                anchors.fill: parent
                visible: opacity > 0
                opacity: !roomComponent.anyModalOpen && (roomComponent.browseRoomList || (!RoomManager.isInRoom && !RoomManager.isInGame && !RoomManager.isCreating && !RoomManager.isLaunching && !RoomManager.isReplacingSlot)) ? 1 : 0
                scale: !roomComponent.anyModalOpen && (roomComponent.browseRoomList || (!RoomManager.isInRoom && !RoomManager.isInGame && !RoomManager.isCreating && !RoomManager.isLaunching && !RoomManager.isReplacingSlot)) ? 1 : 0.95
                onVisibleChanged: {
                    if (visible) {
                        Qt.callLater(function () {
                            if (chatCommandInput.enabled) {
                                chatCommandInput.forceActiveFocus();
                            }
                        });
                        console.log("🎮 进入房间列表，焦点已锁定至 roomListView");
                    }
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 200
                    }
                }
                Behavior on scale {
                    NumberAnimation {
                        duration: 200
                    }
                }

                Rectangle {
                    id: roomListOuterBackground
                    anchors.fill: parent
                    radius: 0
                    color: ThemeManager.cardBackgroundColor
                    border.color: ThemeManager.glassBorderHighlight
                    border.width: 1
                    z: -1
                }

                Rectangle {
                    id: listContainer
                    anchors {
                        top: parent.top
                        left: parent.left
                        right: parent.right
                        bottom: bottomActionBarContainer.top
                    }
                    color: "transparent"
                    border.width: 0

                    // 顶部标题栏 + 过滤选项卡容器
                    Item {
                        id: listTopBar
                        height: 40
                        anchors {
                            top: parent.top
                            topMargin: 12
                            left: parent.left
                            right: parent.right
                            leftMargin: 15
                            rightMargin: 15
                        }

                        // 1. 标题
                        ScrollingLabelComponent {
                            id: listTitleLabel
                            text: qsTr("游戏房间列表")
                            width: 160
                            height: parent.height
                            anchors {
                                left: parent.left
                                verticalCenter: parent.verticalCenter
                            }
                            horizontalAlignment: Text.AlignLeft
                            verticalAlignment: Text.AlignVCenter
                            color: ThemeManager.accentSecondaryColor
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeH3
                            font.bold: true
                        }

                        // 2. 右侧：胶囊分段选项卡 (Segmented Tab Bar)
                        Rectangle {
                            id: filterTabContainer
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            height: 32
                            width: 216
                            radius: 6
                            color: ThemeManager.tertiaryColor
                            border.color: ThemeManager.borderColor
                            border.width: 1

                            Row {
                                anchors.fill: parent
                                anchors.margins: 2
                                spacing: 2

                                Repeater {
                                    model: [
                                        {
                                            "name": qsTr("等待中"),
                                            "filter": ClientManager.WaitingOnly
                                        },
                                        {
                                            "name": qsTr("游戏中"),
                                            "filter": ClientManager.StartedOnly
                                        },
                                        {
                                            "name": qsTr("全部"),
                                            "filter": ClientManager.All
                                        }
                                    ]

                                    Rectangle {
                                        id: tabItem
                                        width: (filterTabContainer.width - 4 - 4) / 3
                                        height: parent.height
                                        radius: 4

                                        // 比对枚举值
                                        readonly property bool isSelected: roomComponent.currentRoomFilter === modelData.filter
                                        color: isSelected ? ThemeManager.accentColor : (tabMouseArea.containsMouse ? ThemeManager.backgroundHoverColor : "transparent")

                                        Behavior on color {
                                            ColorAnimation {
                                                duration: 150
                                            }
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.name
                                            font.family: ThemeManager.fontFamilyMain
                                            font.pixelSize: ThemeManager.fontSizeSmall
                                            font.bold: tabItem.isSelected
                                            color: tabItem.isSelected ? ThemeManager.textColor : ThemeManager.textMutedColor
                                        }

                                        MouseArea {
                                            id: tabMouseArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                // 点击直接传入真正的 C++ 枚举对象
                                                roomComponent.setRoomFilter(modelData.filter);
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    Rectangle {
                        id: listHeader
                        height: 35
                        anchors {
                            top: listTopBar.bottom
                            topMargin: 10
                            left: parent.left
                            right: parent.right
                            leftMargin: 15
                            rightMargin: 15
                        }
                        color: "transparent"
                        visible: listView.count > 0

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 15
                            anchors.rightMargin: 15
                            spacing: 10

                            // 0. 锁图标占位
                            Item {
                                Layout.preferredWidth: 24
                                Layout.fillHeight: true
                            }

                            // 1. 房间名称
                            Text {
                                text: qsTr("房间名称")
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            Text {
                                text: qsTr("服务器")
                                Layout.preferredWidth: 140
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 2. 房主
                            Text {
                                text: qsTr("房主")
                                Layout.preferredWidth: 200
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 3. 地图
                            Text {
                                text: qsTr("地图")
                                Layout.preferredWidth: 100
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 4. 模式
                            Text {
                                text: qsTr("模式")
                                Layout.preferredWidth: 100
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 5. 人数
                            Text {
                                text: qsTr("人数")
                                Layout.preferredWidth: 100
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 6. 状态
                            Text {
                                text: qsTr("状态")
                                Layout.preferredWidth: 100
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }

                            // 7. 延迟
                            Text {
                                text: qsTr("延迟")
                                Layout.preferredWidth: 100
                                horizontalAlignment: Text.AlignLeft
                                verticalAlignment: Text.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textMutedColor
                            }
                        }

                        // 表头装饰线
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 1
                            color: ThemeManager.borderColor
                            opacity: 0.2
                        }
                    }

                    // 下拉刷新指示器
                    Item {
                        id: refreshIndicator
                        width: parent.width
                        height: 60
                        anchors.top: listHeader.bottom
                        z: 1
                        visible: listView.contentY < 0

                        Text {
                            id: refreshText
                            anchors.centerIn: parent
                            text: listView.contentY < -60 ? qsTr("松开立即刷新") : ""
                            color: ThemeManager.textMutedColor
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeBody
                            font.bold: listView.contentY < -60
                            opacity: Math.min(1.0, -listView.contentY / 60)
                            scale: Math.min(1.1, 0.9 + (-listView.contentY / 300))
                            Behavior on color {
                                ColorAnimation {
                                    duration: 200
                                }
                            }
                            Behavior on scale {
                                NumberAnimation {
                                    duration: 100
                                }
                            }
                        }
                    }

                    // 房间列表
                    ListView {
                        id: listView
                        anchors {
                            top: listHeader.bottom
                            topMargin: 5
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                            margins: 15
                        }
                        z: 2
                        clip: true
                        enabled: !roomComponent.roomJoinInProgress
                        model: roomModel

                        add: Transition {
                            NumberAnimation {
                                property: "opacity"
                                from: 0
                                to: 1
                                duration: 250
                            }
                        }

                        displaced: Transition {
                            NumberAnimation {
                                properties: "x,y"
                                duration: 200
                                easing.type: Easing.OutQuad
                            }
                        }

                        cacheBuffer: 1000

                        spacing: 8
                        flickableDirection: Flickable.VerticalFlick
                        boundsBehavior: Flickable.DragAndOvershootBounds

                        Column {
                            anchors.centerIn: parent
                            spacing: 12
                            visible: listView.count === 0 && !ClientManager.isRefreshing

                            Text {
                                text: "💤"
                                font.pixelSize: 40
                                anchors.horizontalCenter: parent.horizontalCenter
                                opacity: 0.5
                            }

                            Text {
                                text: qsTr("当前暂无活跃房间")
                                color: ThemeManager.textDisabledColor
                                font.pixelSize: ThemeManager.fontSizeBody
                                font.bold: true
                                anchors.horizontalCenter: parent.horizontalCenter
                            }

                            Text {
                                text: qsTr("下拉列表或等待自动更新")
                                color: ThemeManager.textMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }

                        onDraggingChanged: {
                            if (!dragging && contentY < -60) {
                                console.log("🔄 [RoomList] 触发下拉刷新...");
                                ClientManager.requestGameList(roomComponent.currentRoomFilter);
                            }
                            maximumFlickVelocity: 1500;
                        }

                        delegate: Rectangle {
                            id: roomDelegate
                            width: listView.width
                            height: 50
                            radius: 6
                            // readonly property bool isStartedRoom: status === qsTr("游戏中")
                            readonly property bool isStartedRoom: isStarted
                            enabled: !isStartedRoom
                            opacity: isStartedRoom ? 0.5 : 1.0
                            color: isStartedRoom ? ThemeManager.backgroundDisabledColor : (id === roomComponent.selectedRoomId ? ThemeManager.extraTertiaryColor : ThemeManager.gradientEndColor)
                            border.width: isStartedRoom ? 0 : (id === roomComponent.selectedRoomId ? 1 : 0)
                            border.color: isStartedRoom ? ThemeManager.borderDisabledColor : ThemeManager.accentSecondaryColor

                            RowLayout {
                                anchors.fill: parent
                                anchors.margins: 15
                                spacing: 10

                                // 0. 锁图标
                                Item {
                                    Layout.preferredWidth: 24
                                    Layout.fillHeight: true
                                    Text {
                                        anchors.centerIn: parent
                                        text: "🔒"
                                        visible: hasPassword
                                        color: ThemeManager.accentColor
                                        font.pixelSize: ThemeManager.fontSizeBody
                                    }
                                }

                                // 1. 房间名称
                                ScrollingLabelComponent {
                                    font.bold: true
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: name
                                    color: ThemeManager.textColor
                                    Layout.fillWidth: true
                                    horizontalAlignment: Text.AlignLeft
                                }

                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: server
                                    color: ThemeManager.accentSecondaryColor
                                    Layout.preferredWidth: 140
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 2. 房主
                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: host
                                    color: ThemeManager.textDisabledColor
                                    Layout.preferredWidth: 200
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 3. 地图
                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: getMapCleanName(map)
                                    color: ThemeManager.textDisabledColor
                                    Layout.preferredWidth: 100
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 4. 模式
                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: mode
                                    color: ThemeManager.textDisabledColor
                                    Layout.preferredWidth: 100
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 5. 人数
                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: players
                                    color: ThemeManager.accentColor
                                    Layout.preferredWidth: 100
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 6. 状态
                                ScrollingLabelComponent {
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                    text: status
                                    color: {
                                        // if (status === qsTr("游戏中")) return ThemeManager.warningColor;
                                        if (isStarted)
                                            return ThemeManager.warningColor;
                                        if (status === qsTr("房间已满"))
                                            return ThemeManager.errorColor;
                                        return ThemeManager.successColor;
                                    }
                                    Layout.preferredWidth: 100
                                    horizontalAlignment: Text.AlignLeft
                                }

                                // 7. 延迟
                                ScrollingLabelComponent {
                                    id: pingLabel
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                    text: ping + "ms"
                                    color: ThemeManager.successColor
                                    Layout.preferredWidth: 100
                                    horizontalAlignment: Text.AlignLeft

                                    transformOrigin: Item.Center
                                    onTextChanged: pingPopAnim.restart()

                                    SequentialAnimation {
                                        id: pingPopAnim
                                        NumberAnimation {
                                            target: pingLabel
                                            property: "scale"
                                            to: 1.12
                                            duration: 80
                                            easing.type: Easing.OutQuad
                                        }
                                        NumberAnimation {
                                            target: pingLabel
                                            property: "scale"
                                            to: 1.0
                                            duration: 150
                                            easing.type: Easing.OutCubic
                                        }
                                    }

                                    Behavior on color {
                                        ColorAnimation {
                                            duration: 200
                                        }
                                    }
                                }
                            }

                            MouseArea {
                                anchors.fill: parent
                                enabled: !roomDelegate.isStartedRoom && !roomComponent.roomJoinInProgress
                                onClicked: {
                                    listView.currentIndex = index;
                                    roomComponent.selectedRoomId = id;
                                    var realMapName = getRealFileName(map);
                                    RoomManager.selectedMap = realMapName;
                                }
                                onDoubleClicked: {
                                    listView.currentIndex = index;
                                    roomComponent.selectedRoomId = id;
                                    RoomManager.selectedMap = getRealFileName(map);
                                    // joinRoomAction()
                                    Qt.callLater(function () {
                                        roomComponent.joinRoomAction();
                                    });
                                }
                            }
                        }
                    }

                    // Rectangle {
                    //     z: 10
                    //     anchors.top: listView.top
                    //     anchors.left: listView.left
                    //     anchors.right: listView.right
                    //     anchors.bottom: listView.bottom
                    //     visible: roomComponent.roomJoinProgressVisible
                    //     color: ThemeManager.alpha(ThemeManager.primaryColor, 0.72)
                    //
                    //     MouseArea {
                    //         anchors.fill: parent
                    //         acceptedButtons: Qt.AllButtons
                    //         onPressed: mouse => mouse.accepted = true
                    //         onWheel: wheel => wheel.accepted = true
                    //     }
                    //
                    //     Text {
                    //         anchors.centerIn: parent
                    //         text: qsTr("正在加入房间...")
                    //         color: ThemeManager.textColor
                    //         font.family: ThemeManager.fontFamilyMain
                    //         font.pixelSize: ThemeManager.fontSizeH4
                    //         font.bold: true
                    //     }
                    // }
                }

                // 底部总区域容器
                Rectangle {
                    id: bottomActionBarContainer
                    anchors {
                        left: parent.left
                        right: parent.right
                        bottom: parent.bottom
                    }
                    height: 90
                    color: "transparent"

                    // 1. 测量工具：计算发送按钮文字宽度
                    TextMetrics {
                        id: sendBtnMetrics
                        font.family: ThemeManager.fontFamilyMain
                        font.pixelSize: ThemeManager.fontSizeBody
                        text: qsTr("发送")
                    }

                    // 2. 逻辑控制中心
                    property bool historyOpen: false

                    onHistoryOpenChanged: {
                        if (historyOpen) {
                            hideAnim.stop();
                            showAnim.start();
                        } else {
                            showAnim.stop();
                            hideAnim.start();
                        }
                    }

                    Timer {
                        id: globalCheckTimer
                        interval: 150
                        running: true
                        repeat: true
                        onTriggered: {
                            var pos = inputZone.mapToGlobal(0, 0);
                            var recordH = historyRecordBox.height > 0 ? historyRecordBox.height + 10 : 0;
                            var startY = pos.y - recordH;
                            var totalH = inputZone.height + recordH;
                            if (mainWindow.active) {
                                if (GlobalConfig.isClickedOutside(pos.x, startY, inputZone.width, totalH, true)) {
                                    if (chatCommandInput.activeFocus) {
                                        console.log("⚓ [UI] 检测到本应用内的点击外部行为，释放输入框焦点");
                                        chatCommandInput.focus = false;
                                    }
                                }
                            }
                        }
                    }

                    // 3. 主布局
                    RowLayout {
                        id: bottomActionBar
                        anchors {
                            bottom: parent.bottom
                            left: parent.left
                            right: parent.right
                            leftMargin: 15
                            rightMargin: 15
                            bottomMargin: 20
                        }
                        spacing: 20

                        Item {
                            id: inputZone
                            Layout.fillWidth: true
                            Layout.preferredHeight: 50

                            // A. 历史记录框
                            Rectangle {
                                id: historyRecordBox
                                width: parent.width
                                anchors.bottom: lobbyInputWrapper.top
                                anchors.bottomMargin: 10
                                z: 100
                                clip: true
                                color: ThemeManager.secondaryColor
                                radius: ThemeManager.borderRadiusLg
                                border.color: ThemeManager.borderColor
                                border.width: 1
                                opacity: 0
                                height: 0

                                property int itemHeight: 30
                                property int maxItems: 5
                                property int targetHeight: maxItems * itemHeight + 45 + 30

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 0

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.leftMargin: 5
                                        Layout.rightMargin: 5
                                        Layout.bottomMargin: 8

                                        Text {
                                            text: qsTr("消息记录")
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                        }

                                        // 清除记录按钮
                                        Text {
                                            id: clearHistoryText
                                            text: qsTr("清除")
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            visible: chatListView.count > 0

                                            color: {
                                                if (clearHistoryMouseArea.pressed)
                                                    return Qt.darker(ThemeManager.accentColor, 1.5);
                                                if (clearHistoryMouseArea.containsMouse)
                                                    return ThemeManager.accentColor;
                                                return ThemeManager.textDisabledColor;
                                            }

                                            scale: clearHistoryMouseArea.pressed ? 0.9 : 1.0
                                            Behavior on scale {
                                                NumberAnimation {
                                                    duration: 100
                                                }
                                            }
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: 150
                                                }
                                            }

                                            MouseArea {
                                                id: clearHistoryMouseArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    console.log("QML: 点击清除记录");
                                                    ChatManager.clearHistory();
                                                }
                                            }
                                        }
                                    }

                                    // 分割线
                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: ThemeManager.borderColor
                                        opacity: 0.3
                                        Layout.bottomMargin: 5
                                    }

                                    Text {
                                        text: qsTr("暂无记录")
                                        visible: chatListView.count === 0
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        verticalAlignment: Text.AlignVCenter
                                        horizontalAlignment: Text.AlignHCenter
                                        color: ThemeManager.textDisabledColor
                                        font.pixelSize: ThemeManager.fontSizeBody
                                    }

                                    ListView {
                                        id: chatListView
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        model: ChatManager
                                        spacing: 0
                                        clip: true
                                        visible: count > 0
                                        interactive: true

                                        // 1. 集成自定义滚动条
                                        ScrollBar.vertical: CustomScrollBarComponent {
                                            id: customScrollBar
                                            policy: chatListView.contentHeight > chatListView.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                                            anchors.right: parent.right
                                            anchors.rightMargin: 2
                                            z: 200
                                        }

                                        // 2. 自动滚动到底部逻辑
                                        onCountChanged: {
                                            Qt.callLater(chatListView.positionViewAtEnd);
                                        }

                                        // 3. 委托部分
                                        delegate: Item {
                                            width: chatListView.width
                                            height: historyRecordBox.itemHeight

                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.margins: 2
                                                anchors.rightMargin: customScrollBar.visible ? 12 : 2

                                                color: itemMouseArea.containsMouse ? ThemeManager.backgroundHoverColor : "transparent"
                                                radius: ThemeManager.borderRadiusSm

                                                RowLayout {
                                                    anchors.fill: parent
                                                    anchors.leftMargin: 10
                                                    spacing: 12

                                                    Text {
                                                        text: model.time.split(" ")[1]
                                                        color: ThemeManager.textMutedColor
                                                        font.family: ThemeManager.fontFamilyTime
                                                        font.pixelSize: ThemeManager.fontSizeBody
                                                    }

                                                    Text {
                                                        text: globalSafeMode ? "" : (model.displayText || model.content || "")
                                                        color: ThemeManager.textColor
                                                        font.pixelSize: ThemeManager.fontSizeBody
                                                        font.family: ThemeManager.fontFamilyMain
                                                        elide: globalSafeMode ? Text.ElideNone : Text.ElideRight
                                                        Layout.fillWidth: true
                                                        clip: true
                                                    }
                                                }

                                                MouseArea {
                                                    id: itemMouseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    onClicked: {
                                                        chatCommandInput.text = model.content;
                                                        chatCommandInput.forceActiveFocus();
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }

                            // B. 输入框容器
                            Rectangle {
                                id: lobbyInputWrapper
                                anchors.fill: parent
                                color: ThemeManager.secondaryColor
                                radius: ThemeManager.borderRadiusLg
                                border.color: chatCommandInput.activeFocus ? ThemeManager.accentSecondaryColor : ThemeManager.borderColor
                                border.width: 2

                                RowLayout {
                                    anchors.fill: parent
                                    spacing: 0
                                    anchors.leftMargin: 6
                                    anchors.rightMargin: 4

                                    Rectangle {
                                        id: historyToggleBtn
                                        Layout.preferredWidth: 36
                                        Layout.preferredHeight: 36
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: 6
                                        color: historyToggleMouse.containsMouse || bottomActionBarContainer.historyOpen ? ThemeManager.backgroundHoverColor : "transparent"
                                        border.width: bottomActionBarContainer.historyOpen ? 1 : 0
                                        border.color: ThemeManager.accentSecondaryColor

                                        Text {
                                            anchors.centerIn: parent
                                            text: "🕒"
                                            font.pixelSize: ThemeManager.fontSizeH4
                                            color: bottomActionBarContainer.historyOpen ? ThemeManager.accentSecondaryColor : ThemeManager.textMutedColor
                                        }

                                        MouseArea {
                                            id: historyToggleMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: bottomActionBarContainer.historyOpen = !bottomActionBarContainer.historyOpen

                                            ToolTip.visible: containsMouse
                                            ToolTip.text: qsTr("消息记录")
                                            ToolTip.delay: 300
                                        }
                                    }

                                    TextField {
                                        id: chatCommandInput
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        leftPadding: 15
                                        color: ThemeManager.textColor
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody

                                        // 1. 冷却中禁用输入与回车
                                        enabled: !roomComponent.isChatInCooldown
                                        opacity: enabled ? 1.0 : 0.5
                                        Behavior on opacity {
                                            NumberAnimation {
                                                duration: 150
                                            }
                                        }

                                        // 2. 冷却时提示倒计时
                                        placeholderText: roomComponent.isChatInCooldown ? qsTr("冷却中，请等待 %1 秒...").arg(roomComponent.chatCooldownSeconds) : ""

                                        background: Item {}

                                        // 回车事件：非冷却且有文本时才允许触发
                                        onAccepted: {
                                            if (enabled && text.trim().length > 0) {
                                                sendBtn.clicked();
                                            }
                                        }

                                        Item {
                                            id: placeholderLayer
                                            anchors.fill: parent
                                            anchors.leftMargin: chatCommandInput.leftPadding
                                            clip: true

                                            // 冷却期间不轮播预设文案，优先显示上面的倒计时 placeholderText
                                            visible: chatCommandInput.text === "" && !chatCommandInput.activeFocus && !roomComponent.isChatInCooldown

                                            property var phrases: ["你好，有人一起开黑么？", "/bots CN1", "/host rd83 1k~4k", "/unhost", "/w Burning 还有多久打完？", "/follow Burning"]
                                            property int currentIndex: 0

                                            Text {
                                                id: textA
                                                text: placeholderLayer.phrases[placeholderLayer.currentIndex]
                                                anchors.fill: parent
                                                verticalAlignment: Text.AlignVCenter
                                                color: ThemeManager.textDisabledColor
                                                font: chatCommandInput.font
                                                y: 0
                                            }

                                            Text {
                                                id: textB
                                                anchors.fill: parent
                                                verticalAlignment: Text.AlignVCenter
                                                color: ThemeManager.textDisabledColor
                                                font: chatCommandInput.font
                                                y: parent.height
                                                opacity: 0
                                            }

                                            ParallelAnimation {
                                                id: scrollAnim
                                                NumberAnimation {
                                                    target: textA
                                                    property: "y"
                                                    to: -placeholderLayer.height
                                                    duration: 400
                                                    easing.type: Easing.OutCubic
                                                }
                                                NumberAnimation {
                                                    target: textA
                                                    property: "opacity"
                                                    to: 0
                                                    duration: 400
                                                }
                                                NumberAnimation {
                                                    target: textB
                                                    property: "y"
                                                    to: 0
                                                    duration: 400
                                                    easing.type: Easing.OutCubic
                                                }
                                                NumberAnimation {
                                                    target: textB
                                                    property: "opacity"
                                                    to: 1
                                                    duration: 400
                                                }

                                                onStopped: {
                                                    placeholderLayer.currentIndex = (placeholderLayer.currentIndex + 1) % placeholderLayer.phrases.length;
                                                    textA.text = placeholderLayer.phrases[placeholderLayer.currentIndex];
                                                    textA.y = 0;
                                                    textA.opacity = 1;
                                                    textB.y = placeholderLayer.height;
                                                    textB.opacity = 0;
                                                }
                                            }

                                            Timer {
                                                id: placeholderTimer
                                                interval: 3000
                                                running: placeholderLayer.visible
                                                repeat: true
                                                onTriggered: {
                                                    var nextIdx = (placeholderLayer.currentIndex + 1) % placeholderLayer.phrases.length;
                                                    textB.text = placeholderLayer.phrases[nextIdx];
                                                    scrollAnim.start();
                                                }
                                            }
                                        }
                                    }

                                    Rectangle {
                                        width: 1
                                        Layout.preferredHeight: 20
                                        color: ThemeManager.borderColor
                                        opacity: chatCommandInput.text.trim().length > 0 ? 0.6 : 0.2
                                    }

                                    RippleButtonComponent {
                                        id: sendBtn
                                        // 冷却中显示倒计时秒数，平时显示发送
                                        text: roomComponent.isChatInCooldown ? (roomComponent.chatCooldownSeconds + "s") : sendBtnMetrics.text

                                        Layout.preferredWidth: Math.max(60, sendBtnMetrics.width + 30)
                                        Layout.preferredHeight: 38
                                        Layout.alignment: Qt.AlignVCenter

                                        btnColor: "transparent"
                                        borderColor: "transparent"

                                        // 冷却中或无内容时禁用按钮
                                        enabled: !roomComponent.isChatInCooldown && chatCommandInput.text.trim().length > 0
                                        opacity: enabled ? 1.0 : 0.4

                                        textColor: enabled ? ThemeManager.accentSecondaryColor : ThemeManager.textDisabledColor

                                        onClicked: {
                                            var txt = chatCommandInput.text.trim();
                                            if (txt === "" || roomComponent.isChatInCooldown)
                                                return;
                                            roomComponent.submitLobbyChatCommand(txt);
                                        }
                                    }
                                }
                            }
                        }

                        Item {
                            id: rightButtonsContainer
                            Layout.preferredWidth: 450
                            Layout.preferredHeight: 50

                            Rectangle {
                                id: gameSettingsPopup
                                anchors.bottom: parent.top
                                anchors.bottomMargin: 10
                                anchors.right: parent.right
                                width: 380
                                z: 100
                                clip: true
                                color: ThemeManager.secondaryColor
                                radius: ThemeManager.borderRadiusLg
                                border.color: ThemeManager.borderColor
                                border.width: 1

                                property bool panelActive: false
                                property bool childIsHovered: false

                                onPanelActiveChanged: {
                                    if (panelActive) {
                                        console.log("🛠 正在校验显示输出环境...");
                                        SettingsManager.checkAndFixResolution();
                                    }
                                }

                                Component.onCompleted: {
                                    SettingsManager.checkAndFixResolution();
                                }

                                opacity: panelActive ? 1 : 0
                                height: panelActive ? 180 + 45 : 0

                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: 200
                                    }
                                }
                                Behavior on height {
                                    NumberAnimation {
                                        duration: 250
                                        easing.type: Easing.OutCubic
                                    }
                                }

                                function getDisplayModeText(mode) {
                                    return parseInt(mode) === 0 ? qsTr("全屏模式") : qsTr("窗口模式");
                                }
                                function getRenderModeText(val) {
                                    return parseInt(val) === 1 ? "OpenGL" : "DirectX";
                                }
                                function getQualityText(val) {
                                    var names = [qsTr("高"), qsTr("中"), qsTr("低")];
                                    return names[parseInt(val)] || qsTr("高");
                                }
                                function getBinaryText(val) {
                                    return parseInt(val) === 0 ? qsTr("开启") : qsTr("关闭");
                                }
                                function getEnableText(val) {
                                    return val ? qsTr("开启") : qsTr("关闭");
                                }
                                function getFrequencyText(val) {
                                    var num = Number(val);
                                    if (isNaN(num) || num <= 0.01) {
                                        return qsTr("完全禁止");
                                    }
                                    var formatted = (num % 1 === 0) ? num.toFixed(0) : num.toFixed(1);
                                    return qsTr("%1次/秒").arg(formatted);
                                }
                                function getIntervalText(val) {
                                    var count = Math.round(Number(val));
                                    return qsTr("%1毫秒").arg(val);
                                }
                                function getIncludeText(val) {
                                    return parseInt(val) === 0 ? qsTr("包含自己") : qsTr("不包含自己");
                                }
                                function getAllyFilterText(val) {
                                    return parseInt(val) === 0 ? qsTr("原始") : parseInt(val) === 1 ? qsTr("地图") : qsTr("全局");
                                }

                                MouseArea {
                                    id: popupMouseArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    propagateComposedEvents: true
                                }

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: 10
                                    spacing: 0

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.leftMargin: 5
                                        Layout.rightMargin: 5
                                        Layout.bottomMargin: 8
                                        spacing: 5

                                        Text {
                                            text: qsTr("设置预览")
                                            color: ThemeManager.textMutedColor
                                            font.family: ThemeManager.fontFamilyMain
                                            font.pixelSize: ThemeManager.fontSizeBody
                                        }

                                        Item {
                                            Layout.fillWidth: true
                                        }

                                        Text {
                                            id: modifyText
                                            text: qsTr("修改")
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            color: setMouseArea.containsMouse ? ThemeManager.accentColor : ThemeManager.textMutedColor
                                            MouseArea {
                                                id: setMouseArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: if (mainWindow)
                                                    mainWindow.switchToSettingsTab(1)
                                            }
                                        }

                                        Text {
                                            id: resetSettingsText
                                            text: qsTr("重置")
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            color: SettingsManager.isDefaultDisplay ? ThemeManager.textDisabledColor : (resetMouseArea.containsMouse ? ThemeManager.accentColor : ThemeManager.textMutedColor)
                                            MouseArea {
                                                id: resetMouseArea
                                                anchors.fill: parent
                                                hoverEnabled: !SettingsManager.isDefaultDisplay
                                                onClicked: if (!SettingsManager.isDefaultDisplay)
                                                    SettingsManager.resetDisplaySettingsToDefaults()
                                            }
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 1
                                        color: ThemeManager.borderColor
                                        opacity: 0.3
                                        Layout.bottomMargin: 5
                                    }

                                    Flickable {
                                        id: settingsFlickable
                                        Layout.fillWidth: true
                                        Layout.fillHeight: true
                                        clip: true
                                        contentHeight: contentColumn.implicitHeight
                                        boundsBehavior: Flickable.StopAtBounds

                                        ScrollBar.vertical: CustomScrollBarComponent {
                                            id: popupScrollBar
                                            policy: settingsFlickable.contentHeight > settingsFlickable.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                                            anchors.right: parent.right
                                            anchors.rightMargin: -5
                                        }

                                        ColumnLayout {
                                            id: contentColumn
                                            width: settingsFlickable.width - (popupScrollBar.visible ? 15 : 0)
                                            spacing: 5

                                            GridLayout {
                                                columns: 2
                                                rowSpacing: 4
                                                columnSpacing: 15
                                                Layout.fillWidth: true
                                                Layout.topMargin: 5

                                                ScrollingTextComponent {
                                                    text: qsTr("游戏路径:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    property bool pathInitialized: SettingsManager.gamePath.trim() !== ""
                                                    isInitialized: pathInitialized
                                                    text: {
                                                        if (!pathInitialized) {
                                                            return qsTr("未设置") + "                                                                                                                                                                                                                                                                                                  ";
                                                        }
                                                        return SettingsManager.gamePath;
                                                    }
                                                    color: (!pathInitialized) ? ThemeManager.errorColor : ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("屏幕信息:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: SettingsManager.resolutionWidth + " x " + SettingsManager.resolutionHeight + " (" + SettingsManager.refreshRate + "Hz)"
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("显示模式:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getDisplayModeText(SettingsManager.displayMode)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("渲染模式:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getRenderModeText(SettingsManager.renderMode)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("模型细节:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.modelDetail)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("动画质量:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.animQuality)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("纹理质量:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.texQuality)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("粒子效果:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.particles)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("光线效果:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.lights)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("单位阴影:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getBinaryText(SettingsManager.unitShadows)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("闭塞剔除:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getBinaryText(SettingsManager.occlusion)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("魔法效果:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getQualityText(SettingsManager.spellFilter)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("开启频率限制:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getEnableText(SettingsManager.enablePingLimit)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("信号频率限制:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getFrequencyText(SettingsManager.maxPingFrequency)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("信号间隔限制:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getIntervalText(SettingsManager.minPingInterval)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("信号范围限制:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getIncludeText(SettingsManager.limitSelfPing)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("显示小地图地形:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getBinaryText(SettingsManager.terrainFilter)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("联盟颜色模式:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getAllyFilterText(SettingsManager.allyFilter)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("显示小地图野怪:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getBinaryText(SettingsManager.creepFilter)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }

                                                ScrollingTextComponent {
                                                    text: qsTr("队形移动开关:")
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    color: ThemeManager.textMutedColor
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                                ScrollingTextComponent {
                                                    text: gameSettingsPopup.getBinaryText(SettingsManager.formations)
                                                    color: ThemeManager.accentSecondaryColor
                                                    Layout.fillWidth: true
                                                    Layout.preferredWidth: 1
                                                    font.pixelSize: ThemeManager.fontSizeBody
                                                }
                                            }

                                            Item {
                                                Layout.preferredHeight: 20
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }

                            // 右侧按钮布局
                            Row {
                                anchors.fill: parent
                                spacing: 20

                                Rectangle {
                                    id: settingsPreviewBtn
                                    width: 50
                                    height: 50
                                    radius: 6
                                    color: settingsPreviewMouse.containsMouse || gameSettingsPopup.panelActive ? ThemeManager.backgroundHoverColor : ThemeManager.secondaryColor
                                    border.color: gameSettingsPopup.panelActive ? ThemeManager.accentColor : ThemeManager.borderColor
                                    border.width: 1

                                    Text {
                                        anchors.centerIn: parent
                                        text: "⚙"
                                        font.pixelSize: 22
                                        color: gameSettingsPopup.panelActive ? ThemeManager.accentColor : ThemeManager.textMutedColor
                                    }

                                    MouseArea {
                                        id: settingsPreviewMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: gameSettingsPopup.panelActive = !gameSettingsPopup.panelActive

                                        ToolTip.visible: containsMouse
                                        ToolTip.text: qsTr("设置预览")
                                        ToolTip.delay: 300
                                    }
                                }

                                RippleButtonComponent {
                                    id: joinRoomBtn
                                    width: 180
                                    height: 50
                                    text: qsTr("加入房间")
                                    needDelayEnableClick: true
                                    onClicked: joinRoomAction()
                                    btnColor: ThemeManager.secondaryColor
                                    textColor: ThemeManager.accentSecondaryColor
                                    borderColor: ThemeManager.accentSecondaryColor
                                    enabled: !RoomManager.isJoining && !RoomManager.isCreating && !roomComponent.isChatInCooldown
                                }

                                RippleButtonComponent {
                                    id: createGameBtn
                                    width: 180
                                    height: 50
                                    text: qsTr("创建游戏")
                                    enabled: !RoomManager.isJoining && !RoomManager.isCreating && !roomComponent.isChatInCooldown
                                    needDelayEnableClick: true
                                    btnColor: ThemeManager.secondaryColor
                                    borderColor: ThemeManager.accentColor
                                    textColor: ThemeManager.accentColor
                                    onClicked: {
                                        if (RoomManager.isCreating) {
                                            console.log("⚠ [UI] 正在创建中，忽略重复点击");
                                            return;
                                        }
                                        // 1. 基础环境检查
                                        if (!RoomManager.checkGamePathValid())
                                            return;
                                        console.log("🛠 [UI] 准备创建新游戏，正在初始化弹窗状态...");

                                        // 2. 清空之前的状态
                                        RoomManager.sendName = "";               // 清空显示房间名
                                        RoomManager.sendPassword = "";           // 清空房间密码
                                        RoomManager.roomName = "";               // 清空房间名输入框
                                        roomComponent.createPasswordEnabled = false;
                                        roomComponent.createPasswordDraft = "";
                                        roomComponent.refreshRoomTitle();

                                        // 3. 重置条件限制数值
                                        roomComponent.resetRoomSettingsToDefault();

                                        // 4. 清理残留的错误动画和提示
                                        AnimationManager.stopRoomNameError();

                                        // 5. 激活创建视图
                                        RoomManager.isCreating = true;

                                        console.log("│   └─ ✅ 状态已重置，创建弹窗已弹出");
                                    }
                                }
                            }
                        }
                    }

                    // 4. 动画组
                    ParallelAnimation {
                        id: showAnim
                        NumberAnimation {
                            target: historyRecordBox
                            property: "height"
                            to: historyRecordBox.targetHeight
                            duration: 250
                            easing.type: Easing.OutCubic
                        }
                        NumberAnimation {
                            target: historyRecordBox
                            property: "opacity"
                            to: 1
                            duration: 150
                        }
                        NumberAnimation {
                            target: historyRecordBox
                            property: "anchors.bottomMargin"
                            from: 0
                            to: 10
                            duration: 250
                            easing.type: Easing.OutBack
                        }
                    }

                    ParallelAnimation {
                        id: hideAnim
                        NumberAnimation {
                            target: historyRecordBox
                            property: "height"
                            to: 0
                            duration: 200
                            easing.type: Easing.InCubic
                        }
                        NumberAnimation {
                            target: historyRecordBox
                            property: "opacity"
                            to: 0
                            duration: 150
                        }
                        NumberAnimation {
                            target: historyRecordBox
                            property: "anchors.bottomMargin"
                            to: 0
                            duration: 200
                        }
                    }
                }
            }

            // B. 游戏大厅 (Lobby)
            Item {
                id: lobbyView
                anchors.fill: parent
                visible: opacity > 0
                opacity: !roomComponent.browseRoomList && !roomComponent.anyModalOpen && (RoomManager.isInRoom || RoomManager.isLaunching || RoomManager.isReplacingSlot) && !RoomManager.isInGame ? 1 : 0
                scale: !roomComponent.browseRoomList && !roomComponent.anyModalOpen && (RoomManager.isInRoom || RoomManager.isLaunching || RoomManager.isReplacingSlot) && !RoomManager.isInGame ? 1 : 1.05
                onVisibleChanged: {
                    if (visible) {
                        Qt.callLater(function () {
                            if (lobbyScrollingBackBtn.enabled) {
                                lobbyScrollingBackBtn.forceActiveFocus();
                                debugFocus();
                            }
                        });
                        console.log("🎮 进入游戏大厅，焦点已锁定至 lobbyView");
                    } else {
                        globalSlotActionPopup.close();
                    }
                }

                onOpacityChanged: {
                    if (opacity < 0.1) {
                        globalSlotActionPopup.close();
                    }
                }

                property bool myReadyStatus: false

                Behavior on opacity {
                    NumberAnimation {
                        duration: 200
                    }
                }
                Behavior on scale {
                    NumberAnimation {
                        duration: 200
                        easing.type: Easing.OutCubic
                    }
                }

                // 1. 顶部状态栏
                Item {
                    id: lobbyHeader
                    anchors {
                        top: parent.top
                        left: parent.left
                        right: parent.right
                    }
                    height: 80

                    // --- 左侧：返回按钮 ---
                    Rectangle {
                        id: backBtn
                        width: 120
                        height: 40
                        anchors {
                            left: parent.left
                            top: parent.top
                            margins: 20
                        }
                        radius: 6
                        color: lobbyScrollingBackBtn.hovered ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                        border.color: ThemeManager.accentColor
                        border.width: 1

                        ScrollingButtonComponent {
                            id: lobbyScrollingBackBtn
                            anchors.fill: parent
                            buttonText: qsTr("返回大厅")
                            textColor: ThemeManager.accentColor
                            baseColor: "transparent"
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeBody
                            onClicked: {
                                console.log("🖱 [UI] 点击了返回大厅按钮");
                                roomComponent.exitRoomAction(NetworkManager.Flag_QmlLeave);
                            }
                        }

                        Shortcut {
                            sequence: "Escape"
                            context: Qt.WindowShortcut
                            enabled: SettingsManager.currentMainTabIndex == 1 && !roomComponent.anyModalOpen && !roomComponent.anySideOpen && !RoomManager.isLaunching && !RoomManager.isInGame && RoomManager.isInRoom

                            onActivated: {
                                debugFocus();
                                if (SettingsManager.currentMainTabIndex != 1)
                                    return;
                                console.log("Esc 触发: 从房间返回大厅");
                                var flag = (RoomManager.isOnHost && roomComponent.currentTotalHumans <= 1) ? NetworkManager.Flag_QmlUnhostKeyEsc : NetworkManager.Flag_QmlLeaveKeyEsc;
                                exitRoomAction(flag);
                            }
                        }
                    }

                    // --- 中间：标题和信息 ---
                    Column {
                        anchors.centerIn: parent
                        spacing: 4
                        ScrollingLabelComponent {
                            width: 600
                            text: roomComponent.roomTitle
                            font {
                                family: ThemeManager.fontFamilyMain
                                pixelSize: ThemeManager.fontSizeH2
                                bold: true
                            }
                            color: ThemeManager.textColor
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                        // ScrollingLabelComponent {
                        //     width: 600
                        //     text: qsTr("服务器: ") + (RoomManager.selectedServer || qsTr("未知"))
                        //     font {
                        //         family: ThemeManager.fontFamilyMain
                        //         pixelSize: ThemeManager.fontSizeSmall
                        //         bold: true
                        //     }
                        //     color: ThemeManager.accentSecondaryColor
                        //     anchors.horizontalCenter: parent.horizontalCenter
                        // }
                        ScrollingLabelComponent {
                            width: 600
                            text: qsTr("服务器: ") + (RoomManager.selectedServer || qsTr("未知")) + "  |  " + qsTr("地图: ") + RoomManager.selectedMap + "  |  " + qsTr("模式: ") + "-" + RoomManager.effectiveMode + "  |  " + qsTr("房间名称: ") + RoomManager.roomName
                            font {
                                family: ThemeManager.fontFamilyMain
                                pixelSize: ThemeManager.fontSizeBody
                            }
                            color: ThemeManager.textMutedColor
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                    }

                    // --- 右上：设置按钮 ---
                    Rectangle {
                        id: settingsBtn
                        width: 40
                        height: 40
                        anchors {
                            right: parent.right
                            top: parent.top
                            margins: 20
                        }
                        radius: 6
                        opacity: settingsBtnMouse.enabled ? 1.0 : 0.4
                        color: {
                            if (!settingsBtnMouse.enabled)
                                return ThemeManager.backgroundDisabledColor;
                            return settingsBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor;
                        }
                        border.color: ThemeManager.accentSecondaryColor
                        border.width: 1

                        Behavior on opacity {
                            NumberAnimation {
                                duration: 200
                            }
                        }
                        Behavior on color {
                            ColorAnimation {
                                duration: 150
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "⚙"
                            font.pixelSize: ThemeManager.fontSizeH2
                            opacity: settingsBtnMouse.enabled ? 1.0 : 0.5
                        }

                        MouseArea {
                            id: settingsBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: !RoomManager.isLaunching && !RoomManager.isInGame
                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                            onClicked: {
                                if (RoomManager.isOnHost) {
                                    roomComponent.takeSettingsSnapshot();
                                }
                                RoomManager.isEditingSettings = true;
                            }
                        }

                        SequentialAnimation {
                            id: pulseAnimation
                            running: settingsBtnMouse.enabled && !settingsBtnMouse.containsMouse
                            loops: Animation.Infinite
                            alwaysRunToEnd: false

                            NumberAnimation {
                                target: settingsBtn
                                property: "opacity"
                                from: 0.7
                                to: 1.0
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }
                            NumberAnimation {
                                target: settingsBtn
                                property: "opacity"
                                from: 1.0
                                to: 0.7
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }

                            onStopped: {
                                settingsBtn.opacity = settingsBtnMouse.enabled ? 1.0 : 0.4;
                            }
                        }
                    }
                }

                // 3. 对战区域
                Item {
                    anchors {
                        top: lobbyHeader.bottom
                        left: parent.left
                        right: parent.right
                        bottom: refereeArea.top
                    }

                    // VS 核心
                    Rectangle {
                        anchors.centerIn: parent
                        width: 80
                        color: ThemeManager.cardBackgroundColor
                        border.color: ThemeManager.glassBorderHighlight
                        border.width: 1
                        Text {
                            text: "VS"
                            anchors.centerIn: parent
                            font {
                                pixelSize: ThemeManager.fontSizeHuge
                                italic: true
                                bold: true
                            }
                            color: ThemeManager.textColor
                            opacity: 0.6
                        }
                        SequentialAnimation on opacity {
                            loops: Animation.Infinite
                            NumberAnimation {
                                from: 0.6
                                to: 1.0
                                duration: 1000
                                easing.type: Easing.InOutQuad
                            }
                            NumberAnimation {
                                from: 1.0
                                to: 0.6
                                duration: 1000
                                easing.type: Easing.InOutQuad
                            }
                        }
                    }

                    // --- 近卫军团 (左) ---
                    Column {
                        anchors {
                            right: parent.horizontalCenter
                            rightMargin: 70
                            verticalCenter: parent.verticalCenter
                        }
                        spacing: 8

                        Text {
                            text: qsTr("近卫军团")
                            color: ThemeManager.accentSecondaryColor
                            font {
                                pixelSize: ThemeManager.fontSizeH3
                                family: ThemeManager.fontFamilyMain
                                bold: true
                            }
                            anchors.right: parent.right
                            bottomPadding: 5
                        }

                        Repeater {
                            model: sentinelModel
                            PlayerSlot {
                                isRightSide: false
                                sideColor: ThemeManager.accentSecondaryColor
                                slotIndex: model.slotIndex
                                isEmpty: model.isEmpty
                                isClosed: model.isClosed
                                isComputer: model.isComputer
                                isHost: model.isHost
                                isReady: model.isReady
                                countdown: model.countdown
                                playerName: model.name
                                score: model.score
                                rankName: model.rankName
                                kda: model.kda
                                winRate: model.winRate
                                escapeRate: model.escapeRate
                                ping: model.ping
                            }
                        }
                    }

                    // --- 天灾军团 (右) ---
                    Column {
                        anchors {
                            left: parent.horizontalCenter
                            leftMargin: 70
                            verticalCenter: parent.verticalCenter
                        }
                        spacing: 8

                        Text {
                            text: qsTr("天灾军团")
                            color: ThemeManager.accentColor
                            font {
                                pixelSize: ThemeManager.fontSizeH3
                                family: ThemeManager.fontFamilyMain
                                bold: true
                            }
                            anchors.left: parent.left
                            bottomPadding: 5
                        }

                        Repeater {
                            model: scourgeModel
                            PlayerSlot {
                                isRightSide: true
                                sideColor: ThemeManager.accentSecondaryColor
                                slotIndex: model.slotIndex
                                isEmpty: model.isEmpty
                                isClosed: model.isClosed
                                isComputer: model.isComputer
                                isHost: model.isHost
                                isReady: model.isReady
                                countdown: model.countdown
                                playerName: model.name
                                score: model.score
                                rankName: model.rankName
                                kda: model.kda
                                winRate: model.winRate
                                escapeRate: model.escapeRate
                                ping: model.ping
                            }
                        }
                    }
                }

                // 4. 裁判与操作区
                Item {
                    id: refereeArea
                    anchors {
                        bottom: parent.bottom
                        left: parent.left
                        right: parent.right
                    }
                    height: roomComponent.isGlobalRefereeMode ? 160 : 110

                    // 裁判席位
                    Row {
                        anchors {
                            top: parent.top
                            horizontalCenter: parent.horizontalCenter
                            topMargin: 10
                        }
                        spacing: 20
                        visible: roomComponent.isGlobalRefereeMode

                        Repeater {
                            model: 2
                            Rectangle {
                                width: 240
                                height: 40
                                color: ThemeManager.cardBackgroundColor
                                border.color: ThemeManager.glassBorderHighlight
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.margins: 8
                                    layoutDirection: index === 1 ? Qt.RightToLeft : Qt.LeftToRight
                                    spacing: 8

                                    Text {
                                        text: "👁"
                                        font.pixelSize: 14
                                        Layout.alignment: Qt.AlignVCenter
                                    }

                                    Text {
                                        text: globalSafeMode ? "" : qsTr("等待裁判加入")
                                        color: ThemeManager.textMutedColor
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody
                                        Layout.fillWidth: true
                                        elide: globalSafeMode ? Text.ElideNone : Text.ElideRight
                                        horizontalAlignment: index === 1 ? Text.AlignRight : Text.AlignLeft
                                        verticalAlignment: Text.AlignVCenter
                                        clip: true
                                    }
                                }
                            }
                        }
                    }

                    // 5. 底部操作按钮
                    Item {
                        id: bottomActionArea
                        width: 250
                        height: 70

                        visible: (RoomManager.isInRoom || RoomManager.isLaunching || RoomManager.isReplacingSlot) && !RoomManager.isCreating

                        anchors {
                            bottom: parent.bottom
                            bottomMargin: 20
                            horizontalCenter: parent.horizontalCenter
                        }

                        // --- 1. 提示文字 ---
                        Text {
                            id: statusHintLabel
                            anchors {
                                top: parent.top
                                topMargin: 2
                                horizontalCenter: parent.horizontalCenter
                            }
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeSmall

                            text: {
                                // 1. 优先展示启动失败提示
                                if (RoomManager.isLaunchFailed) {
                                    return qsTr("如果启动失败，可以在此处点击重新启动");
                                }

                                if (RoomManager.isGameRunning || RoomManager.isLaunching || !RoomManager.hasMap)
                                    return "";

                                if (!roomComponent.canStartByCount) {
                                    let mode = RoomManager.selectedMode.toLowerCase();
                                    if (mode === "solo") {
                                        if (roomComponent.currentTotalHumans >= 2) {
                                            return qsTr("请对阵入座 (1v1)");
                                        }
                                        return qsTr("等待对手就位...");
                                    } else {
                                        return qsTr("人数不足（还差 %1 人）").arg(roomComponent.missingPlayerCount);
                                    }
                                }

                                if (!roomComponent.everyoneReady) {
                                    return qsTr("等待玩家准备...");
                                }

                                if (RoomManager.isOnHost) {
                                    return qsTr("全员就绪");
                                } else {
                                    return qsTr("等待房主开始...");
                                }
                            }

                            color: {
                                if (RoomManager.isLaunchFailed)
                                    return ThemeManager.errorColor;  // 失败时显示警示红色
                                if (text === qsTr("全员就绪") || text === qsTr("等待房主开始..."))
                                    return ThemeManager.successColor;
                                return ThemeManager.textMutedColor;
                            }

                            opacity: text !== "" ? 1.0 : 0.0

                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 200
                                }
                            }
                        }

                        // --- 2. 操作按钮 ---
                        BackGroundAnimation {
                            id: roomActionButton
                            width: 250
                            height: 40
                            anchors.bottom: parent.bottom

                            enabled: {
                                // 如果处于启动失败状态，允许玩家无条件点击重新启动
                                if (RoomManager.isLaunchFailed)
                                    return true;
                                if (RoomManager.isMapMissing)
                                    return false;
                                if (RoomManager.isVersionSwitching)
                                    return false;
                                if (RoomManager.isLaunching || RoomManager.isGameRunning)
                                    return false;
                                if (!RoomManager.isOnHost && startClickCooldownTimer.running)
                                    return false;
                                if (RoomManager.isOnHost) {
                                    return roomComponent.canStartByCount && roomComponent.everyoneReady;
                                }
                                return true;
                            }
                            opacity: (enabled || showRunningBreath) ? 1.0 : 0.7
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 200
                                }
                            }

                            readonly property bool showRunningBreath: RoomManager.isGameRunning && !RoomManager.isReplacingSlot && !RoomManager.isInGame

                            function updateRoomActionButtonText() {
                                if (!RoomManager.isInRoom && !RoomManager.isLaunching && !RoomManager.isReplacingSlot)
                                    return "";
                                if (RoomManager.isMapMissing)
                                    return qsTr("请先下载地图");
                                if (RoomManager.isVersionSwitching)
                                    return qsTr("版本转换中...");
                                // 优先展示重新启动状态
                                if (RoomManager.isLaunchFailed)
                                    return qsTr("重新启动");
                                if (RoomManager.isReplacingSlot)
                                    return qsTr("正在启动");
                                if (showRunningBreath || RoomManager.isGameRunning)
                                    return qsTr("正在运行");
                                if (RoomManager.isLaunching)
                                    return RoomManager.launchStatusText;
                                if (RoomManager.isOnHost)
                                    return qsTr("开始游戏");

                                return lobbyView.myReadyStatus ? qsTr("取消准备") : qsTr("准备");
                            }

                            // --- 1. 动态文本逻辑 ---
                            innerText: updateRoomActionButtonText()

                            // --- 2. 动态颜色逻辑 ---
                            textColor: {
                                if (RoomManager.isLaunchFailed)
                                    return ThemeManager.errorColor;
                                if (showRunningBreath)
                                    return ThemeManager.accentColor;
                                if (!enabled || RoomManager.isVersionSwitching)
                                    return ThemeManager.textDisabledColor;
                                return ThemeManager.accentColor;
                            }

                            backgroundColor: {
                                if (showRunningBreath)
                                    return ThemeManager.extraSecondaryColor;
                                if (RoomManager.isGameRunning || !enabled || RoomManager.isVersionSwitching)
                                    return ThemeManager.backgroundDisabledColor;
                                if (roomActionButtonMouse.containsMouse)
                                    return ThemeManager.hoverHighlightColor;
                                return ThemeManager.extraSecondaryColor;
                            }

                            borderColor: {
                                if (RoomManager.isLaunchFailed)
                                    return ThemeManager.errorColor;
                                if (showRunningBreath)
                                    return ThemeManager.accentColor;
                                if (!enabled || RoomManager.isVersionSwitching)
                                    return ThemeManager.borderDisabledColor;
                                if (roomActionButtonMouse.containsMouse)
                                    return Qt.lighter(textColor, 1.2);
                                return textColor;
                            }

                            // --- 3. 动画与进度控制 ---
                            animationType: {
                                if (showRunningBreath)
                                    return 6;
                                if ((RoomManager.isLaunching || RoomManager.isReplacingSlot || RoomManager.isVersionSwitching) && !RoomManager.isInGame)
                                    return 5;
                                return 0;
                            }
                            progress: RoomManager.launchProgress
                            Behavior on progress {
                                NumberAnimation {
                                    duration: 250
                                    easing.type: Easing.OutCubic
                                }
                            }
                            scale: roomActionButtonMouse.containsMouse ? 1.02 : 1.0

                            borderWidth: 2
                            hoverEnabled: !RoomManager.isLaunching && !RoomManager.isGameRunning && !RoomManager.isVersionSwitching

                            // --- 4. 点击反馈动画 ---
                            SequentialAnimation {
                                id: lobbyClickAnimation
                                PropertyAnimation {
                                    target: roomActionButton
                                    property: "scale"
                                    from: 1.02
                                    to: 0.98
                                    duration: 100
                                }
                                PropertyAnimation {
                                    target: roomActionButton
                                    property: "scale"
                                    from: 0.98
                                    to: 1.02
                                    duration: 100
                                }
                            }

                            Shortcut {
                                sequences: ["Return", "Enter"]
                                context: Qt.WindowShortcut
                                enabled: RoomManager.isInRoom && roomActionButton.enabled && !RoomManager.isCreating && !RoomManager.isEditingSettings && !RoomManager.isChatPopupVisible && !RoomManager.isLaunching && !RoomManager.isGameRunning && !RoomManager.isVersionSwitching && !quickChatInput.activeFocus

                                onActivated: {
                                    if (SettingsManager.currentMainTabIndex !== 1)
                                        return;
                                    roomComponent.handleReadyAction();
                                }
                            }

                            // --- 5. 事件处理 ---
                            MouseArea {
                                id: roomActionButtonMouse
                                anchors.fill: parent
                                enabled: roomActionButton.enabled
                                cursorShape: Qt.PointingHandCursor
                                hoverEnabled: true
                                onClicked: roomComponent.handleReadyAction()
                            }

                            // --- 6. 启动计时器 ---
                            Timer {
                                id: launchGameTimer
                                interval: 150
                                repeat: false
                                onTriggered: {
                                    RoomManager.isLaunching = true;
                                    RoomManager.launchProgress = 0.0;
                                    RoomManager.launchStatusText = qsTr("启动中...");
                                    roomComponent.forceHideSettingsView();
                                    var finalRoomName = RoomManager.roomName;
                                    if (finalRoomName === "") {
                                        console.log("❌ [UI] 启动失败：未能获取到有效的房间名");
                                        RoomManager.isLaunching = false;
                                        return;
                                    }
                                    NetworkManager.sendStartWar3(finalRoomName);
                                    console.log("🚀 已向服务端提交启动申请，房间名:", finalRoomName);
                                }
                            }
                        }
                    }

                    // --- 左下: 计分面板按钮 ---
                    Rectangle {
                        id: roomScorePopupBtn
                        width: 40
                        height: 40
                        anchors {
                            left: parent.left
                            bottom: parent.bottom
                            margins: 20
                        }
                        radius: 6
                        visible: true
                        color: roomScorePopupBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                        border.color: ThemeManager.accentSecondaryColor
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "📊"
                            font.pixelSize: ThemeManager.fontSizeH2
                        }

                        MouseArea {
                            id: roomScorePopupBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: RoomManager.isScorePopupVisible = !RoomManager.isScorePopupVisible
                        }

                        SequentialAnimation on opacity {
                            loops: Animation.Infinite
                            NumberAnimation {
                                from: 0.7
                                to: 1.0
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }
                            NumberAnimation {
                                from: 1.0
                                to: 0.7
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }
                        }
                    }

                    // --- 左下：系统消息展示条 ---
                    Rectangle {
                        id: quickSystemMsgWrapper
                        width: 320
                        height: 40
                        radius: 6
                        anchors {
                            left: roomScorePopupBtn.right
                            leftMargin: 10
                            bottom: parent.bottom
                            bottomMargin: 20
                        }
                        z: 15

                        color: quickSystemMsgWrapper.activeFocus ? ThemeManager.secondaryColor : ThemeManager.extraSecondaryColor
                        border.color: (quickSystemMsgWrapper.activeFocus || quickSystemMsgWrapper.isMouseInside) ? ThemeManager.accentSecondaryColor : ThemeManager.borderColor
                        border.width: 1

                        Behavior on border.color {
                            ColorAnimation {
                                duration: 150
                            }
                        }
                        Behavior on color {
                            ColorAnimation {
                                duration: 150
                            }
                        }

                        property bool isMouseInside: false
                        readonly property bool shouldShowHistory: isMouseInside || quickSystemMsgWrapper.activeFocus

                        onShouldShowHistoryChanged: {
                            if (shouldShowHistory) {
                                systemHideDelayTimer.stop();
                                quickSystemHistoryBox.show();
                            } else {
                                systemHideDelayTimer.restart();
                            }
                        }

                        Timer {
                            id: systemHideDelayTimer
                            interval: 350
                            repeat: false
                            onTriggered: {
                                if (!quickSystemMsgWrapper.shouldShowHistory) {
                                    quickSystemHistoryBox.hide();
                                }
                            }
                        }

                        Timer {
                            id: systemStateCheckTimer
                            interval: 80
                            running: quickSystemMsgWrapper.visible
                            repeat: true
                            onTriggered: {
                                var pos = quickSystemMsgWrapper.mapToGlobal(0, 0);
                                var recordH = quickSystemHistoryBox.height > 0 ? (quickSystemHistoryBox.height + 8) : 0;
                                var startY = pos.y - recordH;
                                var totalH = quickSystemMsgWrapper.height + recordH;

                                var outsideHover = GlobalConfig.isHoveredOutside(pos.x, startY, quickSystemMsgWrapper.width, totalH, true);
                                quickSystemMsgWrapper.isMouseInside = !outsideHover;

                                // 点击系统消息框和历史记录外部时，释放焦点转交给返回按钮并隐藏
                                if (mainWindow.active && GlobalConfig.isClickedOutside(pos.x, startY, quickSystemMsgWrapper.width, totalH, true)) {
                                    if (quickSystemMsgWrapper.activeFocus) {
                                        lobbyScrollingBackBtn.forceActiveFocus();
                                    }
                                    systemHideDelayTimer.stop();
                                    quickSystemHistoryBox.hide();
                                }
                            }
                        }

                        Rectangle {
                            id: quickSystemHistoryBox
                            width: parent.width
                            height: 0
                            opacity: 0
                            anchors {
                                bottom: parent.top
                                bottomMargin: 8
                                left: parent.left
                            }
                            radius: 8
                            clip: true
                            color: ThemeManager.secondaryColor
                            border.color: ThemeManager.borderColor
                            border.width: 1
                            z: 20

                            function show() {
                                quickSystemHistoryAnim.stop();
                                height = 120;
                                opacity = 1.0;
                            }

                            function hide() {
                                quickSystemHistoryAnim.stop();
                                height = 0;
                                opacity = 0.0;
                            }

                            ParallelAnimation {
                                id: quickSystemHistoryAnim
                            }

                            Behavior on height {
                                NumberAnimation {
                                    duration: 200
                                    easing.type: Easing.OutCubic
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 150
                                }
                            }

                            MouseArea {
                                id: systemHistoryMouseArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: quickSystemMsgWrapper.forceActiveFocus()
                            }

                            // 1. 顶部固定标题栏
                            Item {
                                id: quickSystemHistoryHeader
                                anchors {
                                    top: parent.top
                                    left: parent.left
                                    right: parent.right
                                    margins: 8
                                }
                                height: 20

                                Text {
                                    anchors {
                                        left: parent.left
                                        leftMargin: 4
                                        verticalCenter: parent.verticalCenter
                                    }
                                    text: qsTr("消息记录")
                                    color: ThemeManager.textMutedColor
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                    font.bold: true
                                }

                                Text {
                                    id: clearBtnText
                                    anchors {
                                        right: parent.right
                                        rightMargin: 4
                                        verticalCenter: parent.verticalCenter
                                    }
                                    text: qsTr("清除")
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                    visible: true
                                    enabled: systemMsgModel.count > 0
                                    color: {
                                        if (!enabled)
                                            return ThemeManager.textDisabledColor;
                                        if (clearSystemMouseArea.containsMouse)
                                            return ThemeManager.accentColor;
                                        return ThemeManager.textColor;
                                    }

                                    opacity: enabled ? 1.0 : 0.7

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 150
                                        }
                                    }
                                    Behavior on color {
                                        ColorAnimation {
                                            duration: 150
                                        }
                                    }

                                    MouseArea {
                                        id: clearSystemMouseArea
                                        anchors.fill: parent
                                        hoverEnabled: clearBtnText.enabled
                                        cursorShape: clearBtnText.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                                        onClicked: {
                                            if (clearBtnText.enabled) {
                                                systemMsgModel.clear();
                                                roomComponent.latestSystemMessage = qsTr("暂无记录");
                                                quickSystemMsgWrapper.forceActiveFocus();
                                            }
                                        }
                                    }
                                }
                            }

                            // 2. 标题分割线
                            Rectangle {
                                id: quickSystemHistoryDivider
                                anchors {
                                    top: quickSystemHistoryHeader.bottom
                                    topMargin: 4
                                    left: parent.left
                                    right: parent.right
                                    leftMargin: 8
                                    rightMargin: 8
                                }
                                height: 1
                                color: ThemeManager.borderColor
                                opacity: 0.2
                            }

                            // 3. 系统消息列表区 / 暂无记录
                            Item {
                                anchors {
                                    top: quickSystemHistoryDivider.bottom
                                    bottom: parent.bottom
                                    left: parent.left
                                    right: parent.right
                                    margins: 8
                                    topMargin: 4
                                }

                                Text {
                                    anchors.centerIn: parent
                                    text: qsTr("暂无记录")
                                    visible: systemMsgModel.count === 0
                                    color: ThemeManager.textDisabledColor
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                }

                                ListView {
                                    id: quickSystemHistoryList
                                    anchors.fill: parent
                                    model: systemMsgModel
                                    clip: true
                                    spacing: 3
                                    visible: count > 0

                                    onCountChanged: Qt.callLater(positionViewAtEnd)

                                    delegate: Rectangle {
                                        width: quickSystemHistoryList.width
                                        height: 22
                                        radius: 4
                                        color: itemHoverMouse.containsMouse ? ThemeManager.backgroundHoverColor : "transparent"

                                        MouseArea {
                                            id: itemHoverMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: quickSystemMsgWrapper.forceActiveFocus()
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 4
                                            anchors.rightMargin: 4
                                            spacing: 6

                                            Text {
                                                text: model.time || ""
                                                color: ThemeManager.textDisabledColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeTiny
                                            }

                                            Text {
                                                text: model.content || ""
                                                color: ThemeManager.warningColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeSmall
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // --- 常驻单行展示区域 ---
                        MouseArea {
                            id: quickSystemMouseArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            // 点击消息条获取焦点，锁定展开
                            onClicked: quickSystemMsgWrapper.forceActiveFocus()
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            // 1. 左侧小图标
                            Text {
                                text: "📢"
                                font.pixelSize: 14
                                Layout.alignment: Qt.AlignVCenter
                            }

                            // 2. 最新消息文本
                            ScrollingLabelComponent {
                                Layout.fillWidth: true
                                Layout.alignment: Qt.AlignVCenter
                                text: roomComponent.latestSystemMessage === "" ? qsTr("暂无记录") : roomComponent.latestSystemMessage
                                color: ThemeManager.textMutedColor
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeSmall
                                horizontalAlignment: Text.AlignLeft
                            }

                            // 3. 右侧历史记录指示小图标
                            Text {
                                text: "📜"
                                font.pixelSize: 12
                                opacity: (quickSystemMsgWrapper.activeFocus || quickSystemMsgWrapper.isMouseInside) ? 1.0 : 0.4
                                Layout.alignment: Qt.AlignVCenter
                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: 150
                                    }
                                }
                            }
                        }
                    }

                    // --- 右下：简易输入框 ---
                    Rectangle {
                        id: quickChatWrapper
                        width: 320
                        height: 40
                        radius: 6
                        anchors {
                            right: roomChatBtn.left
                            rightMargin: 10
                            bottom: parent.bottom
                            bottomMargin: 20
                        }
                        z: 15

                        // 联动显隐：打开大聊天模态框时隐藏
                        visible: !RoomManager.isChatPopupVisible
                        opacity: visible ? 1.0 : 0.0
                        Behavior on opacity {
                            NumberAnimation {
                                duration: 200
                            }
                        }

                        color: quickChatInput.activeFocus ? ThemeManager.secondaryColor : ThemeManager.extraSecondaryColor
                        border.color: quickChatInput.activeFocus ? ThemeManager.accentSecondaryColor : ThemeManager.borderColor
                        border.width: 1

                        // --- 物理层 Hover 状态与延时关闭控制 ---
                        property bool isMouseInside: false
                        readonly property bool shouldShowHistory: isMouseInside || quickChatInput.activeFocus

                        onShouldShowHistoryChanged: {
                            if (shouldShowHistory) {
                                quickHideDelayTimer.stop();
                                quickHistoryBox.show();
                            } else {
                                quickHideDelayTimer.restart();
                            }
                        }

                        Timer {
                            id: quickHideDelayTimer
                            interval: 350
                            repeat: false
                            onTriggered: {
                                if (!quickChatWrapper.shouldShowHistory) {
                                    quickHistoryBox.hide();
                                }
                            }
                        }

                        Timer {
                            id: stateCheckTimer
                            interval: 80
                            running: quickChatWrapper.visible
                            repeat: true
                            onTriggered: {
                                var pos = quickChatWrapper.mapToGlobal(0, 0);
                                var recordH = quickHistoryBox.height > 0 ? (quickHistoryBox.height + 8) : 0;
                                var startY = pos.y - recordH;
                                var totalH = quickChatWrapper.height + recordH;

                                var outsideHover = GlobalConfig.isHoveredOutside(pos.x, startY, quickChatWrapper.width, totalH, true);
                                quickChatWrapper.isMouseInside = !outsideHover;

                                // 点击输入框和历史记录外部时，直接将焦点转交给返回大厅按钮
                                if (mainWindow.active && GlobalConfig.isClickedOutside(pos.x, startY, quickChatWrapper.width, totalH, true)) {
                                    if (quickChatInput.activeFocus) {
                                        lobbyScrollingBackBtn.forceActiveFocus();
                                    }
                                    quickHideDelayTimer.stop();
                                    quickHistoryBox.hide();
                                }
                            }
                        }

                        // --- 上方悬停弹出的历史消息框 ---
                        Rectangle {
                            id: quickHistoryBox
                            width: parent.width
                            height: 0
                            opacity: 0
                            anchors {
                                bottom: parent.top
                                bottomMargin: 8
                                right: parent.right
                            }
                            radius: 8
                            clip: true
                            color: ThemeManager.secondaryColor
                            border.color: ThemeManager.borderColor
                            border.width: 1
                            z: 20

                            function show() {
                                quickHistoryAnim.stop();
                                height = 120;
                                opacity = 1.0;
                            }

                            function hide() {
                                quickHistoryAnim.stop();
                                height = 0;
                                opacity = 0.0;
                            }

                            ParallelAnimation {
                                id: quickHistoryAnim
                            }

                            Behavior on height {
                                NumberAnimation {
                                    duration: 200
                                    easing.type: Easing.OutCubic
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 150
                                }
                            }

                            // 1. 顶部固定标题栏
                            Item {
                                id: quickHistoryHeader
                                anchors {
                                    top: parent.top
                                    left: parent.left
                                    right: parent.right
                                    margins: 8
                                }
                                height: 20

                                Text {
                                    anchors {
                                        left: parent.left
                                        leftMargin: 4
                                        verticalCenter: parent.verticalCenter
                                    }
                                    text: qsTr("消息记录")
                                    color: ThemeManager.textMutedColor
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                }

                                Text {
                                    id: clearChatBtnText
                                    anchors {
                                        right: parent.right
                                        rightMargin: 4
                                        verticalCenter: parent.verticalCenter
                                    }
                                    text: qsTr("清除")
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                    visible: true
                                    enabled: quickHistoryList.count > 0
                                    color: {
                                        if (!enabled)
                                            return ThemeManager.textDisabledColor;
                                        if (clearMouseArea.containsMouse)
                                            return ThemeManager.accentColor;
                                        return ThemeManager.textColor;
                                    }

                                    opacity: enabled ? 1.0 : 0.7

                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 150
                                        }
                                    }
                                    Behavior on color {
                                        ColorAnimation {
                                            duration: 150
                                        }
                                    }

                                    MouseArea {
                                        id: clearMouseArea
                                        anchors.fill: parent
                                        hoverEnabled: clearChatBtnText.enabled
                                        cursorShape: clearChatBtnText.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor

                                        onClicked: {
                                            if (clearChatBtnText.enabled) {
                                                ChatManager.clearHistory();
                                            }
                                        }
                                    }
                                }
                            }

                            // 2. 标题分割线
                            Rectangle {
                                id: quickHistoryDivider
                                anchors {
                                    top: quickHistoryHeader.bottom
                                    topMargin: 4
                                    left: parent.left
                                    right: parent.right
                                    leftMargin: 8
                                    rightMargin: 8
                                }
                                height: 1
                                color: ThemeManager.borderColor
                                opacity: 0.2
                            }

                            // 3. 消息列表区 / 暂无记录
                            Item {
                                anchors {
                                    top: quickHistoryDivider.bottom
                                    bottom: parent.bottom
                                    left: parent.left
                                    right: parent.right
                                    margins: 8
                                    topMargin: 4
                                }

                                Text {
                                    anchors.centerIn: parent
                                    text: qsTr("暂无记录")
                                    visible: quickHistoryList.count === 0
                                    color: ThemeManager.textDisabledColor
                                    font.pixelSize: ThemeManager.fontSizeSmall
                                }

                                ListView {
                                    id: quickHistoryList
                                    anchors.fill: parent
                                    model: ChatManager
                                    clip: true
                                    spacing: 3
                                    visible: count > 0

                                    onCountChanged: Qt.callLater(positionViewAtEnd)

                                    delegate: Rectangle {
                                        width: quickHistoryList.width
                                        height: 22
                                        radius: 4
                                        color: quickItemMouse.containsMouse ? ThemeManager.backgroundHoverColor : "transparent"

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: 4
                                            anchors.rightMargin: 4
                                            spacing: 6

                                            Text {
                                                text: model.time.split(" ")[1] || ""
                                                color: ThemeManager.textDisabledColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeSmall
                                            }

                                            Text {
                                                text: model.displayText || model.content || ""
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeSmall
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }

                                        MouseArea {
                                            id: quickItemMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: {
                                                quickChatInput.text = model.content;
                                                quickChatInput.forceActiveFocus();
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // --- 简易输入框区域 ---
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 6
                            spacing: 4

                            TextField {
                                id: quickChatInput
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                placeholderText: qsTr("输入消息...")
                                color: ThemeManager.textColor
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeSmall
                                background: Item {}
                                selectByMouse: true

                                onActiveFocusChanged: {
                                    if (!activeFocus && !quickChatWrapper.isMouseInside) {
                                        quickHideDelayTimer.stop();
                                        quickHistoryBox.hide();
                                    }
                                }

                                onAccepted: {
                                    var txt = text.trim();
                                    if (txt === "")
                                        return;
                                    roomComponent.dispatchOutgoingChat(txt, "Manual Input From Quick Chat Box");
                                    text = "";
                                }
                            }

                            // 回车发送提示图标
                            Text {
                                text: "↵"
                                color: quickChatInput.text.trim().length > 0 ? ThemeManager.accentSecondaryColor : ThemeManager.textDisabledColor
                                font.pixelSize: 14
                                Layout.alignment: Qt.AlignVCenter
                                opacity: 0.8
                            }
                        }
                    }

                    // --- 右下: 聊天按钮 ---
                    Rectangle {
                        id: roomChatBtn
                        width: 40
                        height: 40
                        anchors {
                            right: parent.right
                            bottom: parent.bottom
                            margins: 20
                        }
                        radius: 6
                        visible: true
                        color: roomChatBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                        border.color: ThemeManager.accentSecondaryColor
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: "💬"
                            font.pixelSize: ThemeManager.fontSizeH2
                        }

                        MouseArea {
                            id: roomChatBtnMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: RoomManager.isChatPopupVisible = !RoomManager.isChatPopupVisible
                        }

                        SequentialAnimation on opacity {
                            loops: Animation.Infinite
                            NumberAnimation {
                                from: 0.7
                                to: 1.0
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }
                            NumberAnimation {
                                from: 1.0
                                to: 0.7
                                duration: 1500
                                easing.type: Easing.InOutQuad
                            }
                        }
                    }
                }

                MouseArea {
                    anchors.fill: parent
                    z: -1
                    onClicked: {
                        if (quickChatInput.activeFocus || quickSystemMsgWrapper.activeFocus) {
                            lobbyScrollingBackBtn.forceActiveFocus();
                        }
                    }
                }

                Popup {
                    id: globalSlotActionPopup
                    // 挂到 contentContainer：对局时 lobbyView 隐藏，菜单仍可显示
                    parent: contentContainer
                    width: 180
                    padding: 0
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                    // 记录当前右键选中的目标槽位上下文数据
                    property int targetSlotIndex: -1
                    property string targetPlayerName: ""
                    property bool targetIsEmpty: true
                    property bool targetIsClosed: false
                    property bool targetIsComputer: false
                    property bool targetIsHost: false
                    property bool targetInGame: false
                    property var targetStats: ({})

                    enter: Transition {
                        NumberAnimation {
                            property: "opacity"
                            from: 0.0
                            to: 1.0
                            duration: 150
                        }
                        NumberAnimation {
                            property: "scale"
                            from: 0.9
                            to: 1.0
                            duration: 150
                            easing.type: Easing.OutBack
                        }
                    }
                    exit: Transition {
                        NumberAnimation {
                            property: "opacity"
                            from: 1.0
                            to: 0.0
                            duration: 150
                        }
                        NumberAnimation {
                            property: "scale"
                            from: 1.0
                            to: 0.9
                            duration: 150
                        }
                    }

                    background: Rectangle {
                        color: ThemeManager.secondaryColor
                        border.color: ThemeManager.borderColor
                        radius: 8
                        layer.enabled: true
                        layer.effect: DropShadow {
                            transparentBorder: true
                            radius: 12.0
                            samples: 17
                            color: ThemeManager.shadowColor
                            verticalOffset: 3
                        }
                    }

                    contentItem: Column {
                        width: parent.width
                        topPadding: 6
                        bottomPadding: 6

                        // --- [分组 1] 房主对他人管理（仅大厅；对局中隐藏踢位类操作）---
                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && !globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && !globalSlotActionPopup.targetIsComputer && RoomManager.isOnHost && !globalSlotActionPopup.targetIsHost
                            icon: "👢"
                            label: qsTr("踢出玩家")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/kick " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Kick Player");
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && !globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && !globalSlotActionPopup.targetIsComputer && RoomManager.isOnHost && !globalSlotActionPopup.targetIsHost
                            icon: "🚫"
                            label: qsTr("禁止加入")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/ban " + globalSlotActionPopup.targetPlayerName, GlobalConfig.userName, "Slot Menu Context Ban Player");
                            }
                        }

                        // --- [分组 2] 房主对空位管理（仅大厅）---
                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && RoomManager.isOnHost
                            icon: "👥"
                            label: qsTr("邀请在线好友")
                            onClicked: {
                                globalSlotActionPopup.close();
                                onlinePlayerComponent.openForInvite(globalSlotActionPopup.targetSlotIndex, "room", []);
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && RoomManager.isOnHost
                            icon: "🔒"
                            label: qsTr("关闭槽位")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/close " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Close Slot");
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && (globalSlotActionPopup.targetIsClosed || globalSlotActionPopup.targetIsEmpty) && RoomManager.isOnHost
                            icon: "🔓"
                            label: qsTr("打开槽位")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/open " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Open Slot");
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && RoomManager.isOnHost
                            icon: "📌"
                            label: qsTr("保留位置")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/hold " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Hold Slot");
                            }
                        }

                        // --- [分组 2b] 添加电脑（仅测试模式；空位 / 关闭位 / 已有电脑改难度）2026-11-25 ---
                        Repeater {
                            model: [
                                { "level": "easy",   "icon": "🤖", "add": qsTr("添加电脑（简单）"), "change": qsTr("电脑改为简单") },
                                { "level": "normal", "icon": "🤖", "add": qsTr("添加电脑（中等）"), "change": qsTr("电脑改为中等") },
                                { "level": "insane", "icon": "🤖", "add": qsTr("添加电脑（疯狂）"), "change": qsTr("电脑改为疯狂") }
                            ]
                            delegate: CustomMenuComponent {
                                visible: AiControlManager.testMode && !globalSlotActionPopup.targetInGame && RoomManager.isOnHost
                                         && (globalSlotActionPopup.targetIsEmpty || globalSlotActionPopup.targetIsClosed || globalSlotActionPopup.targetIsComputer)
                                icon: modelData.icon
                                label: globalSlotActionPopup.targetIsComputer ? modelData.change : modelData.add
                                onClicked: {
                                    globalSlotActionPopup.close();
                                    NetworkManager.handleChatCommand("/comp " + (globalSlotActionPopup.targetSlotIndex + 1) + " " + modelData.level, GlobalConfig.userName, "Slot Menu Context Add Computer");
                                }
                            }
                        }

                        CustomMenuComponent {
                            visible: AiControlManager.testMode && !globalSlotActionPopup.targetInGame && globalSlotActionPopup.targetIsComputer && RoomManager.isOnHost
                            icon: "🗑"
                            label: qsTr("移除电脑")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/open " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Remove Computer");
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetInGame && globalSlotActionPopup.targetIsComputer && RoomManager.isOnHost
                            icon: "🔒"
                            label: qsTr("关闭槽位")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/close " + (globalSlotActionPopup.targetSlotIndex + 1), GlobalConfig.userName, "Slot Menu Context Close Computer Slot");
                            }
                        }

                        // --- 分割线 ---
                        Rectangle {
                            visible: !globalSlotActionPopup.targetInGame && !globalSlotActionPopup.targetIsEmpty && RoomManager.isOnHost
                            width: parent.width - 20
                            height: 1
                            x: 10
                            color: ThemeManager.borderColor
                            opacity: 0.3
                            anchors.topMargin: 2
                            anchors.bottomMargin: 2
                        }

                        // --- [分组 3] 玩家资料查询 ---
                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && !globalSlotActionPopup.targetIsComputer && globalSlotActionPopup.targetPlayerName !== GlobalConfig.userName
                            icon: "➕"
                            label: qsTr("添加好友")
                            onClicked: {
                                globalSlotActionPopup.close();
                                NetworkManager.handleChatCommand("/f add " + globalSlotActionPopup.targetPlayerName, GlobalConfig.userName, "Slot Menu Add Friend");
                                MessagePopupComponent.show(qsTr("已向玩家 [%1] 发送好友请求").arg(globalSlotActionPopup.targetPlayerName), MessageType.Success, true);
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && !globalSlotActionPopup.targetIsComputer
                            icon: "📊"
                            label: qsTr("查看战绩")
                            onClicked: {
                                globalSlotActionPopup.close();
                                RoomManager.viewPlayerStats(globalSlotActionPopup.targetPlayerName);
                            }
                        }

                        CustomMenuComponent {
                            visible: !globalSlotActionPopup.targetIsEmpty && !globalSlotActionPopup.targetIsClosed && !globalSlotActionPopup.targetIsComputer
                            icon: "👤"
                            label: qsTr("查看信息")
                            onClicked: {
                                globalSlotActionPopup.close();
                                var s = globalSlotActionPopup.targetStats || {};
                                userProfileView.userData = {
                                    "name": globalSlotActionPopup.targetPlayerName,
                                    "email": "---",
                                    "status": 2,
                                    "online": true,
                                    "score": s.score || "",
                                    "rankName": s.rankName || "",
                                    "kda": s.kda || "",
                                    "winRate": s.winRate || "",
                                    "escapeRate": s.escapeRate || ""
                                };
                                userProfileView.open();
                            }
                        }
                    }
                }
            }

            // --- C. 游戏实时对局视图 (Game View) ---
            Item {
                id: gameView
                anchors.fill: parent
                visible: opacity > 0
                opacity: {
                    var trig = GameManager.refreshDataTrigger;
                    var pickDoneTrig = GameManager.heroPickCompletedTrigger;
                    if (roomComponent.browseRoomList || roomComponent.anyModalOpen)
                        return 0;
                    if (!RoomManager.isInGame)
                        return 0;
                    if (GameManager.isHeroWaiting)
                        return 0;
                    if (GameManager.isHeroPicking)
                        return 0;
                    // 倒计时刚结束、选人尚未开始时 isInGame 会先变 true，
                    // 此时绝不能抢先露出「游戏进行中」视图。
                    if (!GameManager.isHeroPickCompleted && GameManager.getGameTimeFormatted() === "00:00")
                        return 0;
                    return 1;
                }
                scale: opacity > 0 ? 1 : 1.05
                onVisibleChanged: {
                    if (visible) {
                        Qt.callLater(function () {
                            if (gameScrollingBackBtn.enabled) {
                                gameScrollingBackBtn.forceActiveFocus();
                                debugFocus();
                            }
                        });
                        console.log("🎮 进入正式对局，焦点已锁定至 gameView");
                    } else if (typeof globalSlotActionPopup !== "undefined" && globalSlotActionPopup.targetInGame) {
                        globalSlotActionPopup.close();
                    }
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 300
                    }
                }
                Behavior on scale {
                    NumberAnimation {
                        duration: 300
                        easing.type: Easing.OutCubic
                    }
                }

                // --- 退出游戏按钮 ---
                Rectangle {
                    id: gameBackBtn
                    width: 120
                    height: 40
                    anchors {
                        left: parent.left
                        top: parent.top
                        margins: 20
                    }
                    radius: 6
                    color: gameScrollingBackBtn.hovered ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                    border.color: ThemeManager.accentColor
                    border.width: 1
                    z: 10

                    ScrollingButtonComponent {
                        id: gameScrollingBackBtn
                        anchors.fill: parent
                        buttonText: qsTr("退出游戏")
                        textColor: ThemeManager.errorColor
                        baseColor: "transparent"
                        font.family: ThemeManager.fontFamilyMain
                        font.pixelSize: ThemeManager.fontSizeBody
                        onClicked: exitGameAction()
                    }

                    Shortcut {
                        sequence: "Escape"
                        context: Qt.WindowShortcut
                        enabled: SettingsManager.currentMainTabIndex == 1 && !roomComponent.anyModalOpen && !roomComponent.anySideOpen && !RoomManager.isInRoom && RoomManager.isInGame

                        onActivated: {
                            debugFocus();
                            exitGameAction();
                        }
                    }
                }

                // --- 顶部状态标题 ---
                Item {
                    id: gameHeader
                    width: parent.width
                    height: 100
                    anchors.top: parent.top

                    Column {
                        anchors.centerIn: parent
                        spacing: 4

                        // 第一行：状态文本
                        Text {
                            text: {
                                var trig = GameManager.refreshDataTrigger;
                                if (!RoomManager.isInGame)
                                    return qsTr("不在游戏中");
                                var picking = GameManager.isHeroPicking;
                                return picking ? qsTr("英雄选择中") : qsTr("游戏进行中");
                            }
                            color: ThemeManager.accentColor
                            font {
                                family: ThemeManager.fontFamilyMain
                                pixelSize: ThemeManager.fontSizeH2
                                bold: true
                            }
                            anchors.horizontalCenter: parent.horizontalCenter
                        }

                        // 第二行：游戏时间
                        Text {
                            text: {
                                var trig = GameManager.refreshDataTrigger;
                                if (!RoomManager.isInGame)
                                    return "00:00";
                                var picking = GameManager.isHeroPicking;
                                if (picking) {
                                    return GameManager.getPickHeroRemaining1();
                                } else {
                                    return GameManager.getGameTimeFormatted();
                                }
                            }
                            color: "#FFFFFF"
                            font {
                                family: "Consolas"
                                pixelSize: ThemeManager.fontSizeH3
                                bold: true
                            }
                            anchors.horizontalCenter: parent.horizontalCenter
                        }

                        // 第三行：房间名称
                        Text {
                            text: RoomManager.roomName
                            color: ThemeManager.textMutedColor
                            font.pixelSize: ThemeManager.fontSizeBody
                            anchors.horizontalCenter: parent.horizontalCenter
                        }
                    }
                }

                // --- 主体对阵布局 ---
                RowLayout {
                    anchors {
                        top: gameHeader.bottom
                        bottom: parent.bottom
                        left: parent.left
                        right: parent.right
                        margins: 25
                        bottomMargin: 100
                    }
                    spacing: 30

                    // 近卫军团
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8

                        Text {
                            text: qsTr("近卫军团")
                            color: ThemeManager.accentSecondaryColor
                            font {
                                pixelSize: 16
                                bold: true
                            }
                        }

                        Repeater {
                            model: sentinelModel
                            delegate: GamePlayerLiveSlot {
                                teamSide: 0
                                playerSlotIndex: model.slotIndex
                                playerName: model.name
                                isEmptySlot: model.isEmpty
                                isSlotClosed: model.isClosed
                                isComputer: model.isComputer
                                isHost: model.isHost
                                score: model.score
                                rankName: model.rankName
                                kda: model.kda
                                winRate: model.winRate
                                escapeRate: model.escapeRate
                            }
                        }
                        Item {
                            Layout.fillHeight: true
                        }
                    }

                    // VS 分隔
                    Text {
                        text: "VS"
                        font {
                            pixelSize: 32
                            italic: true
                            bold: true
                        }
                        color: ThemeManager.borderMutedColor
                        opacity: 0.2
                    }

                    // 天灾军团
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 8

                        Text {
                            text: qsTr("天灾军团")
                            color: ThemeManager.accentColor
                            font {
                                pixelSize: 16
                                bold: true
                            }
                            Layout.alignment: Qt.AlignRight
                        }

                        Repeater {
                            model: scourgeModel
                            delegate: GamePlayerLiveSlot {
                                teamSide: 1
                                playerSlotIndex: model.slotIndex
                                playerName: model.name
                                isEmptySlot: model.isEmpty
                                isSlotClosed: model.isClosed
                                isComputer: model.isComputer
                                isHost: model.isHost
                                score: model.score
                                rankName: model.rankName
                                kda: model.kda
                                winRate: model.winRate
                                escapeRate: model.escapeRate
                            }
                        }
                        Item {
                            Layout.fillHeight: true
                        }
                    }
                }

                // 计分板按钮
                Rectangle {
                    id: gameScorePopupBtn
                    width: 40
                    height: 40
                    anchors {
                        left: parent.left
                        bottom: parent.bottom
                        margins: 20
                    }
                    radius: 6
                    color: gameScorePopupBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                    border.color: ThemeManager.accentSecondaryColor
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "📊"
                        font.pixelSize: ThemeManager.fontSizeH2
                    }

                    MouseArea {
                        id: gameScorePopupBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: RoomManager.isScorePopupVisible = !RoomManager.isScorePopupVisible
                    }

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: 0.7
                            to: 1.0
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                        NumberAnimation {
                            from: 1.0
                            to: 0.7
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                    }
                }

                // 聊天按钮
                Rectangle {
                    id: gameChatBtn
                    width: 40
                    height: 40
                    anchors {
                        right: parent.right
                        bottom: parent.bottom
                        margins: 20
                    }
                    radius: 6
                    color: gameChatBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                    border.color: ThemeManager.accentSecondaryColor
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "💬"
                        font.pixelSize: ThemeManager.fontSizeH2
                    }

                    MouseArea {
                        id: gameChatBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: RoomManager.isChatPopupVisible = !RoomManager.isChatPopupVisible
                    }

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: 0.7
                            to: 1.0
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                        NumberAnimation {
                            from: 1.0
                            to: 0.7
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                    }
                }
            }

            // --- D. 英雄选择视图 (Hero Pick View) ---
            Item {
                id: heroPickView
                anchors.fill: parent
                visible: opacity > 0
                property bool visibilityLossLogged: false

                function logVisibilityLoss(source) {
                    if (visibilityLossLogged)
                        return;
                    visibilityLossLogged = true;

                    var actuallyInGame = RoomManager.isInGame || GameManager.isHeroPicking || GameManager.isHeroWaiting;
                    var isRdMode = RoomManager.effectiveMode.toUpperCase().indexOf("RD") !== -1;
                    var rdSlotsPersist = !GameManager.isHeroPicking && isRdMode && GameManager.hasConfirmedHeroPicks && GameManager.getGameTimeFormatted() === "00:00";
                    var reason = !actuallyInGame ? "not-in-game" : (GameManager.isHeroWaiting ? "waiting-state" : (rdSlotsPersist ? "rd-confirmed-before-game" : (!GameManager.isHeroPicking ? "not-picking" : "opacity-binding")));
                    var sourceLabel = source === "opacity-zero" ? "槽位透明度归零" : (source === "visible-false" ? "槽位可见性关闭" : source);
                    var reasonLabel = reason === "not-in-game" ? "当前未处于游戏或选人状态" : (reason === "waiting-state" ? "正在等待选人" : (reason === "rd-confirmed-before-game" ? "RD已确认选人且游戏时间为零" : (reason === "not-picking" ? "当前不在选人阶段" : "透明度绑定条件触发隐藏")));
                    roomComponent.recordHeroPickVisibilityLog("选人槽位隐藏", ["触发来源：" + sourceLabel, "隐藏原因：" + reasonLabel, "槽位透明度：" + opacity, "槽位可见：" + visible, "房间页面可见：" + roomComponent.visible, "主界面标签页：" + SettingsManager.currentMainTabIndex, "当前模式：" + RoomManager.selectedMode, "游戏中：" + RoomManager.isInGame, "选人阶段：" + GameManager.isHeroPicking, "等待选人：" + GameManager.isHeroWaiting, "选人已完成：" + GameManager.isHeroPickCompleted, "已有确认英雄：" + GameManager.hasConfirmedHeroPicks, "RD槽位保持显示：" + rdSlotsPersist, "游戏时间：" + GameManager.getGameTimeFormatted(), "选人倒计时：" + GameManager.getPickHeroRemaining1(), "记录时间：" + Date.now()]);
                }

                onOpacityChanged: {
                    if (opacity <= 0.001) {
                        logVisibilityLoss("opacity-zero");
                    } else {
                        visibilityLossLogged = false;
                    }
                }

                onVisibleChanged: {
                    if (!visible) {
                        logVisibilityLoss("visible-false");
                    } else {
                        visibilityLossLogged = false;
                    }

                    if (visible) {
                        console.log("---------------- 🔍 [选人界面状态诊断] ----------------");
                        console.log("│ ├─ [房间状态] isInRoom: " + RoomManager.isInRoom);
                        console.log("│ ├─ [对局状态] isInGame: " + RoomManager.isInGame);
                        console.log("│ ├─ [当前模式] effectiveMode: " + RoomManager.effectiveMode + " (host=" + RoomManager.selectedMode + ", runtime=" + RoomManager.runtimeMode + ")");
                        console.log("│ ├─ [选人状态] isHeroPicking: " + GameManager.isHeroPicking);
                        console.log("│ ├─ [等待状态] isHeroWaiting: " + GameManager.isHeroWaiting);
                        console.log("│ ├─ [选人完成] isHeroPickCompleted: " + GameManager.isHeroPickCompleted);
                        console.log("│ ├─ [倒计剩余] pickHeroRemaining1: " + GameManager.getPickHeroRemaining1());
                        console.log("│ ├─ [近卫模型数量] sentinelModel.count: " + sentinelModel.count + " (期望: 5)");
                        console.log("│ └─ [天灾模型数量] scourgeModel.count: " + scourgeModel.count + " (期望: 5)");
                        console.log("-----------------------------------------------------");
                    }
                }
                opacity: {
                    var trig1 = GameManager.refreshDataTrigger;
                    var trig2 = GameManager.heroPickCompletedTrigger;

                    if (roomComponent.anyModalOpen)
                        return 0;

                    var actuallyInGame = RoomManager.isInGame || GameManager.isHeroPicking || GameManager.isHeroWaiting;

                    if (!actuallyInGame)
                        return 0;

                    if (GameManager.isHeroWaiting)
                        return 1.0;

                    // isInGame 已置位但选人倒计时尚未开始：继续挂着选人界面，避免闪到 gameView
                    if (RoomManager.isInGame && !GameManager.isHeroPicking && !GameManager.isHeroPickCompleted && GameManager.getGameTimeFormatted() === "00:00") {
                        if (RoomManager.effectiveMode.toUpperCase().indexOf("RD") !== -1 && GameManager.hasConfirmedHeroPicks)
                            return 0.7;
                        return 1.0;
                    }

                    if (!GameManager.isHeroPicking && RoomManager.effectiveMode.toUpperCase().indexOf("RD") !== -1 && GameManager.hasConfirmedHeroPicks && GameManager.getGameTimeFormatted() === "00:00") {
                        return 0.7;
                    }

                    if (heroPickView.isCmMode && heroPickView.isCmDraftComplete && GameManager.isHeroPicking)
                        return 0.7;

                    if (!GameManager.isHeroPicking)
                        return 0;

                    return GameManager.isHeroPickCompleted ? 0.7 : 1.0;
                }

                onEnabledChanged: {
                    if (!enabled)
                        console.log("🔒 [UI] 选人流程已锁定，等待其他玩家...");
                }
                scale: opacity > 0 ? 1 : 1.05

                property string lastLoggedSlot: ""
                property int selectedAttributeFilter: 0
                readonly property int localPickedHeroId: GameManager.previewHeroIndex
                property bool isCurrentHeroValid: false
                property int pendingHeroPickId: -1
                property int confirmedLocalHeroId: -1
                readonly property bool isLocalHeroPickLocked: {
                    var trig = GameManager.refreshDataTrigger;
                    var pickTrig = GameManager.heroPickChangedTrigger;
                    if (isCmMode)
                        return false;
                    if (isXlMode) {
                        var xlHero = GameManager.getXlLocalHeroIndex();
                        if (xlHero > 0 && GameManager.isHeroPicked(xlHero))
                            return true;
                    }
                    if (GameManager.isHeroPickCompleted || GameManager.localPlayerHasHero())
                        return true;
                    return confirmedLocalHeroId !== -1 && GameManager.isHeroPicked(confirmedLocalHeroId);
                }
                property bool sdDrawersExpanded: false
                readonly property int localPlayerWarcraftIndex: {
                    var localSlot = GameManager.localPlayerSlot;
                    if (localSlot >= 1 && localSlot <= 5) {
                        var sentinelPlayer = sentinelModel.get(localSlot - 1);
                        return sentinelPlayer ? sentinelPlayer.warcraftPlayerIndex : -1;
                    }
                    if (localSlot >= 7 && localSlot <= 11) {
                        var scourgePlayer = scourgeModel.get(localSlot - 7);
                        return scourgePlayer ? scourgePlayer.warcraftPlayerIndex : -1;
                    }

                    var myName = GlobalConfig.userName.trim().toLowerCase();
                    for (var i = 0; i < sentinelModel.count; ++i) {
                        var sentinel = sentinelModel.get(i);
                        if (sentinel && sentinel.name && sentinel.name.trim().toLowerCase() === myName)
                            return sentinel.warcraftPlayerIndex;
                    }
                    for (var j = 0; j < scourgeModel.count; ++j) {
                        var scourge = scourgeModel.get(j);
                        if (scourge && scourge.name && scourge.name.trim().toLowerCase() === myName)
                            return scourge.warcraftPlayerIndex;
                    }
                    return -1;
                }

                function isHeroInSdCandidatePool(heroIndex, localOnly) {
                    var trigger = GameManager.randomHeroStateTrigger;
                    if (heroIndex < 0)
                        return false;

                    for (var i = 0; i < sentinelModel.count; ++i) {
                        var sentinel = sentinelModel.get(i);
                        if (!sentinel || sentinel.warcraftPlayerIndex < 0 || (localOnly && sentinel.warcraftPlayerIndex !== localPlayerWarcraftIndex))
                            continue;
                        for (var candidate = 0; candidate < 3; ++candidate) {
                            if (GameManager.getSdRandomHeroIndex(sentinel.warcraftPlayerIndex, candidate) === heroIndex)
                                return true;
                        }
                    }
                    for (var j = 0; j < scourgeModel.count; ++j) {
                        var scourge = scourgeModel.get(j);
                        if (!scourge || scourge.warcraftPlayerIndex < 0 || (localOnly && scourge.warcraftPlayerIndex !== localPlayerWarcraftIndex))
                            continue;
                        for (var candidate2 = 0; candidate2 < 3; ++candidate2) {
                            if (GameManager.getSdRandomHeroIndex(scourge.warcraftPlayerIndex, candidate2) === heroIndex)
                                return true;
                        }
                    }
                    return false;
                }

                readonly property bool isCmMode: (RoomManager.effectiveMode || "").toUpperCase().indexOf("CM") !== -1
                readonly property bool isArMode: (RoomManager.effectiveMode || "").toUpperCase().indexOf("AR") !== -1
                readonly property bool isXlMode: (RoomManager.effectiveMode || "").toUpperCase().indexOf("XL") !== -1
                readonly property bool isNmMode: {
                    var m = (RoomManager.effectiveMode || "").trim().toUpperCase();
                    return m === "NM" || m.indexOf("NM") === 0;
                }

                onIsNmModeChanged: {
                    console.log("🎮 [NM模式排查] isNmMode变更: " + isNmMode + " | effectiveMode=" + RoomManager.effectiveMode + " (selected=" + RoomManager.selectedMode + ", runtime=" + RoomManager.runtimeMode + ") | 本地阵营=" + localPlayerTeam + ", slot=" + GameManager.localPlayerSlot + ", hasNmPool=" + GameManager.hasNmTeamHeroPool());
                }

                readonly property int localPlayerTeam: {
                    var slotTrig = GameManager.localPlayerSlot;
                    var refreshTrig = GameManager.refreshDataTrigger;

                    // 1. 最优先：直接从 QML 的近卫/天灾槽位模型按玩家名字匹配（天然免疫 0基/1基/裁判位6 的槽位号错位问题！）
                    var myName = GlobalConfig.userName.trim().toLowerCase();
                    if (myName.length > 0) {
                        for (var i = 0; i < sentinelModel.count; ++i) {
                            var sentinel = sentinelModel.get(i);
                            if (sentinel && sentinel.name && sentinel.name.trim().toLowerCase() === myName)
                                return 1; // 近卫
                        }
                        for (var j = 0; j < scourgeModel.count; ++j) {
                            var scourge = scourgeModel.get(j);
                            if (scourge && scourge.name && scourge.name.trim().toLowerCase() === myName)
                                return 2; // 天灾
                        }
                    }

                    // 2. 兜底：使用 C++ 判定的阵营
                    var team = GameManager.getLocalPlayerTeam();
                    if (team === 1 || team === 2)
                        return team;

                    return 0;
                }

                onLocalPlayerTeamChanged: {
                    console.log("🛡️ [NM阵营排查] 本地玩家阵营变更: " + localPlayerTeam + " (1=近卫, 2=天灾, 0=未知) | effectiveMode=" + RoomManager.effectiveMode + ", slot=" + GameManager.localPlayerSlot);
                }

                function isHeroAllowedForLocalTeam(heroIndex) {
                    var nmPoolTrig = GameManager.nmTeamHeroPoolTrigger;
                    var refreshTrig = GameManager.refreshDataTrigger;
                    var team = heroPickView.localPlayerTeam;
                    if (!heroPickView.isNmMode)
                        return true;
                    if (team !== 1 && team !== 2)
                        return false;
                    // 优先 DLL IPC 阵营池（与 RD 随机池一致）；无池时再按 getHeroTeam 兜底
                    if (GameManager.hasNmTeamHeroPoolForTeam(team))
                        return GameManager.isHeroInNmTeamPoolForTeam(heroIndex, team);
                    return GameManager.getHeroTeam(heroIndex) === team;
                }

                property var xlBanSelection: []
                readonly property int xlPhase: {
                    var trigger = GameManager.cmDraftUiTrigger;
                    return isXlMode ? GameManager.getXlPhase() : 0;
                }
                readonly property bool isXlCaptain: GameManager.localPlayerSlot === 1 || GameManager.localPlayerSlot === 7
                function toggleXlBan(heroIndex) {
                    if (xlPhase !== 1 || !isXlCaptain)
                        return;
                    var next = xlBanSelection.slice(0);
                    var pos = next.indexOf(heroIndex);
                    if (pos >= 0)
                        next.splice(pos, 1);
                    else if (next.length < 4)
                        next.push(heroIndex);
                    xlBanSelection = next;
                }
                function submitXlBans() {
                    var chosen = xlBanSelection.slice(0);
                    xlBanSelection = [];
                    for (var i = 0; i < chosen.length; ++i)
                        NetworkManager.sendHeroPickExecuted(chosen[i]);
                }
                readonly property bool isCmDraftComplete: {
                    var trigger = GameManager.cmDraftUiTrigger;
                    return GameManager.getCmPickHeroCount(1) >= GameManager.maxCmDraftSide && GameManager.getCmPickHeroCount(2) >= GameManager.maxCmDraftSide;
                }
                readonly property bool isCmLocalTeamTurn: {
                    var trigger = GameManager.cmDraftUiTrigger;
                    if (!isCmMode)
                        return true;

                    var localSlot = GameManager.localPlayerSlot;
                    if (localSlot <= 0) {
                        var myName = GlobalConfig.userName.trim().toLowerCase();
                        for (var i = 0; i < sentinelModel.count; ++i) {
                            var sentinelPlayer = sentinelModel.get(i);
                            if (sentinelPlayer && sentinelPlayer.name && sentinelPlayer.name.trim().toLowerCase() === myName) {
                                localSlot = i + 1;
                                break;
                            }
                        }
                        if (localSlot <= 0) {
                            for (var j = 0; j < scourgeModel.count; ++j) {
                                var scourgePlayer = scourgeModel.get(j);
                                if (scourgePlayer && scourgePlayer.name && scourgePlayer.name.trim().toLowerCase() === myName) {
                                    localSlot = j + 7;
                                    break;
                                }
                            }
                        }
                    }

                    var activeTeam = GameManager.getCmDraftTurnState();
                    return (localSlot >= 1 && localSlot <= 5 && activeTeam === 1) || (localSlot >= 7 && localSlot <= 11 && activeTeam === 2);
                }

                function executePick(heroIndex) {
                    if (isArMode)
                        return;
                    if (isXlMode) {
                        if (xlPhase !== 2 || isLocalHeroPickLocked || pendingHeroPickId !== -1)
                            return;
                        if (GameManager.isHeroPicked(heroIndex))
                            return;
                        pendingHeroPickId = heroIndex;
                        NetworkManager.sendHeroPickExecuted(heroIndex);
                        return;
                    }
                    if (!isCmMode && (isLocalHeroPickLocked || pendingHeroPickId !== -1))
                        return;
                    if (GameManager.isHeroPicked(heroIndex))
                        return;
                    if (isNmMode && !isHeroAllowedForLocalTeam(heroIndex)) {
                        var teamName = localPlayerTeam === 1 ? qsTr("近卫") : (localPlayerTeam === 2 ? qsTr("天灾") : qsTr("本方"));
                        MessagePopupComponent.show(qsTr("NM 模式只能选择%1英雄").arg(teamName), MessageType.Warning, true);
                        return;
                    }
                    console.log("🚀 >>> [executePick] 收到选人请求，heroIndex=" + heroIndex);

                    if (heroIndex === -1 || typeof heroIndex === "undefined") {
                        console.log("⚠ [Pick中断] heroIndex 无效 (" + heroIndex + ")，操作取消");
                        return;
                    }

                    var rawMode = RoomManager.effectiveMode || "";
                    var mode = rawMode.toUpperCase();
                    var isTurnBasedMode = (mode.indexOf("RD") !== -1 || mode.indexOf("XL") !== -1 || mode.indexOf("CM") !== -1);

                    console.log("🕹 [模式检测] effectiveMode=" + mode + ", isTurnBased=" + isTurnBasedMode);

                    if (isTurnBasedMode) {
                        var localSlot = GameManager.localPlayerSlot;

                        // 如果 C++ 返回 -1，直接从 QML 模型中找出本地玩家槽位
                        if (localSlot <= 0) {
                            var myName = GlobalConfig.userName.trim().toLowerCase();
                            // 检查近卫 (1~5)
                            for (var i = 0; i < sentinelModel.count; ++i) {
                                var sSlot = sentinelModel.get(i);
                                if (sSlot && sSlot.name && sSlot.name.trim().toLowerCase() === myName) {
                                    localSlot = i + 1;
                                    break;
                                }
                            }
                            // 检查天灾 (7~11，跳过裁判位 6)
                            if (localSlot <= 0) {
                                for (var j = 0; j < scourgeModel.count; ++j) {
                                    var scSlot = scourgeModel.get(j);
                                    if (scSlot && scSlot.name && scSlot.name.trim().toLowerCase() === myName) {
                                        localSlot = j + 7;
                                        break;
                                    }
                                }
                            }
                            console.log("🔍 [QML兜底纠偏] 本地槽位纠偏为: " + localSlot);
                        }

                        if (isCmMode) {
                            var isCmCaptain = localSlot === 1 || localSlot === 7;
                            if (!isCmCaptain) {
                                console.log("🚫 [CM选人拦截] 只有近卫/天灾首位玩家是队长，当前槽位: " + localSlot);
                                MessagePopupComponent.show(qsTr("只有队长可以选择英雄"), MessageType.Warning, true);
                                return;
                            }

                            var cmTurnState = GameManager.getCmDraftTurnState();
                            var isCmTurn = (localSlot === 1 && cmTurnState === 1) || (localSlot === 7 && cmTurnState === 2);
                            console.log("🎯 [CM队长校验] localSlot=" + localSlot + ", cmTurnState=" + cmTurnState + ", isCmTurn=" + isCmTurn + ", 目标HeroId=" + heroIndex);
                            if (!isCmTurn) {
                                var cmPhaseTrigger = GameManager.cmDraftUiTrigger;
                                var notTurnMessage = GameManager.getCmDraftPhase() === 1 ? qsTr("没有轮到你禁用") : qsTr("没有轮到你选择");
                                MessagePopupComponent.show(notTurnMessage, MessageType.Warning, true);
                                return;
                            }
                        } else {
                            var currentRound = GameManager.currentRound;
                            var firstTeam = GameManager.firstPickTeam;

                            console.log("🎯 [轮次参数] localSlot=" + localSlot + ", currentRound=" + currentRound + ", firstTeam=" + firstTeam + ", 目标HeroId=" + heroIndex);

                            var isTurn = GameManager.isPlayerTurn(localSlot, currentRound, firstTeam, 1);
                            console.log("🏁 [isPlayerTurn判定返回值] isTurn=" + isTurn);

                            if (!isTurn) {
                                console.log("🚫 [Pick拦截] 判定未轮到自己，弹出提示：没有轮到你选择 (localSlot=" + localSlot + ", round=" + currentRound + ")");
                                MessagePopupComponent.show(qsTr("没有轮到你选择"), MessageType.Warning, true);
                                return;
                            }
                        }
                    }

                    console.log("✅ [Pick放行] 校验通过，正在发送选人指令 heroIndex=" + heroIndex);
                    if (!isCmMode)
                        pendingHeroPickId = heroIndex;
                    NetworkManager.sendHeroPickExecuted(heroIndex);
                }

                Behavior on opacity {
                    NumberAnimation {
                        duration: 300
                    }
                }
                Behavior on scale {
                    NumberAnimation {
                        duration: 300
                        easing.type: Easing.OutCubic
                    }
                }

                Item {
                    id: cmDraftHeroesPanel
                    width: parent.width
                    height: 152
                    anchors.top: parent.top
                    anchors.topMargin: 3
                    visible: heroPickView.isCmMode && !heroPickView.isCmDraftComplete

                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        radius: ThemeManager.borderRadiusMd
                        color: ThemeManager.alpha(ThemeManager.cardBackgroundColor, 0.58)
                        border.width: 1
                        border.color: ThemeManager.alpha(ThemeManager.borderMutedColor, 0.7)
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 18
                        anchors.rightMargin: 18
                        anchors.topMargin: 3
                        anchors.bottomMargin: 3
                        spacing: 6

                        CmDraftTeamPanel {
                            teamIndex: 1
                            teamName: qsTr("近卫")
                            teamColor: ThemeManager.accentSecondaryColor
                        }

                        Column {
                            Layout.preferredWidth: 154
                            Layout.alignment: Qt.AlignVCenter
                            spacing: 3

                            Text {
                                width: parent.width
                                text: {
                                    var trigger = GameManager.cmDraftUiTrigger;
                                    var round = GameManager.getCmDraftRound();
                                    return round > 0 ? qsTr("第 %1 轮").arg(round) : qsTr("CM");
                                }
                                color: ThemeManager.textColor
                                font {
                                    family: ThemeManager.fontFamilyMain
                                    pixelSize: ThemeManager.fontSizeSmall
                                    bold: true
                                }
                                horizontalAlignment: Text.AlignHCenter
                            }

                            Rectangle {
                                width: parent.width - 12
                                height: 22
                                anchors.horizontalCenter: parent.horizontalCenter
                                radius: height / 2
                                color: {
                                    var trigger = GameManager.cmDraftUiTrigger;
                                    var phase = GameManager.getCmDraftPhase();
                                    if (phase === 1)
                                        return ThemeManager.alpha(ThemeManager.errorColor, 0.2);
                                    if (phase === 2)
                                        return ThemeManager.alpha(ThemeManager.accentColor, 0.2);
                                    return ThemeManager.alpha(ThemeManager.textMutedColor, 0.12);
                                }
                                border.width: 1
                                border.color: {
                                    var trigger = GameManager.cmDraftUiTrigger;
                                    var phase = GameManager.getCmDraftPhase();
                                    if (phase === 1)
                                        return ThemeManager.alpha(ThemeManager.errorColor, 0.65);
                                    if (phase === 2)
                                        return ThemeManager.alpha(ThemeManager.accentColor, 0.65);
                                    return ThemeManager.borderMutedColor;
                                }

                                Text {
                                    anchors.centerIn: parent
                                    text: {
                                        var trigger = GameManager.cmDraftUiTrigger;
                                        var phase = GameManager.getCmDraftPhase();
                                        if (phase === 1)
                                            return qsTr("禁用阶段");
                                        if (phase === 2)
                                            return qsTr("选择阶段");
                                        return qsTr("准备中");
                                    }
                                    color: ThemeManager.textColor
                                    font {
                                        family: ThemeManager.fontFamilyMain
                                        pixelSize: 9
                                        bold: true
                                    }
                                }
                            }

                            Rectangle {
                                width: parent.width - 12
                                height: 1
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: ThemeManager.borderMutedColor
                            }

                            Text {
                                id: cmDraftSingleTurnText
                                width: parent.width
                                property int remainingSeconds: {
                                    var trigger = GameManager.cmDraftUiTrigger;
                                    return GameManager.getCmDraftSingleTurnRemaining();
                                }
                                property bool warningBlinkOn: false
                                opacity: remainingSeconds > 0 && remainingSeconds < 5 && warningBlinkOn ? 0.35 : 1.0
                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: 180
                                    }
                                }
                                Timer {
                                    interval: 350
                                    repeat: true
                                    running: cmDraftSingleTurnText.remainingSeconds > 0 && cmDraftSingleTurnText.remainingSeconds < 5
                                    onTriggered: cmDraftSingleTurnText.warningBlinkOn = !cmDraftSingleTurnText.warningBlinkOn
                                }
                                text: {
                                    var remaining = remainingSeconds;
                                    var minutes = Math.floor(remaining / 60);
                                    var seconds = remaining % 60;
                                    return (minutes < 10 ? "0" + minutes : minutes) + " : " + (seconds < 10 ? "0" + seconds : seconds);
                                }
                                color: remainingSeconds < 5 ? ThemeManager.warningColor : ThemeManager.textColor
                                font {
                                    family: ThemeManager.fontFamilyTime
                                    pixelSize: ThemeManager.fontSizeBody
                                    bold: true
                                }
                                horizontalAlignment: Text.AlignHCenter
                            }

                            Row {
                                width: parent.width
                                spacing: 4

                                Text {
                                    id: cmSentinelExtraTimeText
                                    width: (parent.width - 9) / 2
                                    property int observedRemaining: {
                                        var trigger = GameManager.cmDraftUiTrigger;
                                        return GameManager.getCmDraftExtraTimeRemaining(1);
                                    }
                                    property int lastObservedRemaining: -1
                                    property bool isTicking: false
                                    property bool blinkDim: false
                                    opacity: blinkDim ? 0.35 : 1.0
                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 250
                                        }
                                    }
                                    onObservedRemainingChanged: {
                                        if (lastObservedRemaining >= 0 && observedRemaining !== lastObservedRemaining) {
                                            isTicking = true;
                                            cmSentinelExtraStopTimer.restart();
                                        }
                                        lastObservedRemaining = observedRemaining;
                                    }
                                    onIsTickingChanged: {
                                        if (!isTicking)
                                            blinkDim = false;
                                    }
                                    Timer {
                                        id: cmSentinelExtraStopTimer
                                        interval: 1500
                                        onTriggered: cmSentinelExtraTimeText.isTicking = false
                                    }
                                    Timer {
                                        interval: 400
                                        repeat: true
                                        running: cmSentinelExtraTimeText.isTicking
                                        onTriggered: cmSentinelExtraTimeText.blinkDim = !cmSentinelExtraTimeText.blinkDim
                                    }
                                    text: {
                                        var remaining = observedRemaining;
                                        var paddedRemaining = String(remaining);
                                        while (paddedRemaining.length < 3)
                                            paddedRemaining = " " + paddedRemaining;
                                        return qsTr("近卫额外 %1 秒").arg(paddedRemaining);
                                    }
                                    color: ThemeManager.accentSecondaryColor
                                    font {
                                        family: ThemeManager.fontFamilyTime
                                        pixelSize: 9
                                        bold: true
                                    }
                                    horizontalAlignment: Text.AlignHCenter
                                }

                                Rectangle {
                                    width: 1
                                    height: 12
                                    y: (parent.height - height) / 2
                                    color: ThemeManager.borderMutedColor
                                }

                                Text {
                                    id: cmScourgeExtraTimeText
                                    width: (parent.width - 9) / 2
                                    property int observedRemaining: {
                                        var trigger = GameManager.cmDraftUiTrigger;
                                        return GameManager.getCmDraftExtraTimeRemaining(2);
                                    }
                                    property int lastObservedRemaining: -1
                                    property bool isTicking: false
                                    property bool blinkDim: false
                                    opacity: blinkDim ? 0.35 : 1.0
                                    Behavior on opacity {
                                        NumberAnimation {
                                            duration: 250
                                        }
                                    }
                                    onObservedRemainingChanged: {
                                        if (lastObservedRemaining >= 0 && observedRemaining !== lastObservedRemaining) {
                                            isTicking = true;
                                            cmScourgeExtraStopTimer.restart();
                                        }
                                        lastObservedRemaining = observedRemaining;
                                    }
                                    onIsTickingChanged: {
                                        if (!isTicking)
                                            blinkDim = false;
                                    }
                                    Timer {
                                        id: cmScourgeExtraStopTimer
                                        interval: 1500
                                        onTriggered: cmScourgeExtraTimeText.isTicking = false
                                    }
                                    Timer {
                                        interval: 400
                                        repeat: true
                                        running: cmScourgeExtraTimeText.isTicking
                                        onTriggered: cmScourgeExtraTimeText.blinkDim = !cmScourgeExtraTimeText.blinkDim
                                    }
                                    text: {
                                        var remaining = observedRemaining;
                                        var paddedRemaining = String(remaining);
                                        while (paddedRemaining.length < 3)
                                            paddedRemaining = " " + paddedRemaining;
                                        return qsTr("天灾额外 %1 秒").arg(paddedRemaining);
                                    }
                                    color: ThemeManager.accentColor
                                    font {
                                        family: ThemeManager.fontFamilyTime
                                        pixelSize: 9
                                        bold: true
                                    }
                                    horizontalAlignment: Text.AlignHCenter
                                }
                            }
                        }

                        CmDraftTeamPanel {
                            teamIndex: 2
                            teamName: qsTr("天灾")
                            teamColor: ThemeManager.accentColor
                        }
                    }
                }

                // --- 1. 顶部：已选状态栏 ---
                Item {
                    id: pickedHeroesHeader
                    width: parent.width
                    height: 120 + (heroPickView.sdDrawersExpanded ? 132 : 0)
                    anchors.top: parent.top
                    anchors.topMargin: 3
                    visible: !heroPickView.isCmMode || heroPickView.isCmDraftComplete

                    Behavior on height {
                        NumberAnimation {
                            duration: 220
                            easing.type: Easing.OutCubic
                        }
                    }

                    readonly property bool isTurnMode: {
                        var m = RoomManager.effectiveMode.toUpperCase();
                        return m.indexOf("RD") !== -1 || m.indexOf("CM") !== -1 || m.indexOf("XL") !== -1;
                    }

                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 40

                        // --- 近卫军团槽位 (Slot 1-5) ---
                        Row {
                            spacing: 8
                            Repeater {
                                model: sentinelModel
                                delegate: GamePlayerPickSlot {
                                    slotIndex: model.slotIndex + 1
                                    warcraftPlayerIndex: model.warcraftPlayerIndex
                                    isSentinelTeam: true
                                    isEmptySlot: model.isEmpty
                                    isSlotClosed: model.isClosed
                                    playerName: model.name
                                    teamColor: ThemeManager.accentSecondaryColor
                                    isTurnActive: {
                                        var trig = GameManager.refreshDataTrigger;
                                        if (!RoomManager.isInGame)
                                            return false;
                                        if (!GameManager.isHeroPicking)
                                            return false;
                                        var round = GameManager.currentRound;
                                        var firstTeam = GameManager.firstPickTeam;
                                        if (round === -1 || firstTeam === -1)
                                            return false;
                                        return GameManager.isPlayerTurn(slotIndex, GameManager.currentRound, GameManager.firstPickTeam);
                                    }
                                }
                            }
                        }

                        // --- 中间核心计时器区域 ---
                        Column {
                            Layout.preferredWidth: 150
                            spacing: 0

                            Text {
                                id: mainTimerDisplay
                                text: {
                                    var trig = GameManager.refreshDataTrigger;
                                    var xlTrig = GameManager.cmDraftUiTrigger;
                                    if (!RoomManager.isInGame)
                                        return "00:00";
                                    if (heroPickView.isXlMode && !GameManager.isHeroWaiting) {
                                        var xlSeconds = heroPickView.xlPhase === 1 ? GameManager.getXlBanRemaining() : heroPickView.xlPhase === 2 ? GameManager.getXlPickRemaining() : 0;
                                        var xlMin = Math.floor(xlSeconds / 60);
                                        var xlSec = xlSeconds % 60;
                                        return (xlMin < 10 ? "0" : "") + xlMin + ":" + (xlSec < 10 ? "0" : "") + xlSec;
                                    }
                                    if (GameManager.isHeroWaiting) {
                                        return GameManager.getPickHeroRemaining0();
                                    }
                                    if (!GameManager.isHeroPicking)
                                        return "00:00";
                                    return pickedHeroesHeader.isTurnMode ? GameManager.getPickHeroRemaining2() : GameManager.getPickHeroRemaining1();
                                }
                                font {
                                    family: ThemeManager.fontFamilyTime
                                    pixelSize: 42
                                    bold: true
                                }
                                anchors.horizontalCenter: parent.horizontalCenter

                                // 1. 准确将 "01:05"、"00:04" 换算为总秒数（避免只截取秒数导致 1分03秒 误判成 3秒）
                                readonly property int totalSeconds: {
                                    if (!text || text.indexOf(":") === -1)
                                        return 0;
                                    var parts = text.split(":");
                                    var mins = parseInt(parts[0], 10) || 0;
                                    var secs = parseInt(parts[1], 10) || 0;
                                    return mins * 60 + secs;
                                }

                                // 2. 动态颜色绑定：平时为白色，最后 5 秒显示红色
                                color: {
                                    // 如果是等待准备阶段，可根据需要显示黄色或依然保持白色
                                    if (GameManager.isHeroWaiting) {
                                        return ThemeManager.warningColor;
                                    }

                                    // 倒数 1 ~ 5 秒：显示红色警告
                                    if (totalSeconds <= 5 && totalSeconds > 0) {
                                        return ThemeManager.errorColor;
                                    }

                                    // 5秒以上（默认状态）：纯白
                                    return ThemeManager.textColor;
                                }

                                // 颜色平滑过渡动画（0.2秒平滑变红）
                                Behavior on color {
                                    ColorAnimation {
                                        duration: 200
                                    }
                                }
                            }

                            Text {
                                visible: GameManager.isHeroWaiting || pickedHeroesHeader.isTurnMode
                                text: {
                                    var trig = GameManager.refreshDataTrigger;
                                    var xlTrig = GameManager.cmDraftUiTrigger;
                                    if (!RoomManager.isInGame)
                                        return "";
                                    if (GameManager.isHeroWaiting)
                                        return qsTr("选择等待中");
                                    if (heroPickView.isXlMode && heroPickView.xlPhase === 1)
                                        return qsTr("禁用中");
                                    if (heroPickView.isXlMode && heroPickView.xlPhase === 2)
                                        return qsTr("选择中");
                                    if (!GameManager.isHeroPicking)
                                        return "";
                                    return GameManager.getPickHeroRemaining1();
                                }
                                font.pixelSize: ThemeManager.fontSizeSmall
                                color: GameManager.isHeroWaiting ? ThemeManager.warningColor : ThemeManager.textDisabledColor
                                anchors.horizontalCenter: parent.horizontalCenter
                            }
                        }

                        // --- 天灾军团槽位 (Slot 7-11) ---
                        Row {
                            spacing: 8
                            Repeater {
                                model: scourgeModel
                                delegate: GamePlayerPickSlot {
                                    slotIndex: model.slotIndex + 2
                                    warcraftPlayerIndex: model.warcraftPlayerIndex
                                    isSentinelTeam: false
                                    isEmptySlot: model.isEmpty
                                    isSlotClosed: model.isClosed
                                    playerName: model.name
                                    teamColor: ThemeManager.accentColor
                                    isTurnActive: {
                                        var trig = GameManager.refreshDataTrigger;
                                        if (!RoomManager.isInGame)
                                            return false;
                                        if (!GameManager.isHeroPicking)
                                            return false;
                                        var round = GameManager.currentRound;
                                        var firstTeam = GameManager.firstPickTeam;
                                        if (round === -1 || firstTeam === -1)
                                            return false;
                                        return GameManager.isPlayerTurn(slotIndex, GameManager.currentRound, GameManager.firstPickTeam);
                                    }
                                }
                            }
                        }
                    }
                }

                // --- 2. 中间：属性筛选 Tab 栏 ---
                Row {
                    id: attributeTabRow
                    anchors.top: (heroPickView.isCmMode && !heroPickView.isCmDraftComplete ? cmDraftHeroesPanel.bottom : pickedHeroesHeader.bottom)
                    anchors.topMargin: 5
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 15
                    z: 10
                    AttributeTabButton {
                        label: qsTr("力量")
                        targetAttribute: 1
                        attrColor: "#ff4d4d"
                    }
                    AttributeTabButton {
                        label: qsTr("敏捷")
                        targetAttribute: 2
                        attrColor: "#2ecc71"
                    }
                    AttributeTabButton {
                        label: qsTr("智力")
                        targetAttribute: 3
                        attrColor: "#3498db"
                    }
                }

                // --- 3. 中间：英雄选择池 ---
                Rectangle {
                    id: heroPoolArea
                    anchors {
                        top: attributeTabRow.bottom
                        bottom: selectionFooter.top
                        left: parent.left
                        right: parent.right
                        leftMargin: 20
                        rightMargin: 20
                        topMargin: 5
                        bottomMargin: 5
                    }

                    property bool heroSelectionEnabled: {
                        var trig = GameManager.refreshDataTrigger;
                        if (!RoomManager.isInGame)
                            return false;
                        if (heroPickView.isArMode)
                            return false;
                        if (heroPickView.isXlMode) {
                            if (GameManager.isHeroWaiting)
                                return false;
                            if (heroPickView.xlPhase === 1)
                                return heroPickView.isXlCaptain;
                            if (heroPickView.xlPhase === 2)
                                return !heroPickView.isLocalHeroPickLocked && heroPickView.pendingHeroPickId === -1;
                            return false;
                        }
                        return !GameManager.isHeroWaiting && (heroPickView.isCmMode || (!heroPickView.isLocalHeroPickLocked && heroPickView.pendingHeroPickId === -1)) && (!heroPickView.isCmMode || heroPickView.isCmLocalTeamTurn);
                    }
                    Component.onCompleted: {
                        if (!RoomManager.isInGame)
                            return;
                        console.log("🔍 [UI-Init] 初始选人锁定状态: " + GameManager.isHeroPickCompleted);
                    }
                    opacity: (heroSelectionEnabled || heroPickView.isArMode || heroPickView.isXlMode || heroPickView.isLocalHeroPickLocked) ? 1.0 : 0.8
                    color: ThemeManager.alpha(ThemeManager.secondaryColor, 0.2)
                    border.color: ThemeManager.borderMutedColor
                    radius: ThemeManager.borderRadiusLg
                    border.width: 1
                    clip: false

                    // AP/CM/RD/NM/...：统一力敏智三列；NM/RD 通过池过滤只显示本方可选英雄
                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 20

                        HeroAttributeColumn {
                            attributeType: 1
                        }
                        HeroAttributeColumn {
                            attributeType: 2
                        }
                        HeroAttributeColumn {
                            attributeType: 3
                        }
                    }

                    Rectangle {
                        anchors.fill: parent
                        z: 100
                        visible: heroPickView.isCmMode && !heroPickView.isCmLocalTeamTurn
                        color: ThemeManager.alpha(ThemeManager.primaryColor, 0.5)
                        radius: ThemeManager.borderRadiusLg

                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                        }
                    }
                }

                // --- 4. 底部：确认选择区域 ---
                Item {
                    id: selectionFooter
                    width: parent.width
                    height: 40
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 20

                    RippleButtonComponent {
                        id: confirmHeroBtn
                        width: 180
                        height: 40
                        anchors.centerIn: parent
                        text: {
                            var trig = GameManager.refreshDataTrigger;
                            var cmPhaseTrigger = GameManager.cmDraftUiTrigger;
                            var cmPhase = heroPickView.isCmMode ? GameManager.getCmDraftPhase() : 0;
                            if (!RoomManager.isInGame)
                                return qsTr("不在游戏中");
                            if (heroPickView.isArMode)
                                return qsTr("全随机分配");
                            if (heroPickView.isXlMode && heroPickView.xlPhase === 1) {
                                return qsTr("确认禁用 (%1/4) %2s").arg(heroPickView.xlBanSelection.length).arg(GameManager.getXlBanRemaining());
                            }
                            if (heroPickView.isXlMode && heroPickView.xlPhase === 2 && !heroPickView.isLocalHeroPickLocked) {
                                return qsTr("确定选择 %1s").arg(GameManager.getXlPickRemaining());
                            }
                            if (!heroPickView.isCmMode && heroPickView.isLocalHeroPickLocked)
                                return qsTr("已选择");
                            if (!heroPickView.isCmMode && heroPickView.pendingHeroPickId !== -1)
                                return qsTr("正在确认选择...");
                            if (GameManager.isHeroWaiting) {
                                return qsTr("等待选择中 (%1)").arg(GameManager.getPickHeroRemaining0());
                            }
                            if (heroPickView.localPickedHeroId === -1) {
                                if (heroPickView.isCmMode && cmPhase === 1)
                                    return qsTr("请禁用英雄");
                                return qsTr("请选择英雄");
                            }
                            if (!heroPickView.isCurrentHeroValid)
                                return qsTr("资源加载中...");
                            if (heroPickView.isCmMode) {
                                if (cmPhase === 1)
                                    return qsTr("确认禁用");
                                if (cmPhase === 2)
                                    return qsTr("确认选择");
                            }
                            return qsTr("确定选择");
                        }
                        enabled: {
                            var trig = GameManager.refreshDataTrigger;
                            var xlTrigger = GameManager.cmDraftUiTrigger;
                            if (!RoomManager.isInGame || heroPickView.isArMode)
                                return false;
                            if (heroPickView.isXlMode) {
                                if (GameManager.isHeroWaiting)
                                    return false;
                                if (heroPickView.xlPhase === 1)
                                    return heroPickView.isXlCaptain && heroPickView.xlBanSelection.length > 0;
                                if (heroPickView.xlPhase === 2)
                                    return !heroPickView.isLocalHeroPickLocked && heroPickView.pendingHeroPickId === -1 && heroPickView.localPickedHeroId !== -1 && heroPickView.isCurrentHeroValid;
                                return false;
                            }
                            return !GameManager.isHeroWaiting && (heroPickView.isCmMode || (!heroPickView.isLocalHeroPickLocked && heroPickView.pendingHeroPickId === -1)) && (!heroPickView.isCmMode || heroPickView.isCmLocalTeamTurn) && heroPickView.localPickedHeroId !== -1 && heroPickView.isCurrentHeroValid && heroPickView.isHeroAllowedForLocalTeam(heroPickView.localPickedHeroId);
                        }
                        onClicked: {
                            if (heroPickView.isXlMode && heroPickView.xlPhase === 1)
                                heroPickView.submitXlBans();
                            else
                                heroPickView.executePick(heroPickView.localPickedHeroId);
                        }
                    }
                }

                Rectangle {
                    id: pickScorePopupBtn
                    width: 40
                    height: 40
                    anchors {
                        left: parent.left
                        leftMargin: 20
                        bottom: parent.bottom
                        bottomMargin: 20
                    }
                    radius: 6
                    enabled: true
                    color: pickScorePopupBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                    border.color: ThemeManager.accentSecondaryColor
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "📊"
                        font.pixelSize: ThemeManager.fontSizeH2
                    }

                    MouseArea {
                        id: pickScorePopupBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: RoomManager.isScorePopupVisible = !RoomManager.isScorePopupVisible
                    }

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: 0.7
                            to: 1.0
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                        NumberAnimation {
                            from: 1.0
                            to: 0.7
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                    }
                }

                Rectangle {
                    id: pickChatBtn
                    width: 40
                    height: 40
                    anchors {
                        right: parent.right
                        rightMargin: 20
                        bottom: parent.bottom
                        bottomMargin: 20
                    }
                    radius: 6
                    enabled: true
                    color: pickChatBtnMouse.containsMouse ? ThemeManager.backgroundHoverColor : ThemeManager.extraSecondaryColor
                    border.color: ThemeManager.accentSecondaryColor
                    border.width: 1

                    Text {
                        anchors.centerIn: parent
                        text: "💬"
                        font.pixelSize: ThemeManager.fontSizeH2
                    }

                    MouseArea {
                        id: pickChatBtnMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: RoomManager.isChatPopupVisible = !RoomManager.isChatPopupVisible
                    }

                    SequentialAnimation on opacity {
                        loops: Animation.Infinite
                        NumberAnimation {
                            from: 0.7
                            to: 1.0
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                        NumberAnimation {
                            from: 1.0
                            to: 0.7
                            duration: 1500
                            easing.type: Easing.InOutQuad
                        }
                    }
                }
            }
        }

        // 3. 创建房间
        Item {
            id: createRoomView
            anchors.fill: parent
            visible: opacity > 0
            opacity: RoomManager.isCreating ? 1 : 0
            scale: RoomManager.isCreating ? 1 : 1.05
            Behavior on opacity {
                NumberAnimation {
                    duration: 300
                }
            }
            Behavior on scale {
                NumberAnimation {
                    duration: 300
                }
            }
            z: 200

            function close(fromEsc) {
                if (RoomManager.isCreateProcessing) {
                    var flag = fromEsc ? NetworkManager.Flag_QmlCreateCancelEsc : NetworkManager.Flag_QmlCreateCancelBtn;
                    exitRoomAction(flag);
                }
                RoomManager.isCreating = false;
                AnimationManager.stopRoomNameError();
                roomComponent.popAndRestoreFocus();
            }

            onVisibleChanged: {
                if (visible) {
                    roomComponent.pushFocus();
                    Qt.callLater(function () {
                        if (createRoomNameInput.enabled) {
                            createRoomNameInput.cursorPosition = createRoomNameInput.text.length;
                            createRoomNameInput.forceActiveFocus();
                            debugFocus();
                        }
                    });
                }
            }

            // --- 遮罩层背景 ---
            Rectangle {
                anchors.fill: parent
                color: ThemeManager.overlayColor
            }

            Shortcut {
                sequence: "Escape"
                context: Qt.WindowShortcut
                enabled: SettingsManager.currentMainTabIndex == 1 && RoomManager.isCreating
                onActivated: {
                    debugFocus();
                    if (SettingsManager.currentMainTabIndex != 1)
                        return;
                    createRoomView.close(true);
                }
            }

            Shortcut {
                sequences: ["Return", "Enter"]
                enabled: SettingsManager.currentMainTabIndex == 1 && confirmCreateBtn.enabled && RoomManager.isCreating
                onActivated: {
                    if (SettingsManager.currentMainTabIndex !== 1)
                        return;
                    createRoomAction();
                    popAndRestoreFocus();
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: !RoomManager.isCreateProcessing
                onClicked: createRoomView.close()
            }

            // --- 弹窗主体 ---
            Rectangle {
                id: createGameDialogBody
                width: Math.min(Math.max(parent.width * 0.6, 700), 900)
                height: Math.min(Math.max(parent.height * 0.8, 500), 600)

                anchors.centerIn: parent
                color: ThemeManager.cardBackgroundColor
                radius: 16
                border.color: ThemeManager.glassBorderHighlight
                border.width: 1
                clip: true

                layer.enabled: true
                layer.effect: DropShadow {
                    transparentBorder: true
                    horizontalOffset: 0
                    verticalOffset: 8
                    radius: 24
                    samples: 17
                    color: ThemeManager.shadowColor
                }

                MouseArea {
                    anchors.fill: parent
                }

                ScrollingLabelComponent {
                    id: createGameDialogTitle
                    width: parent.width
                    text: qsTr("创建游戏房间")
                    anchors {
                        top: parent.top
                        topMargin: 30
                        horizontalCenter: parent.horizontalCenter
                    }
                    color: ThemeManager.textColor
                    font.pixelSize: ThemeManager.fontSizeH3
                    font.family: ThemeManager.fontFamilyMain
                    font.bold: true
                }

                // 主内容区域 RowLayout
                RowLayout {
                    anchors {
                        top: createGameDialogTitle.bottom
                        topMargin: 30
                        left: parent.left
                        right: parent.right
                        bottom: bottomBtnRow.top
                        bottomMargin: 20
                    }
                    anchors.margins: 20
                    spacing: 20

                    // --- 左侧配置 ---
                    ColumnLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        spacing: 20

                        ScrollingLabelComponent {
                            text: qsTr("基础设置")
                            Layout.fillWidth: true
                            color: ThemeManager.accentColor
                            horizontalAlignment: Text.AlignLeft
                            font.pixelSize: ThemeManager.fontSizeH4
                            font.family: ThemeManager.fontFamilyMain
                            font.bold: true
                        }

                        Repeater {
                            model: [
                                {
                                    "label": qsTr("服务器区域"),
                                    "options": ["CN1", "CN2", "US1", qsTr("自定义")]
                                },
                                {
                                    "label": qsTr("游戏模式"),
                                    "options": GlobalConfig.gameModes
                                },
                                {
                                    "label": qsTr("游戏地图"),
                                    "options": ["Dota 6.83d"]
                                },
                                {
                                    "label": qsTr("禁言模式"),
                                    "options": ["-", qsTr("全部禁言"), qsTr("队友禁言"), qsTr("敌方禁言"), qsTr("低玩禁言")]
                                }
                            ]

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 15

                                property string customIpDisplay: ""

                                ScrollingLabelComponent {
                                    text: modelData.label
                                    color: ThemeManager.textMutedColor
                                    Layout.preferredWidth: 80
                                    Layout.fillWidth: false
                                    horizontalAlignment: Text.AlignRight
                                    Layout.alignment: Qt.AlignVCenter
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                }

                                CustomComboBoxComponent {
                                    id: configCombo
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 36
                                    model: modelData.label === qsTr("服务器区域") ? roomComponent.serverRegionOptions : modelData.options
                                    textRole: modelData.label === qsTr("服务器区域") ? "label" : ""
                                    enabled: modelData.label !== qsTr("服务器区域") || !roomComponent.serverRegionSwitching
                                    displayText: {
                                        if (modelData.label === qsTr("服务器区域") && roomComponent.serverRegionSwitching) {
                                            return qsTr("服务器切换中...");
                                        }
                                        if (modelData.label === qsTr("服务器区域") && currentText === qsTr("自定义")) {
                                            return customIpDisplay !== "" ? (qsTr("自定义 (") + customIpDisplay + ")") : qsTr("自定义");
                                        }
                                        return currentText;
                                    }

                                    onVisibleChanged: {
                                        if (visible && modelData.label === qsTr("服务器区域") && RoomManager.selectedServer === qsTr("自定义")) {
                                            customIpDisplay = NetworkManager.handleCustomServer();
                                        }

                                        if (visible && modelData.label === qsTr("服务器区域")) {
                                            NetworkDetector.probeBotServers();
                                        }
                                    }

                                    currentIndex: {
                                        // --- 1. 服务器区域匹配 ---
                                        if (modelData.label === qsTr("服务器区域")) {
                                            for (var serverIndex = 0; serverIndex < model.length; serverIndex++) {
                                                if (model[serverIndex].value === RoomManager.selectedServer)
                                                    return serverIndex;
                                            }
                                            return 0;
                                        }

                                        // --- 2. 游戏模式匹配 ---
                                        if (modelData.label === qsTr("游戏模式")) {
                                            var idx = model.indexOf(RoomManager.selectedMode);
                                            return idx !== -1 ? idx : 0;
                                        }

                                        // --- 3. 游戏地图匹配 ---
                                        if (modelData.label === qsTr("游戏地图")) {
                                            var currentMap = RoomManager.selectedMap.toLowerCase();
                                            for (var i = 0; i < model.length; i++) {
                                                if (model[i].toLowerCase() === currentMap)
                                                    return i;
                                            }
                                            return 0;
                                        }

                                        // --- 4. 禁言模式绑定 ---
                                        if (modelData.label === qsTr("禁言模式")) {
                                            return roomComponent.muteModeIndex;
                                        }

                                        return 0;
                                    }

                                    onActivated: {
                                        // --- 处理服务器区域变更 ---
                                        if (modelData.label === qsTr("服务器区域")) {
                                            var selectedRegion = roomComponent.serverRegionOptions[currentIndex].value;
                                            if (selectedRegion === RoomManager.selectedServer) {
                                                return;
                                            }
                                            roomComponent.serverRegionSwitching = true;
                                            serverRegionSwitchTimeout.restart();
                                            if (selectedRegion === qsTr("自定义")) {
                                                var ipString = NetworkManager.handleCustomServer();
                                                customIpDisplay = ipString;
                                                RoomManager.selectedServer = selectedRegion;
                                                console.log("ℹ 已切换至自定义模式: " + ipString);
                                            } else {
                                                RoomManager.selectedServer = selectedRegion;
                                                // 拼接指令: /bots CN1 或 /bots US1
                                                var botCommand = "/bots " + selectedRegion;
                                                console.log("🌐 切换服务器节点，发送指令:", botCommand);

                                                // 调用 C++ NetworkManager 发送指令（来源：下拉框选择服务器区域）
                                                NetworkManager.handleChatCommand(botCommand, GlobalConfig.userName, "Server Region Dropdown Selection");
                                            }
                                        } else
                                        // --- 处理游戏模式 ---
                                        if (modelData.label === qsTr("游戏模式")) {
                                            RoomManager.selectedMode = currentText;
                                        } else
                                        // --- 处理游戏地图 ---
                                        if (modelData.label === qsTr("游戏地图")) {
                                            RoomManager.selectedMap = currentText;
                                        }

                                        console.log(modelData.label + " 已同步为: " + currentText);
                                    }

                                    Timer {
                                        interval: 10000
                                        repeat: true
                                        running: configCombo.visible && modelData.label === qsTr("服务器区域")
                                        onTriggered: NetworkDetector.probeBotServers()
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 15

                            ScrollingLabelComponent {
                                text: qsTr("房间名称")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 80
                                Layout.fillWidth: false
                                horizontalAlignment: Text.AlignRight
                                Layout.alignment: Qt.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }

                            TextField {
                                id: createRoomNameInput
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                text: RoomManager.sendName
                                placeholderText: qsTr("请输入房间名称")
                                verticalAlignment: TextInput.AlignVCenter

                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textColor

                                selectByMouse: true
                                selectedTextColor: ThemeManager.textHoverColor
                                mouseSelectionMode: TextInput.SelectCharacters
                                selectionColor: ThemeManager.accentSecondaryColor

                                background: Rectangle {
                                    id: roomNameBg
                                    color: ThemeManager.alpha(ThemeManager.tertiaryColor, 0.3)
                                    radius: 4
                                    border.width: 1
                                    border.color: createRoomNameInput.activeFocus ? ThemeManager.accentColor : ThemeManager.borderColor

                                    // --- 1. 无限闪烁动画 ---
                                    SequentialAnimation {
                                        id: roomErrorInfiniteAnim
                                        loops: Animation.Infinite
                                        running: false

                                        ColorAnimation {
                                            target: roomNameBg
                                            property: "border.color"
                                            from: ThemeManager.borderColor
                                            to: ThemeManager.errorColor
                                            duration: 400
                                        }
                                        ColorAnimation {
                                            target: roomNameBg
                                            property: "border.color"
                                            from: ThemeManager.errorColor
                                            to: ThemeManager.borderColor
                                            duration: 400
                                        }

                                        onStopped: {
                                            roomNameBg.border.color = createRoomNameInput.activeFocus ? ThemeManager.accentColor : ThemeManager.borderColor;
                                        }
                                    }

                                    // --- 2. 信号监听 ---
                                    Connections {
                                        target: AnimationManager
                                        function onStartRoomNameErrorAnimation() {
                                            roomErrorInfiniteAnim.restart();
                                            createRoomNameInput.forceActiveFocus();
                                        }
                                        function onStopRoomNameErrorAnimation() {
                                            roomErrorInfiniteAnim.stop();
                                        }
                                    }
                                }

                                onTextChanged: {
                                    if (roomErrorInfiniteAnim.running) {
                                        AnimationManager.stopRoomNameError();
                                    }

                                    RoomManager.sendName = text;
                                    // 已在房间内时 roomName 是服务端确认的当前房名（/roomset 路由依赖它），
                                    // 不能被建房弹窗的预览覆盖（房间设置弹窗改 sendName 会经绑定触发到这里）
                                    if (!RoomManager.isInRoom) {
                                        var modeStr = RoomManager.selectedMode.toUpperCase() + getMapAlias(RoomManager.selectedMap);
                                        var previewName = "[" + modeStr + "] " + text;
                                        RoomManager.roomName = previewName;
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 15

                            ScrollingLabelComponent {
                                text: qsTr("房间密码")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 80
                                Layout.fillWidth: false
                                horizontalAlignment: Text.AlignRight
                                Layout.alignment: Qt.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }

                            CustomSwitchComponent {
                                id: createPasswordSwitch
                                Layout.alignment: Qt.AlignVCenter
                                Binding on checked {
                                    value: roomComponent.createPasswordEnabled
                                }
                                onToggled: function (newValue) {
                                    roomComponent.createPasswordEnabled = newValue;
                                    if (newValue) {
                                        RoomManager.sendPassword = roomComponent.createPasswordDraft;
                                        Qt.callLater(function () {
                                            if (createRoomPasswordInput)
                                                createRoomPasswordInput.forceActiveFocus();
                                        });
                                    } else {
                                        roomComponent.createPasswordDraft = createRoomPasswordInput ? createRoomPasswordInput.text : roomComponent.createPasswordDraft;
                                        RoomManager.sendPassword = "";
                                    }
                                }
                            }

                            ScrollingLabelComponent {
                                text: roomComponent.createPasswordEnabled ? qsTr("已启用") : qsTr("未启用")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 56
                                Layout.alignment: Qt.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }

                            TextField {
                                id: createRoomPasswordInput
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                visible: roomComponent.createPasswordEnabled
                                enabled: roomComponent.createPasswordEnabled
                                text: roomComponent.createPasswordDraft
                                placeholderText: qsTr("请输入房间密码")
                                echoMode: TextInput.Password
                                verticalAlignment: TextInput.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                color: ThemeManager.textColor
                                selectByMouse: true
                                selectedTextColor: ThemeManager.textHoverColor
                                mouseSelectionMode: TextInput.SelectCharacters
                                selectionColor: ThemeManager.accentSecondaryColor

                                background: Rectangle {
                                    color: ThemeManager.alpha(ThemeManager.tertiaryColor, 0.3)
                                    radius: 4
                                    border.width: 1
                                    border.color: createRoomPasswordInput.activeFocus ? ThemeManager.accentColor : ThemeManager.borderColor
                                }

                                onTextChanged: {
                                    roomComponent.createPasswordDraft = text;
                                    if (roomComponent.createPasswordEnabled)
                                        RoomManager.sendPassword = text;
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                visible: !roomComponent.createPasswordEnabled
                            }
                        }

                        Item {
                            Layout.fillHeight: true
                        }
                    }

                    Rectangle {
                        Layout.fillHeight: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 10
                        width: 1
                        color: ThemeManager.borderMutedColor
                        opacity: 0.6
                    }

                    // --- 右侧限制 Flickable 区域 ---
                    Flickable {
                        id: rightFlickable
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        clip: true

                        contentHeight: rightColumnLayout.implicitHeight
                        contentWidth: width
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: CustomScrollBarComponent {}

                        ColumnLayout {
                            id: rightColumnLayout
                            width: parent.width
                            spacing: 15

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ScrollingLabelComponent {
                                    text: qsTr("条件限制")
                                    Layout.fillWidth: true
                                    color: ThemeManager.accentColor
                                    horizontalAlignment: Text.AlignLeft
                                    font.pixelSize: ThemeManager.fontSizeH4
                                    font.bold: true
                                }

                                VipLogoComponent {
                                    isVip: roomComponent.isVip
                                    detailTip: qsTr("修改此类限制条件需要房主拥有 VIP 权限")
                                }
                            }

                            Item {
                                Layout.fillWidth: true
                                Layout.preferredWidth: 0
                                Layout.preferredHeight: 36
                                VipLimitedSwitchComponent {
                                    id: authSwitch
                                    anchors.fill: parent
                                    labelText: qsTr("仅允许已认证玩家加入")
                                    isVip: roomComponent.isVip
                                    checked: roomComponent.onlyAuthenticated
                                    detailTip: roomComponent.authConditionsDesc
                                    enabled: RoomManager.isOnHost && roomComponent.isVip

                                    onToggled: val => {
                                        if (enabled) {
                                            roomComponent.onlyAuthenticated = val;
                                        }
                                    }
                                }

                                VipMaskComponent {
                                    anchors.fill: parent
                                    isVip: roomComponent.isVip
                                    visible: !roomComponent.isVip
                                }
                            }

                            Repeater {
                                model: roomComponent.limitConfig
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    // 左侧 Label
                                    ScrollingLabelComponent {
                                        text: modelData.label
                                        color: (RoomManager.isOnHost && roomComponent.isVip) ? ThemeManager.textMutedColor : ThemeManager.textDisabledColor
                                        Layout.preferredWidth: 100
                                        Layout.fillWidth: false
                                        horizontalAlignment: Text.AlignRight
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody
                                        Layout.alignment: Qt.AlignRight
                                    }

                                    // 动态加载组件
                                    Loader {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 36
                                        sourceComponent: modelData.options ? comboxComponent : numberComponent

                                        // --- 1. 数字输入组件逻辑修复 ---
                                        Component {
                                            id: numberComponent
                                            Item {
                                                implicitWidth: scoreNumberComponent.implicitWidth
                                                implicitHeight: scoreNumberComponent.implicitHeight

                                                NumberInputComponent {
                                                    id: scoreNumberComponent
                                                    anchors.fill: parent
                                                    enabled: RoomManager.isOnHost && roomComponent.isVip
                                                    placeholderText: modelData.ph || ""
                                                    minValue: modelData.min || 0
                                                    maxValue: modelData.max || 9999
                                                    decimals: modelData.decimals || 0

                                                    // 初始同步
                                                    Component.onCompleted: {
                                                        if (modelData.label === qsTr("天梯积分下限")) {
                                                            scoreNumberComponent.value = roomComponent.currentMinScore;
                                                        } else {
                                                            scoreNumberComponent.value = modelData.minValue || 0;
                                                        }
                                                    }

                                                    // 监听全局变量 -> 组件内部
                                                    Connections {
                                                        target: roomComponent
                                                        function onCurrentMinScoreChanged() {
                                                            if (modelData.label === qsTr("天梯积分下限")) {
                                                                if (Math.round(scoreNumberComponent.value) !== roomComponent.currentMinScore) {
                                                                    scoreNumberComponent.value = roomComponent.currentMinScore;
                                                                }
                                                            }
                                                        }
                                                    }

                                                    // 组件内部 -> 监听全局变量
                                                    onValueChanged: {
                                                        if (modelData.label === qsTr("天梯积分下限")) {
                                                            var roundedVal = Math.round(value);
                                                            if (roomComponent.currentMinScore !== roundedVal) {
                                                                roomComponent.currentMinScore = roundedVal;
                                                                roomComponent.updateRankByScore(roundedVal);
                                                            }
                                                        }
                                                    }
                                                }

                                                VipMaskComponent {
                                                    anchors.fill: parent
                                                    isVip: roomComponent.isVip
                                                    visible: !roomComponent.isVip
                                                }
                                            }
                                        }

                                        // --- 2. 下拉框组件逻辑修复 ---
                                        Component {
                                            id: comboxComponent
                                            Item {
                                                implicitWidth: rankComboxComponent.implicitWidth
                                                implicitHeight: rankComboxComponent.implicitHeight

                                                CustomComboBoxComponent {
                                                    id: rankComboxComponent
                                                    anchors.fill: parent
                                                    enabled: RoomManager.isOnHost && roomComponent.isVip
                                                    // 下拉展示组合称号，索引仍对应 options 权威代码
                                                    model: (modelData.label === qsTr("平台等级限制") && modelData.fullTitles) ? modelData.fullTitles : modelData.options
                                                    displayText: (modelData.label === qsTr("平台等级限制") && modelData.fullTitles && currentIndex >= 0 && currentIndex < modelData.fullTitles.length) ? modelData.fullTitles[currentIndex] : currentText

                                                    // 初始同步
                                                    Component.onCompleted: {
                                                        if (modelData.label === qsTr("平台等级限制")) {
                                                            rankComboxComponent.currentIndex = roomComponent.currentRankIndex;
                                                        }
                                                    }

                                                    // 实时监听由积分计算出的等级索引并同步到 UI
                                                    Connections {
                                                        target: roomComponent
                                                        function onCurrentRankIndexChanged() {
                                                            if (modelData.label === qsTr("平台等级限制")) {
                                                                if (rankComboxComponent.currentIndex !== roomComponent.currentRankIndex) {
                                                                    rankComboxComponent.currentIndex = roomComponent.currentRankIndex;
                                                                }
                                                            }
                                                        }
                                                    }

                                                    // UI 操作 -> 同步到外部变量
                                                    onActivated: {
                                                        if (modelData.label === qsTr("平台等级限制")) {
                                                            roomComponent.currentRankIndex = index;
                                                            roomComponent.currentMinScore = roomComponent.rankScoreMap[index];
                                                        }
                                                    }
                                                }

                                                VipMaskComponent {
                                                    anchors.fill: parent
                                                    isVip: roomComponent.isVip
                                                    visible: !roomComponent.isVip
                                                }
                                            }
                                        }
                                    }

                                    // 右侧单位
                                    ScrollingLabelComponent {
                                        text: modelData.unit
                                        color: ThemeManager.textDisabledColor
                                        horizontalAlignment: Text.AlignLeft
                                        Layout.preferredWidth: 36
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody
                                        Layout.alignment: Qt.AlignLeft
                                    }
                                }
                            }

                            Item {
                                Layout.preferredHeight: 20
                            }
                        }
                    }
                }

                Row {
                    id: bottomBtnRow
                    anchors {
                        bottom: parent.bottom
                        bottomMargin: 30
                        horizontalCenter: parent.horizontalCenter
                    }
                    spacing: 30

                    RippleButtonComponent {
                        width: 300
                        height: 50
                        text: qsTr("取消")
                        btnColor: "transparent"
                        fontSize: ThemeManager.fontSizeBody
                        borderColor: ThemeManager.borderMutedColor
                        textColor: ThemeManager.textMutedColor
                        onClicked: createRoomView.close(false)
                    }

                    RippleButtonComponent {
                        id: confirmCreateBtn
                        width: 300
                        height: 50
                        text: RoomManager.isVersionSwitching ? qsTr("版本转换中...") : (RoomManager.isCreateProcessing ? qsTr("正在创建...") : qsTr("创建"))
                        btnColor: RoomManager.isVersionSwitching ? ThemeManager.accentSecondaryColor : ThemeManager.accentColor
                        fontSize: ThemeManager.fontSizeBody
                        borderColor: ThemeManager.accentColor
                        textColor: ThemeManager.textColor
                        enabled: !RoomManager.isCreateProcessing && !RoomManager.isVersionSwitching
                        needDelayEnableClick: true

                        Timer {
                            id: safetyTimeoutTimer
                            interval: 10000
                            running: false
                            repeat: false
                            onTriggered: {
                                if (RoomManager.isCreateProcessing) {
                                    console.log("⚠ 房间操作响应超时（10s），启动自动回滚程序");
                                    RoomManager.isCreateProcessing = false;
                                    // AI/静默建房时可能没有打开创建弹窗（isCreating=false）且尚未进房，
                                    // 以前会跳过弹窗；这里始终提示，避免“无机器人/超时”时界面无反馈
                                    MessagePopupComponent.show(qsTr("服务器繁忙或暂无可用机器人，请稍后再试 / 切换服务器。"), MessageType.Error, true);
                                    if (RoomManager.isCreating || RoomManager.isInRoom || RoomManager.isOnHost) {
                                        console.log("🛑 正在清理残留的房间状态...");
                                        // 明确打上超时回滚标记！
                                        roomComponent.exitRoomAction(NetworkManager.Flag_QmlTimeoutRollback);
                                    }
                                }
                            }
                        }

                        Connections {
                            target: RoomManager

                            function onIsCreateProcessingChanged() {
                                if (RoomManager.isCreateProcessing) {
                                    console.log("⏱ [UI] 检测到开始创建，启动安全计时器");
                                    safetyTimeoutTimer.restart();
                                } else {
                                    console.log("✅ [UI] 创建处理结束，停止安全计时器");
                                    safetyTimeoutTimer.stop();
                                }
                            }
                        }

                        onClicked: createRoomAction()
                    }
                }
            }
        }

        // 4. 修改房间
        Item {
            id: settingsView
            anchors.fill: parent
            visible: opacity > 0
            opacity: RoomManager.isEditingSettings ? 1 : 0
            scale: RoomManager.isEditingSettings ? 1 : 1.05
            z: 200

            property bool isSavingSettings: false

            Timer {
                id: roomSettingsSaveTimer
                interval: 5000
                repeat: false
                onTriggered: {
                    if (settingsView.isSavingSettings) {
                        settingsView.isSavingSettings = false;
                        MessagePopupComponent.show(qsTr("保存房间设置超时，请重试"), MessageType.Warning, true);
                    }
                }
            }

            function close(isConfirm) {
                if (isConfirm) {
                    if (settingsView.isSavingSettings)
                        return;
                    if (roomComponent.hasSettingsChanged()) {
                        // 先进入保存中：C++ 本地校验失败会同步发 roomSettingsUpdateFailed，需在此之前置位才能被复位
                        settingsView.isSavingSettings = true;
                        roomSettingsSaveTimer.restart();
                        if (!roomComponent.applyRoomSettingsUpdate()) {
                            roomSettingsSaveTimer.stop();
                            settingsView.isSavingSettings = false;
                        }
                        return;
                    }
                } else {
                    roomSettingsSaveTimer.stop();
                    settingsView.isSavingSettings = false;
                    if (RoomManager.isOnHost)
                        roomComponent.revertSettings();
                }
                RoomManager.isEditingSettings = false;
                roomComponent.popAndRestoreFocus();
            }

            onVisibleChanged: {
                if (visible) {
                    roomComponent.pushFocus();
                    Qt.callLater(function () {
                        if (settingsInput.enabled) {
                            settingsInput.cursorPosition = settingsInput.text.length;
                            settingsInput.forceActiveFocus();
                            debugFocus();
                        }
                    });
                } else {
                    roomSettingsSaveTimer.stop();
                    settingsView.isSavingSettings = false;
                }
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 300
                }
            }

            Behavior on scale {
                NumberAnimation {
                    duration: 300
                }
            }

            Shortcut {
                sequence: "Escape"
                context: Qt.WindowShortcut
                enabled: SettingsManager.currentMainTabIndex == 1 && RoomManager.isEditingSettings
                onActivated: {
                    debugFocus();
                    if (SettingsManager.currentMainTabIndex != 1)
                        return;
                    settingsView.close(false);
                }
            }

            Shortcut {
                context: Qt.WindowShortcut
                sequences: ["Return", "Enter"]
                enabled: SettingsManager.currentMainTabIndex == 1 && settingsView.visible && RoomManager.isOnHost && roomComponent.hasSettingsChanged()
                onActivated: {
                    if (SettingsManager.currentMainTabIndex != 1)
                        return;
                    settingsView.close(true);
                }
            }

            // 遮罩背景
            Rectangle {
                anchors.fill: parent
                color: ThemeManager.overlayColor
            }

            MouseArea {
                anchors.fill: parent
                onClicked: settingsView.close(false)
            }

            // 弹窗主体
            Rectangle {
                id: settingsDialogBody
                width: Math.min(Math.max(parent.width * 0.6, 700), 900)
                height: Math.min(Math.max(parent.height * 0.8, 500), 600)
                anchors.centerIn: parent
                color: ThemeManager.cardBackgroundColor
                radius: 16
                border.color: ThemeManager.glassBorderHighlight
                border.width: 1
                clip: true

                layer.enabled: true
                layer.effect: DropShadow {
                    transparentBorder: true
                    radius: 24
                    samples: 17
                    color: ThemeManager.shadowColor
                }

                MouseArea {
                    anchors.fill: parent
                }

                // --- 1. 标题栏 ---
                Item {
                    id: settingsHeaderBar
                    width: parent.width
                    height: 60
                    z: 10
                    clip: true

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 1
                        anchors.rightMargin: 1
                        anchors.topMargin: 1
                        height: parent.height + settingsDialogBody.radius
                        radius: settingsDialogBody.radius - 1
                        color: ThemeManager.tertiaryColor
                    }

                    ScrollingLabelComponent {
                        anchors.fill: parent
                        anchors.leftMargin: 70
                        anchors.rightMargin: 70
                        text: RoomManager.isOnHost ? qsTr("修改房间设置") : qsTr("当前房间设置")
                        color: ThemeManager.textColor
                        font.family: ThemeManager.fontFamilyMain
                        font.pixelSize: ThemeManager.fontSizeH3
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    Rectangle {
                        width: parent.width
                        height: 1
                        anchors.bottom: parent.bottom
                        color: ThemeManager.borderColor
                        opacity: 0.5
                    }

                    Rectangle {
                        id: settingsCloseBtn
                        width: 36
                        height: 36
                        radius: 18
                        color: "transparent"
                        anchors {
                            right: parent.right
                            rightMargin: 16
                            verticalCenter: parent.verticalCenter
                        }
                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: ThemeManager.textMutedColor
                            font.pixelSize: 30
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            hoverEnabled: true
                            onEntered: settingsCloseBtn.color = ThemeManager.backgroundHoverColor
                            onExited: settingsCloseBtn.color = "transparent"
                            onClicked: settingsView.close(false)
                        }
                    }
                }

                RowLayout {
                    anchors {
                        top: settingsHeaderBar.bottom
                        topMargin: 20
                        left: parent.left
                        right: parent.right
                        bottom: settingsBottomBtnRow.top
                        bottomMargin: 20
                    }
                    anchors.margins: 25
                    spacing: 25

                    // --- 2. 左侧配置 ---
                    ColumnLayout {
                        Layout.fillHeight: true
                        Layout.preferredWidth: 1
                        spacing: 20
                        ScrollingLabelComponent {
                            text: qsTr("基础设置")
                            Layout.fillWidth: true
                            color: ThemeManager.accentColor
                            horizontalAlignment: Text.AlignLeft
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeH4
                            font.bold: true
                        }

                        Repeater {
                            model: [
                                {
                                    "label": qsTr("服务器区域"),
                                    "options": ["CN1", "US1"]
                                },
                                {
                                    "label": qsTr("游戏模式"),
                                    "options": GlobalConfig.gameModes
                                },
                                {
                                    "label": qsTr("游戏地图"),
                                    "options": ["Dota 6.83d"]
                                },
                                {
                                    "label": qsTr("禁言模式"),
                                    "options": ["-", qsTr("全部禁言"), qsTr("队友禁言"), qsTr("敌方禁言"), qsTr("低玩禁言")]
                                }
                            ]
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 15
                                ScrollingLabelComponent {
                                    text: modelData.label
                                    color: ThemeManager.textMutedColor
                                    Layout.preferredWidth: 80
                                    horizontalAlignment: Text.AlignRight
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeBody
                                }
                                CustomComboBoxComponent {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 36
                                    model: modelData.options
                                    enabled: RoomManager.isOnHost && (modelData.label === qsTr("禁言模式") || modelData.label === qsTr("游戏模式"))
                                    currentIndex: {
                                        // --- 1. 服务器区域匹配 ---
                                        if (modelData.label === qsTr("服务器区域")) {
                                            var serverIndex = model.indexOf(RoomManager.selectedServer);
                                            return serverIndex !== -1 ? serverIndex : 0;
                                        }

                                        // --- 2. 游戏模式匹配 ---
                                        if (modelData.label === qsTr("游戏模式")) {
                                            return model.indexOf(RoomManager.selectedMode);
                                        }

                                        // --- 3. 游戏地图匹配 ---
                                        if (modelData.label === qsTr("游戏地图")) {
                                            var currentMap = RoomManager.selectedMap.toLowerCase();
                                            for (var i = 0; i < model.length; i++) {
                                                if (model[i].toLowerCase() === currentMap)
                                                    return i;
                                            }
                                            return 0;
                                        }

                                        // --- 4. 禁言模式绑定 ---
                                        if (modelData.label === qsTr("禁言模式")) {
                                            return roomComponent.muteModeIndex;
                                        }

                                        return 0;
                                    }

                                    onActivated: {
                                        if (!RoomManager.isOnHost)
                                            return;
                                        if (modelData.label === qsTr("禁言模式")) {
                                            roomComponent.muteModeIndex = index;
                                        } else if (modelData.label === qsTr("游戏模式")) {
                                            RoomManager.selectedMode = currentText;
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 15
                            ScrollingLabelComponent {
                                text: qsTr("房间名称")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 80
                                horizontalAlignment: Text.AlignRight
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }
                            TextField {
                                id: settingsInput
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                enabled: RoomManager.isOnHost
                                text: RoomManager.sendName
                                color: enabled ? ThemeManager.textColor : ThemeManager.textDisabledColor
                                selectByMouse: true
                                background: Rectangle {
                                    color: ThemeManager.alpha(ThemeManager.tertiaryColor, settingsInput.enabled ? 0.3 : 0.5)
                                    radius: 4
                                    border.color: settingsInput.activeFocus ? ThemeManager.accentColor : ThemeManager.borderColor
                                }
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                onTextChanged: {
                                    if (enabled)
                                        RoomManager.sendName = text;
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 15
                            ScrollingLabelComponent {
                                text: qsTr("房间密码")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 80
                                horizontalAlignment: Text.AlignRight
                                Layout.alignment: Qt.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }
                            CustomSwitchComponent {
                                id: settingsPasswordSwitch
                                Layout.alignment: Qt.AlignVCenter
                                enabled: RoomManager.isOnHost
                                Binding on checked {
                                    value: roomComponent.settingsPasswordEnabled
                                }
                                onToggled: function (newValue) {
                                    if (!enabled)
                                        return;
                                    roomComponent.settingsPasswordEnabled = newValue;
                                    if (newValue) {
                                        RoomManager.sendPassword = roomComponent.settingsPasswordDraft;
                                        Qt.callLater(function () {
                                            if (settingsPasswordInput)
                                                settingsPasswordInput.forceActiveFocus();
                                        });
                                    } else {
                                        roomComponent.settingsPasswordDraft = settingsPasswordInput ? settingsPasswordInput.text : roomComponent.settingsPasswordDraft;
                                        RoomManager.sendPassword = "";
                                    }
                                }
                            }
                            ScrollingLabelComponent {
                                text: roomComponent.settingsPasswordEnabled ? qsTr("已启用") : qsTr("未启用")
                                color: ThemeManager.textMutedColor
                                Layout.preferredWidth: 56
                                Layout.alignment: Qt.AlignVCenter
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                            }
                            TextField {
                                id: settingsPasswordInput
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                visible: roomComponent.settingsPasswordEnabled
                                enabled: RoomManager.isOnHost && roomComponent.settingsPasswordEnabled
                                text: roomComponent.settingsPasswordDraft
                                echoMode: TextInput.Password
                                placeholderText: qsTr("请输入房间密码")
                                color: enabled ? ThemeManager.textColor : ThemeManager.textDisabledColor
                                selectByMouse: true
                                background: Rectangle {
                                    color: ThemeManager.alpha(ThemeManager.tertiaryColor, settingsPasswordInput.enabled ? 0.3 : 0.5)
                                    radius: 4
                                    border.color: settingsPasswordInput.activeFocus ? ThemeManager.accentColor : ThemeManager.borderColor
                                }
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                onTextChanged: {
                                    roomComponent.settingsPasswordDraft = text;
                                    if (enabled)
                                        RoomManager.sendPassword = text;
                                }
                            }
                            Item {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 36
                                visible: !roomComponent.settingsPasswordEnabled
                            }
                        }
                        Item {
                            Layout.fillHeight: true
                        }
                    }

                    Rectangle {
                        Layout.fillHeight: true
                        width: 1
                        color: ThemeManager.borderMutedColor
                        opacity: 0.3
                    }

                    // --- 3. 右侧：条件限制 ---
                    Flickable {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1.2
                        clip: true
                        contentHeight: settingsRightColumn.implicitHeight
                        ScrollBar.vertical: CustomScrollBarComponent {}

                        ColumnLayout {
                            id: settingsRightColumn
                            width: parent.width
                            spacing: 15

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                ScrollingLabelComponent {
                                    text: qsTr("条件限制")
                                    Layout.fillWidth: true
                                    color: ThemeManager.accentColor
                                    horizontalAlignment: Text.AlignLeft
                                    font.family: ThemeManager.fontFamilyMain
                                    font.pixelSize: ThemeManager.fontSizeH4
                                    font.bold: true
                                }

                                VipLogoComponent {
                                    isVip: roomComponent.isVip
                                    detailTip: qsTr("修改此类限制条件需要房主拥有 VIP 权限")
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12

                                Text {
                                    Layout.preferredWidth: 100
                                }

                                VipLimitedSwitchComponent {
                                    Layout.fillWidth: true
                                    Layout.preferredWidth: 0
                                    Layout.preferredHeight: 36
                                    labelText: qsTr("仅允许已认证玩家加入")
                                    isVip: roomComponent.isVip
                                    checked: roomComponent.onlyAuthenticated
                                    detailTip: roomComponent.authConditionsDesc
                                    enabled: RoomManager.isOnHost && roomComponent.isVip
                                    onToggled: val => {
                                        if (enabled)
                                            roomComponent.onlyAuthenticated = val;
                                    }
                                }

                                Text {
                                    Layout.preferredWidth: 36
                                }
                            }

                            Repeater {
                                model: roomComponent.limitConfig
                                delegate: RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 12

                                    ScrollingLabelComponent {
                                        text: modelData.label
                                        color: (RoomManager.isOnHost && roomComponent.isVip) ? ThemeManager.textMutedColor : ThemeManager.textDisabledColor
                                        Layout.preferredWidth: 100
                                        horizontalAlignment: Text.AlignRight
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody
                                    }

                                    Loader {
                                        Layout.fillWidth: true
                                        Layout.preferredHeight: 36
                                        sourceComponent: modelData.options ? settingsComboxComp : settingsNumberComp

                                        Component {
                                            id: settingsNumberComp
                                            Item {
                                                implicitWidth: sScoreInput.implicitWidth
                                                implicitHeight: sScoreInput.implicitHeight

                                                NumberInputComponent {
                                                    id: sScoreInput
                                                    anchors.fill: parent
                                                    enabled: RoomManager.isOnHost && roomComponent.isVip

                                                    placeholderText: modelData.ph || ""
                                                    minValue: modelData.min || 0
                                                    maxValue: modelData.max || 9999
                                                    decimals: modelData.decimals || 0

                                                    Component.onCompleted: {
                                                        if (modelData.label === qsTr("天梯积分下限"))
                                                            value = roomComponent.currentMinScore;
                                                        else
                                                            value = modelData.min || 0;
                                                    }

                                                    Connections {
                                                        target: roomComponent
                                                        function onCurrentMinScoreChanged() {
                                                            if (modelData.label === qsTr("天梯积分下限")) {
                                                                if (Math.round(sScoreInput.value) !== roomComponent.currentMinScore)
                                                                    sScoreInput.value = roomComponent.currentMinScore;
                                                            }
                                                        }
                                                    }

                                                    onValueChanged: {
                                                        if (modelData.label === qsTr("天梯积分下限")) {
                                                            var roundedVal = Math.round(value);
                                                            if (roomComponent.currentMinScore !== roundedVal) {
                                                                roomComponent.currentMinScore = roundedVal;
                                                                roomComponent.updateRankByScore(roundedVal);
                                                            }
                                                        }
                                                    }
                                                }

                                                VipMaskComponent {
                                                    anchors.fill: parent
                                                    isVip: roomComponent.isVip
                                                    visible: !roomComponent.isVip
                                                }
                                            }
                                        }

                                        Component {
                                            id: settingsComboxComp
                                            Item {
                                                implicitWidth: sRankCombo.implicitWidth
                                                implicitHeight: sRankCombo.implicitHeight

                                                CustomComboBoxComponent {
                                                    id: sRankCombo
                                                    anchors.fill: parent
                                                    enabled: RoomManager.isOnHost && roomComponent.isVip

                                                    model: (modelData.label === qsTr("平台等级限制") && modelData.fullTitles) ? modelData.fullTitles : modelData.options
                                                    displayText: (modelData.label === qsTr("平台等级限制") && modelData.fullTitles && currentIndex >= 0 && currentIndex < modelData.fullTitles.length) ? modelData.fullTitles[currentIndex] : currentText

                                                    Component.onCompleted: {
                                                        if (modelData.label === qsTr("平台等级限制"))
                                                            currentIndex = roomComponent.currentRankIndex;
                                                    }

                                                    Connections {
                                                        target: roomComponent
                                                        function onCurrentRankIndexChanged() {
                                                            if (modelData.label === qsTr("平台等级限制")) {
                                                                if (sRankCombo.currentIndex !== roomComponent.currentRankIndex)
                                                                    sRankCombo.currentIndex = roomComponent.currentRankIndex;
                                                            }
                                                        }
                                                    }

                                                    onActivated: {
                                                        if (modelData.label === qsTr("平台等级限制")) {
                                                            roomComponent.currentRankIndex = index;
                                                            roomComponent.currentMinScore = roomComponent.rankScoreMap[index];
                                                        }
                                                    }
                                                }

                                                VipMaskComponent {
                                                    anchors.fill: parent
                                                    isVip: roomComponent.isVip
                                                    visible: !roomComponent.isVip
                                                }
                                            }
                                        }
                                    }

                                    ScrollingLabelComponent {
                                        text: modelData.unit
                                        color: ThemeManager.textDisabledColor
                                        Layout.preferredWidth: 36
                                        horizontalAlignment: Text.AlignLeft
                                        font.family: ThemeManager.fontFamilyMain
                                        font.pixelSize: ThemeManager.fontSizeBody
                                    }
                                }
                            }
                        }
                    }
                }

                // --- 4. 底部按钮 ---
                Row {
                    id: settingsBottomBtnRow
                    anchors {
                        bottom: parent.bottom
                        bottomMargin: 25
                        horizontalCenter: parent.horizontalCenter
                    }
                    spacing: 30
                    RippleButtonComponent {
                        width: 300
                        height: 50
                        text: RoomManager.isOnHost ? qsTr("取消") : qsTr("关闭")
                        btnColor: "transparent"
                        borderColor: ThemeManager.borderMutedColor
                        textColor: ThemeManager.textMutedColor
                        onClicked: settingsView.close(false)
                    }
                    RippleButtonComponent {
                        width: 300
                        height: 50
                        text: settingsView.isSavingSettings ? qsTr("保存中...") : qsTr("确认修改")
                        visible: RoomManager.isOnHost
                        enabled: !settingsView.isSavingSettings && roomComponent.hasSettingsChanged()
                        needDelayEnableClick: true
                        opacity: enabled ? 1.0 : 0.5
                        btnColor: enabled ? ThemeManager.accentColor : ThemeManager.backgroundDisabledColor
                        borderColor: enabled ? ThemeManager.accentColor : ThemeManager.borderDisabledColor
                        textColor: enabled ? ThemeManager.textColor : ThemeManager.textDisabledColor
                        onClicked: settingsView.close(true)
                    }
                }
            }
        }

        // 5. 聊天窗口
        Item {
            id: chatPopupView
            anchors.fill: parent
            visible: opacity > 0
            opacity: RoomManager.isChatPopupVisible ? 1 : 0
            scale: RoomManager.isChatPopupVisible ? 1 : 1.05
            z: 200

            function close() {
                RoomManager.isChatPopupVisible = false;
                modalChatInput.focus = false;
                roomComponent.popAndRestoreFocus();
            }

            onVisibleChanged: {
                if (visible) {
                    roomComponent.pushFocus();
                    Qt.callLater(function () {
                        modalChatInput.cursorPosition = settingsInput.text.length;
                        modalChatInput.forceActiveFocus();
                        debugFocus();
                    });
                }
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 300
                }
            }

            Behavior on scale {
                NumberAnimation {
                    duration: 300
                }
            }

            Shortcut {
                sequence: "Escape"
                context: Qt.WindowShortcut
                enabled: SettingsManager.currentMainTabIndex == 1 && RoomManager.isChatPopupVisible && chatPopupView.visible
                onActivated: {
                    debugFocus();
                    if (SettingsManager.currentMainTabIndex != 1)
                        return;
                    chatPopupView.close();
                }
            }

            // --- 遮罩背景 ---
            Rectangle {
                anchors.fill: parent
                color: ThemeManager.overlayColor
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                onWheel: wheel.accepted = true
                onClicked: chatPopupView.close()
                onPressed: mouse.accepted = true
            }

            // --- 聊天窗口主体 ---
            Rectangle {
                id: chatDialogBody
                width: Math.min(Math.max(parent.width * 0.6, 700), 900)
                height: Math.min(Math.max(parent.height * 0.8, 500), 600)
                anchors.centerIn: parent
                color: ThemeManager.cardBackgroundColor
                radius: 16
                border.color: ThemeManager.borderColor
                border.width: 1
                clip: true

                // --- 投影效果 ---
                layer.enabled: true
                layer.effect: DropShadow {
                    transparentBorder: true
                    radius: 24
                    samples: 17
                    color: ThemeManager.shadowColor
                }

                MouseArea {
                    anchors.fill: parent
                    onWheel: wheel.accepted = true
                    onPressed: mouse.accepted = true
                }

                // --- 1. 窗口头部 ---
                Item {
                    id: chatHeaderBar
                    width: parent.width
                    height: 60
                    z: 10
                    clip: true

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 1
                        anchors.rightMargin: 1
                        anchors.topMargin: 1
                        height: parent.height + chatDialogBody.radius
                        radius: chatDialogBody.radius - 1
                        color: ThemeManager.tertiaryColor
                    }

                    ScrollingLabelComponent {
                        anchors.fill: parent
                        anchors.leftMargin: 70
                        anchors.rightMargin: 70
                        text: RoomManager.isInGame ? qsTr("游戏聊天消息") : qsTr("房间聊天消息")
                        color: ThemeManager.textColor
                        font.family: ThemeManager.fontFamilyMain
                        font.pixelSize: ThemeManager.fontSizeH3
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    // 底部装饰线
                    Rectangle {
                        width: parent.width
                        height: 1
                        anchors.bottom: parent.bottom
                        color: ThemeManager.borderColor
                        opacity: 0.5
                    }

                    Rectangle {
                        id: chatCloseBtn
                        width: 36
                        height: 36
                        radius: 18
                        color: "transparent"
                        anchors {
                            right: parent.right
                            rightMargin: 16
                            verticalCenter: parent.verticalCenter
                        }
                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: ThemeManager.textMutedColor
                            font.pixelSize: 30
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            hoverEnabled: true
                            onEntered: chatCloseBtn.color = ThemeManager.backgroundHoverColor
                            onExited: chatCloseBtn.color = "transparent"
                            onClicked: chatPopupView.close()
                        }
                    }
                }

                // --- 2. 中间消息显示区 ---
                ListView {
                    id: modalChatList
                    anchors {
                        top: chatHeaderBar.bottom
                        left: parent.left
                        right: parent.right
                        bottom: chatInputSection.top
                        margins: 25
                    }
                    model: ChatManager
                    clip: true
                    spacing: 12
                    ScrollBar.vertical: CustomScrollBarComponent {}

                    onCountChanged: Qt.callLater(positionViewAtEnd)

                    delegate: Column {
                        width: modalChatList.width - 20
                        spacing: 4

                        Text {
                            text: model.time.split(" ")[1]
                            color: ThemeManager.textDisabledColor
                            font.pixelSize: ThemeManager.fontSizeBody
                            font.family: ThemeManager.fontFamilyTime
                        }

                        // 例：我：你在吗？ / 玩家名：你好
                        Text {
                            width: parent.width
                            text: model.displayText || model.content || ""
                            color: ThemeManager.textColor
                            font.pixelSize: ThemeManager.fontSizeBody
                            font.family: ThemeManager.fontFamilyMain
                            wrapMode: Text.Wrap
                        }
                    }
                }

                // --- 3. 底部输入区 ---
                Item {
                    id: chatInputSection
                    width: parent.width
                    height: 70
                    anchors.bottom: parent.bottom
                    clip: true

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.leftMargin: 1
                        anchors.rightMargin: 1
                        anchors.bottomMargin: 1
                        height: parent.height + chatDialogBody.radius
                        radius: chatDialogBody.radius - 1
                        color: ThemeManager.tertiaryColor
                    }

                    // 顶部水平分割线
                    Rectangle {
                        anchors.top: parent.top
                        width: parent.width
                        height: 1
                        color: ThemeManager.borderColor
                        opacity: 0.2
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.margins: 12
                        spacing: 10

                        // 1. 标签
                        Text {
                            text: qsTr("发送给")
                            color: ThemeManager.textMutedColor
                            font.family: ThemeManager.fontFamilyMain
                            font.pixelSize: ThemeManager.fontSizeBody
                            Layout.alignment: Qt.AlignVCenter
                        }

                        // 2. 收件人选择下拉框（任何人/盟军/观察者/玩家）
                        CustomComboBoxComponent {
                            id: recipientSelector
                            Layout.preferredWidth: 130
                            Layout.preferredHeight: 36

                            // model 项：{ label, value }；value 空=任何人，__allies__/__observers__，其余=玩家名
                            model: {
                                var list = [
                                    { "label": qsTr("任何人"), "value": "" },
                                    { "label": qsTr("盟军"), "value": "__allies__" },
                                    { "label": qsTr("观察者"), "value": "__observers__" }
                                ];
                                var slots = RoomManager.getGameSlots;
                                for (var i = 0; i < slots.length; i++) {
                                    var name = RoomManager.getPlayerName(slots[i].pid);
                                    if (name !== "" && name !== GlobalConfig.userName) {
                                        list.push({ "label": name, "value": name });
                                    }
                                }
                                return list;
                            }
                            textRole: "label"

                            onActivated: {
                                var item = model[index];
                                roomComponent.replyTarget = item ? (item.value || "") : "";
                            }

                            Connections {
                                target: roomComponent
                                function onReplyTargetChanged() {
                                    var target = roomComponent.replyTarget;
                                    for (var i = 0; i < recipientSelector.model.length; i++) {
                                        var item = recipientSelector.model[i];
                                        if ((item.value || "") === target) {
                                            recipientSelector.currentIndex = i;
                                            return;
                                        }
                                    }
                                    recipientSelector.currentIndex = 0;
                                }
                            }
                        }

                        // 3. 输入框包装层
                        Rectangle {
                            id: roomInputWrapper
                            Layout.fillWidth: true
                            Layout.preferredHeight: 40
                            color: ThemeManager.secondaryColor
                            radius: 6
                            border.width: 1
                            border.color: modalChatInput.activeFocus ? ThemeManager.accentSecondaryColor : ThemeManager.borderColor

                            TextField {
                                id: modalChatInput
                                anchors.fill: parent
                                leftPadding: 10
                                rightPadding: 10
                                placeholderText: qsTr("在此输入聊天内容...")
                                color: ThemeManager.textColor
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeBody
                                background: Item {}
                                onAccepted: sendRoomMessage()
                            }
                        }

                        // 4. 发送按钮
                        RippleButtonComponent {
                            id: modalSendBtn
                            text: qsTr("发送")
                            Layout.preferredWidth: 110
                            Layout.preferredHeight: 36
                            Layout.alignment: Qt.AlignVCenter
                            property bool canSend: modalChatInput.text.trim().length > 0
                            enabled: canSend
                            needDelayEnableClick: true
                            opacity: enabled ? 1.0 : 0.5
                            btnColor: enabled ? ThemeManager.accentColor : ThemeManager.backgroundDisabledColor
                            textColor: enabled ? ThemeManager.textColor : ThemeManager.textDisabledColor
                            borderColor: "transparent"
                            onClicked: {
                                if (canSend) {
                                    sendRoomMessage();
                                }
                            }
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 150
                                }
                            }
                            Behavior on btnColor {
                                ColorAnimation {
                                    duration: 150
                                }
                            }
                        }
                    }
                }
            }
        }

        // 游戏数据
        Item {
            id: scoreboardPopupView
            anchors.fill: parent
            visible: opacity > 0
            opacity: RoomManager.isScorePopupVisible ? 1 : 0
            scale: RoomManager.isScorePopupVisible ? 1 : 1.05
            focus: true
            z: 200

            // 0: 近卫 Tab, 1: 天灾 Tab
            property int activeTab: 0

            function close() {
                RoomManager.isScorePopupVisible = false;
                roomComponent.popAndRestoreFocus();
            }

            onVisibleChanged: {
                if (visible) {
                    roomComponent.pushFocus();
                    scoreboardPopupView.forceActiveFocus();
                    debugFocus();
                }
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 250
                }
            }

            Behavior on scale {
                NumberAnimation {
                    duration: 250
                    easing.type: Easing.OutCubic
                }
            }

            Shortcut {
                sequence: "Escape"
                context: Qt.WindowShortcut
                enabled: SettingsManager.currentMainTabIndex == 1 && RoomManager.isScorePopupVisible && scoreboardPopupView.visible
                onActivated: {
                    debugFocus();
                    if (SettingsManager.currentMainTabIndex != 1)
                        return;
                    scoreboardPopupView.close();
                }
            }

            Rectangle {
                anchors.fill: parent
                color: ThemeManager.overlayColor
            }

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                onWheel: wheel.accepted = true
                onClicked: scoreboardPopupView.close()
                onPressed: mouse.accepted = true
            }

            Rectangle {
                id: scoreboardDialogBody
                width: Math.min(Math.max(parent.width * 0.6, 700), 900)
                height: Math.min(Math.max(parent.height * 0.8, 500), 600)
                anchors.centerIn: parent
                color: ThemeManager.cardBackgroundColor
                radius: 16
                border.color: ThemeManager.borderColor
                border.width: 1
                clip: true

                layer.enabled: true
                layer.effect: DropShadow {
                    transparentBorder: true
                    radius: 24
                    samples: 17
                    color: ThemeManager.shadowColor
                }

                MouseArea {
                    anchors.fill: parent
                    onWheel: wheel.accepted = true
                    onPressed: mouse.accepted = true
                }

                Item {
                    id: scoreboardHeaderBar
                    width: parent.width
                    height: 60
                    z: 10
                    clip: true

                    Rectangle {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 1
                        anchors.rightMargin: 1
                        anchors.topMargin: 1
                        height: parent.height + scoreboardDialogBody.radius
                        radius: scoreboardDialogBody.radius - 1
                        color: ThemeManager.tertiaryColor
                    }

                    ScrollingLabelComponent {
                        anchors.fill: parent
                        anchors.leftMargin: 70
                        anchors.rightMargin: 70
                        text: qsTr("玩家游戏数据")
                        color: ThemeManager.textColor
                        font.family: ThemeManager.fontFamilyMain
                        font.pixelSize: ThemeManager.fontSizeH3
                        font.bold: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        anchors.bottom: parent.bottom
                        color: ThemeManager.borderColor
                        opacity: 0.5
                    }

                    Rectangle {
                        id: scoreboardCloseBtn
                        width: 36
                        height: 36
                        radius: 18
                        color: "transparent"
                        anchors {
                            right: parent.right
                            rightMargin: 16
                            verticalCenter: parent.verticalCenter
                        }
                        Text {
                            anchors.centerIn: parent
                            text: "×"
                            color: ThemeManager.textMutedColor
                            font.pixelSize: 30
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            hoverEnabled: true
                            onEntered: scoreboardCloseBtn.color = ThemeManager.backgroundHoverColor
                            onExited: scoreboardCloseBtn.color = "transparent"
                            onClicked: scoreboardPopupView.close()
                        }
                    }
                }

                // Tab 切换栏
                Rectangle {
                    id: scoreboardTabBar
                    width: parent.width
                    height: 50
                    color: ThemeManager.cardBackgroundColor
                    anchors.top: scoreboardHeaderBar.bottom
                    z: 9

                    Row {
                        anchors.fill: parent

                        // Tab 1: 近卫军团
                        Rectangle {
                            width: parent.width / 2
                            height: parent.height
                            color: "transparent"

                            Text {
                                anchors.centerIn: parent
                                text: qsTr("近卫军团")
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeH4
                                font.bold: true
                                color: scoreboardPopupView.activeTab === 0 ? ThemeManager.accentSecondaryColor : ThemeManager.textMutedColor
                            }

                            // 激活状态下下方的指示条
                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width * 0.4
                                height: 3
                                radius: 1.5
                                color: ThemeManager.accentSecondaryColor
                                visible: scoreboardPopupView.activeTab === 0
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: scoreboardPopupView.activeTab = 0
                            }
                        }

                        // Tab 2: 天灾军团
                        Rectangle {
                            width: parent.width / 2
                            height: parent.height
                            color: "transparent"

                            Text {
                                anchors.centerIn: parent
                                text: qsTr("天灾军团")
                                font.family: ThemeManager.fontFamilyMain
                                font.pixelSize: ThemeManager.fontSizeH4
                                font.bold: true
                                color: scoreboardPopupView.activeTab === 1 ? ThemeManager.accentColor : ThemeManager.textMutedColor
                            }

                            // 激活状态下下方的指示条
                            Rectangle {
                                anchors.bottom: parent.bottom
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width * 0.4
                                height: 3
                                radius: 1.5
                                color: ThemeManager.accentColor
                                visible: scoreboardPopupView.activeTab === 1
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: scoreboardPopupView.activeTab = 1
                            }
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 1
                        anchors.bottom: parent.bottom
                        color: ThemeManager.borderColor
                        opacity: 0.3
                    }
                }

                Flickable {
                    id: scoreboardFlickable
                    anchors {
                        top: scoreboardTabBar.bottom
                        left: parent.left
                        right: parent.right
                        bottom: parent.bottom
                        margins: 20
                    }
                    clip: true
                    contentWidth: Math.max(width, 640)
                    contentHeight: mainScrollColumn.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds

                    ScrollBar.vertical: CustomScrollBarComponent {
                        id: statsPopupScrollBar
                        policy: scoreboardFlickable.contentHeight > scoreboardFlickable.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        anchors.right: parent.right
                        anchors.rightMargin: -15
                    }

                    ColumnLayout {
                        id: mainScrollColumn
                        width: parent.width - (statsPopupScrollBar.visible ? 15 : 0)
                        spacing: 30

                        StackLayout {
                            id: tabStack
                            Layout.fillWidth: true
                            currentIndex: scoreboardPopupView.activeTab

                            ColumnLayout {
                                id: sentinelTabContent
                                Layout.fillWidth: true

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Column {
                                        id: sentinelTitlesColumn
                                        Layout.preferredWidth: 95
                                        Layout.maximumWidth: 95
                                        spacing: 8

                                        Text {
                                            text: qsTr("玩家名称")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("英雄/等级")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 64
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("物品")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 104
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("现有金钱")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("击杀/死亡/助攻")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("补兵数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("额外黄金")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("额外经验")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("购买守卫")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("拆塔数量")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("杀野数量")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("击杀英雄奖励")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("死亡累计时间")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("死亡损失金钱")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("消耗品")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("双杀次数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("三杀次数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("最高连杀数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("离开于")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("操作数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("每分钟操作数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }

                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("天梯积分")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("段位称号")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: "KDA"
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("胜率")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillHeight: true
                                        width: 1
                                        color: ThemeManager.borderMutedColor
                                        opacity: 0.3
                                        Layout.topMargin: 5
                                        Layout.bottomMargin: 5
                                    }

                                    // 近卫列表 (0~4)
                                    Repeater {
                                        model: sentinelModel
                                        delegate: Column {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 95
                                            Layout.preferredWidth: 0
                                            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                            spacing: 8
                                            opacity: model.isClosed ? 0.5 : 1.0

                                            property color sideColor: ThemeManager.accentSecondaryColor

                                            // 0. 玩家 ID
                                            ScrollingLabelComponent {
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    if (!model.isEmpty)
                                                        return model.name;
                                                    if (RoomManager.isInGame) {
                                                        return "";
                                                    }
                                                    return model.isClosed ? qsTr("已关闭") : qsTr("等待玩家加入");
                                                }
                                                color: model.isEmpty ? ThemeManager.textDisabledColor : ThemeManager.textColor
                                                font.bold: !isEmpty
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeSmall
                                                horizontalAlignment: Text.AlignHCenter
                                            }

                                            // 1. 英雄头像和等级
                                            Item {
                                                width: parent.width
                                                height: 64
                                                visible: RoomManager.isInGame
                                                Rectangle {
                                                    width: 64
                                                    height: 64
                                                    radius: 8
                                                    color: "#1E1E1E"
                                                    border.color: ThemeManager.borderColor
                                                    border.width: 1
                                                    anchors.horizontalCenter: parent.horizontalCenter
                                                    clip: true
                                                    visible: !isEmpty

                                                    Image {
                                                        anchors.fill: parent
                                                        source: {
                                                            var trig = GameManager.refreshDataTrigger;
                                                            var icon = GameManager.getHeroIconSource(slotIndex + 1);
                                                            return icon !== "" ? ("image://war3/heroIcons/" + icon + "?t=" + trig) : "";
                                                        }
                                                        fillMode: Image.PreserveAspectCrop
                                                        sourceSize: Qt.size(64, 64)
                                                    }

                                                    Rectangle {
                                                        width: 22
                                                        height: 18
                                                        radius: 3
                                                        color: "#CC000000"
                                                        anchors.bottom: parent.bottom
                                                        anchors.right: parent.right
                                                        anchors.margins: 2
                                                        Text {
                                                            anchors.centerIn: parent
                                                            text: {
                                                                var trig = GameManager.refreshDataTrigger;
                                                                return GameManager.getHeroLevel(slotIndex + 1);
                                                            }
                                                            color: "#FFFFFF"
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                        }
                                                    }
                                                }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: ""
                                                    color: ThemeManager.textDisabledColor
                                                    visible: model.isEmpty
                                                }
                                            }

                                            // 2. 物品栏
                                            Item {
                                                width: parent.width
                                                height: 104
                                                visible: RoomManager.isInGame
                                                Grid {
                                                    columns: 2
                                                    rows: 3
                                                    spacing: 4
                                                    anchors.centerIn: parent
                                                    visible: !isEmpty
                                                    Repeater {
                                                        model: 6
                                                        delegate: Rectangle {
                                                            width: 32
                                                            height: 32
                                                            color: "#141414"
                                                            border.color: ThemeManager.borderColor
                                                            border.width: 1
                                                            radius: 4
                                                            clip: true
                                                            Image {
                                                                anchors.fill: parent
                                                                anchors.margins: 1
                                                                source: {
                                                                    var trig = GameManager.refreshDataTrigger;
                                                                    var itemFileName = GameManager.getItem(slotIndex + 1, index);
                                                                    return itemFileName !== "" ? ("image://war3/items/" + itemFileName + "?t=" + trig) : "";
                                                                }
                                                                fillMode: Image.PreserveAspectFit
                                                                sourceSize: Qt.size(32, 32)
                                                                visible: source !== ""
                                                            }
                                                        }
                                                    }
                                                }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: ""
                                                    color: ThemeManager.textDisabledColor
                                                    visible: model.isEmpty
                                                }
                                            }

                                            // 3. 现有金钱
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getCurrentGold(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 4. 击杀/死亡/助攻
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : (GameManager.getKills(slotIndex + 1) + "/" + GameManager.getDeaths(slotIndex + 1) + "/" + GameManager.getAssists(slotIndex + 1));
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 5. 补兵数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : (GameManager.getLastHits(slotIndex + 1) + "/" + GameManager.getDenies(slotIndex + 1));
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 6. 额外黄金
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getExtraGold(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 7. 额外经验
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getExtraExp(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 8. 购买守卫
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getBuyWards(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 9. 拆塔数量
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getTowers(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 10. 杀野数量
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getNeutrals(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 11. 击杀英雄奖励
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getKillBounty(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 12. 死亡累计时间
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getDeathTimeFormatted(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 13. 死亡损失金钱
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getGoldLost(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 14. 消耗品
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getConsumables(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 15. 双杀次数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getDoubleKills(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 16. 三杀次数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getTripleKills(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 17. 最高连杀数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getMaxStreak(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 18. 离开于
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getLeftTimeFormatted(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 19. 操作数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getActions(slotIndex + 1);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 20. 每分钟操作数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getApm(slotIndex + 1).toFixed(3);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 21. 天梯积分
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : score
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 22. 段位称号
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : rankName
                                                color: sideColor
                                                font.bold: true
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 23. KDA
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : kda
                                                color: ThemeManager.textMutedColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 24. 胜率
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : winRate
                                                color: ThemeManager.successColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                }
                            }

                            ColumnLayout {
                                id: scourgeTabContent
                                Layout.fillWidth: true

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10

                                    Column {
                                        id: scourgeTitlesColumn
                                        Layout.preferredWidth: 95
                                        Layout.maximumWidth: 95
                                        spacing: 8

                                        Text {
                                            text: qsTr("玩家名称")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("英雄/等级")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 64
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("物品")
                                            font.family: ThemeManager.fontFamilyMain
                                            font.bold: true
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 104
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("现有金钱")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("击杀/死亡/助攻")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("补兵数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("额外黄金")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("额外经验")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("购买守卫")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("拆塔数量")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("杀野数量")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("击杀英雄奖励")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("死亡累计时间")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("死亡损失金钱")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("消耗品")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("双杀次数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("三杀次数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("最高连杀数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("离开于")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("操作数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: RoomManager.isInGame
                                            text: qsTr("每分钟操作数")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }

                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("天梯积分")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("段位称号")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: "KDA"
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                        Text {
                                            visible: !RoomManager.isInGame
                                            text: qsTr("胜率")
                                            font.family: ThemeManager.fontFamilyMain
                                            color: ThemeManager.textMutedColor
                                            font.pixelSize: ThemeManager.fontSizeBody
                                            height: 32
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }

                                    Rectangle {
                                        Layout.fillHeight: true
                                        width: 1
                                        color: ThemeManager.borderMutedColor
                                        opacity: 0.3
                                        Layout.topMargin: 5
                                        Layout.bottomMargin: 5
                                    }

                                    // 天灾列表 (6~10)
                                    Repeater {
                                        model: scourgeModel
                                        delegate: Column {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 95
                                            Layout.preferredWidth: 0
                                            Layout.alignment: Qt.AlignLeft | Qt.AlignTop
                                            spacing: 8
                                            opacity: model.isClosed ? 0.5 : 1.0

                                            property color sideColor: ThemeManager.accentColor

                                            // 0. 玩家 ID
                                            ScrollingLabelComponent {
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    if (!model.isEmpty)
                                                        return model.name;
                                                    if (RoomManager.isInGame) {
                                                        return "";
                                                    }
                                                    return model.isClosed ? qsTr("已关闭") : qsTr("等待玩家加入");
                                                }
                                                color: model.isEmpty ? ThemeManager.textDisabledColor : ThemeManager.textColor
                                                font.bold: !isEmpty
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeSmall
                                                horizontalAlignment: Text.AlignHCenter
                                            }

                                            // 1. 英雄头像和等级
                                            Item {
                                                width: parent.width
                                                height: 64
                                                visible: RoomManager.isInGame
                                                Rectangle {
                                                    width: 64
                                                    height: 64
                                                    radius: 8
                                                    color: "#1E1E1E"
                                                    border.color: ThemeManager.borderColor
                                                    border.width: 1
                                                    anchors.horizontalCenter: parent.horizontalCenter
                                                    clip: true
                                                    visible: !isEmpty

                                                    Image {
                                                        anchors.fill: parent
                                                        source: {
                                                            var trig = GameManager.refreshDataTrigger;
                                                            var icon = GameManager.getHeroIconSource(slotIndex + 2);
                                                            return icon !== "" ? ("image://war3/heroIcons/" + icon + "?t=" + trig) : "";
                                                        }
                                                        fillMode: Image.PreserveAspectCrop
                                                        sourceSize: Qt.size(64, 64)
                                                    }

                                                    Rectangle {
                                                        width: 22
                                                        height: 18
                                                        radius: 3
                                                        color: "#CC000000"
                                                        anchors.bottom: parent.bottom
                                                        anchors.right: parent.right
                                                        anchors.margins: 2
                                                        Text {
                                                            anchors.centerIn: parent
                                                            text: {
                                                                var trig = GameManager.refreshDataTrigger;
                                                                return GameManager.getHeroLevel(slotIndex + 2);
                                                            }
                                                            color: "#FFFFFF"
                                                            font.pixelSize: 10
                                                            font.bold: true
                                                        }
                                                    }
                                                }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: ""
                                                    color: ThemeManager.textDisabledColor
                                                    visible: model.isEmpty
                                                }
                                            }

                                            // 2. 物品栏 (画出 6 个格子，3行2列)
                                            Item {
                                                width: parent.width
                                                height: 104
                                                visible: RoomManager.isInGame
                                                Grid {
                                                    columns: 2
                                                    rows: 3
                                                    spacing: 4
                                                    anchors.centerIn: parent
                                                    visible: !isEmpty
                                                    Repeater {
                                                        model: 6
                                                        delegate: Rectangle {
                                                            width: 32
                                                            height: 32
                                                            color: "#141414"
                                                            border.color: ThemeManager.borderColor
                                                            border.width: 1
                                                            radius: 4
                                                            clip: true
                                                            Image {
                                                                anchors.fill: parent
                                                                anchors.margins: 1
                                                                source: {
                                                                    var trig = GameManager.refreshDataTrigger;
                                                                    var itemFileName = GameManager.getItem(slotIndex + 2, index);
                                                                    return itemFileName !== "" ? ("image://war3/items/" + itemFileName + "?t=" + trig) : "";
                                                                }
                                                                fillMode: Image.PreserveAspectFit
                                                                sourceSize: Qt.size(32, 32)
                                                                visible: source !== ""
                                                            }
                                                        }
                                                    }
                                                }
                                                Text {
                                                    anchors.centerIn: parent
                                                    text: ""
                                                    color: ThemeManager.textDisabledColor
                                                    visible: model.isEmpty
                                                }
                                            }

                                            // 3. 现有金钱
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getCurrentGold(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 4. 击杀/死亡/助攻
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : (GameManager.getKills(slotIndex + 2) + "/" + GameManager.getDeaths(slotIndex + 2) + "/" + GameManager.getAssists(slotIndex + 2));
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 5. 补兵数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : (GameManager.getLastHits(slotIndex + 2) + "/" + GameManager.getDenies(slotIndex + 2));
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 6. 额外黄金
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getExtraGold(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 7. 额外经验
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getExtraExp(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 8. 购买守卫
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getBuyWards(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 9. 拆塔数量
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getTowers(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 10. 杀野数量
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getNeutrals(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 11. 击杀英雄奖励
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getKillBounty(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 12. 死亡累计时间
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getDeathTimeFormatted(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 13. 死亡损失金钱
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getGoldLost(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 14. 消耗品
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getConsumables(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 15. 双杀次数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getDoubleKills(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 16. 三杀次数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getTripleKills(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 17. 最高连杀数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getMaxStreak(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 18. 离开于
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getLeftTimeFormatted(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 19. 操作数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getActions(slotIndex + 2);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 20. 每分钟操作数
                                            Text {
                                                visible: RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: {
                                                    var trig = GameManager.refreshDataTrigger;
                                                    return model.isEmpty ? "" : GameManager.getApm(slotIndex + 2).toFixed(3);
                                                }
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 21. 天梯积分
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : score
                                                color: ThemeManager.textColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 22. 段位称号
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : rankName
                                                color: sideColor
                                                font.bold: true
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 23. KDA
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : kda
                                                color: ThemeManager.textMutedColor
                                                font.family: ThemeManager.fontFamilyTime
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }

                                            // 24. 胜率
                                            Text {
                                                visible: !RoomManager.isInGame
                                                width: parent.width
                                                height: 32
                                                text: model.isEmpty ? "" : winRate
                                                color: ThemeManager.successColor
                                                font.family: ThemeManager.fontFamilyMain
                                                font.pixelSize: ThemeManager.fontSizeBody
                                                horizontalAlignment: Text.AlignHCenter
                                                verticalAlignment: Text.AlignVCenter
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 2. 玩家槽位组件
    component PlayerSlot: Rectangle {
        id: slotRoot
        property int slotIndex: -1
        property string playerName: ""
        property bool isEmpty: true
        property bool isClosed: false
        property bool isComputer: false
        property bool isHost: false
        property bool isReady: false
        property int countdown: 10
        property color sideColor: ThemeManager.accentColor
        property bool isRightSide: false

        // 数据属性
        property string score: ""
        property string rankName: ""
        property string kda: ""
        property string winRate: ""
        property string escapeRate: ""
        property string ping: ""

        width: 300
        height: 50
        radius: 6
        color: {
            if (isClosed)
                return ThemeManager.backgroundDisabledColor;
            if (dropArea.containsDrag)
                return ThemeManager.alpha(sideColor, 0.2);
            if (slotMouse.containsMouse)
                return ThemeManager.backgroundHoverColor;
            return ThemeManager.currentTheme === "dark" ? Qt.rgba(0.05, 0.07, 0.10, 0.90) : Qt.darker(ThemeManager.cardBackgroundColor, 1.06);
        }
        border.width: (slotRoot.isHost || dropArea.containsDrag || !slotRoot.isEmpty) ? 1 : 0
        border.color: {
            if (slotRoot.isClosed)
                return ThemeManager.borderDisabledColor;
            if (dropArea.containsDrag)
                return ThemeManager.accentSecondaryColor;
            if (slotRoot.isHost)
                return sideColor;
            return ThemeManager.borderMutedColor;
        }
        opacity: slotRoot.isClosed ? 0.6 : 1.0

        DropArea {
            id: dropArea
            anchors.fill: parent
            keys: ["player_slot"]
            enabled: !slotRoot.isComputer

            onDropped: drag => {
                if (slotRoot.isComputer)
                    return;
                var fromIndex = drag.source.slotIndex + 1;
                var toIndex = slotRoot.slotIndex + 1;

                if (fromIndex === toIndex)
                    return;
                var canDrop = false;
                if (RoomManager.isOnHost) {
                    canDrop = true;
                } else {
                    if (slotRoot.isEmpty && drag.source.playerName === GlobalConfig.userName) {
                        canDrop = true;
                    }
                }

                if (canDrop) {
                    console.log("🤝 触发交换指令: /swap " + fromIndex + " " + toIndex);

                    // 根据当前身份动态描述来源
                    var sourceDesc = RoomManager.isOnHost ? "Host Drag And Drop Slot Swap" : "Player Drag And Drop To Empty Slot";

                    NetworkManager.handleChatCommand("/swap " + fromIndex + " " + toIndex, GlobalConfig.userName, sourceDesc);
                }
            }
        }

        MouseArea {
            id: slotMouse
            anchors.fill: parent
            hoverEnabled: true
            drag.threshold: 10
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            enabled: (!slotRoot.isComputer || RoomManager.isOnHost) && (!slotRoot.isClosed || RoomManager.isOnHost)

            cursorShape: {
                if (RoomManager.isOnHost)
                    return slotRoot.isEmpty ? Qt.ArrowCursor : Qt.SizeAllCursor;
                return slotRoot.playerName === GlobalConfig.userName ? Qt.SizeAllCursor : Qt.ArrowCursor;
            }

            onClicked: mouse => {
                if (mouse.button === Qt.RightButton) {
                    roomComponent.openSlotActionMenu({
                                                        "slotIndex": slotRoot.slotIndex,
                                                        "playerName": slotRoot.playerName,
                                                        "isEmpty": slotRoot.isEmpty,
                                                        "isClosed": slotRoot.isClosed,
                                                        "isComputer": slotRoot.isComputer,
                                                        "isHost": slotRoot.isHost,
                                                        "score": slotRoot.score,
                                                        "rankName": slotRoot.rankName,
                                                        "kda": slotRoot.kda,
                                                        "winRate": slotRoot.winRate,
                                                        "escapeRate": slotRoot.escapeRate,
                                                        "inGame": false
                                                    }, slotRoot, mouse.x, mouse.y);
                }
            }

            onDoubleClicked: {
                console.log("检测到双击换位，目标索引: " + (slotRoot.slotIndex + 1));
                if (slotRoot.isEmpty || RoomManager.isOnHost) {
                    RoomManager.requestSwapToSlot(slotIndex + 1);
                    if (typeof clickAnimation !== "undefined")
                        clickAnimation.start();
                }
            }

            onPressed: {
                if (slotRoot.isClosed)
                    return;
                if (mouse.button === Qt.LeftButton) {
                    var canDrag = RoomManager.isOnHost ? !slotRoot.isEmpty : (playerName === GlobalConfig.userName);

                    if (canDrag) {
                        console.log("开始拖拽，目标: " + playerName);

                        var globalPos = slotRoot.mapToItem(lobbyView, 0, 0);

                        dragProxy.parent = lobbyView;
                        dragProxy.x = globalPos.x;
                        dragProxy.y = globalPos.y;

                        slotMouse.drag.target = dragProxy;
                    } else {
                        slotMouse.drag.target = null;
                    }

                    mouse.accepted = true;
                }
            }

            onReleased: {
                if (slotMouse.drag.target !== null) {
                    dragProxy.Drag.drop();

                    dragProxy.parent = slotRoot;
                    dragProxy.x = 0;
                    dragProxy.y = 0;
                    slotMouse.drag.target = null;
                }
            }
        }

        Rectangle {
            id: dragProxy
            width: slotRoot.width
            height: slotRoot.height
            color: slotRoot.color
            radius: slotRoot.radius
            border.color: ThemeManager.accentColor
            border.width: 1
            opacity: 0.7
            visible: slotMouse.drag.active
            z: 200

            property real startX: 0
            property real startY: 0
            property int slotIndex: slotRoot.slotIndex
            property string playerName: slotRoot.playerName

            Text {
                anchors.centerIn: parent
                text: slotRoot.playerName
                color: ThemeManager.textColor
                font.bold: true
            }

            Drag.active: slotMouse.drag.active
            Drag.keys: ["player_slot"]
            Drag.hotSpot.x: width / 2
            Drag.hotSpot.y: height / 2
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 6
            layoutDirection: slotRoot.isRightSide ? Qt.RightToLeft : Qt.LeftToRight
            spacing: 10
            opacity: slotMouse.drag.active ? 0.3 : 1.0

            // 1. 头像区
            Rectangle {
                id: avatarBox
                width: 34
                height: 34
                radius: 17
                color: slotRoot.isEmpty ? ThemeManager.tertiaryColor : ThemeManager.extraTertiaryColor
                Layout.alignment: Qt.AlignVCenter

                Text {
                    anchors.centerIn: parent
                    text: slotRoot.isClosed ? "🚫" : (slotRoot.isHost ? "👑" : "")
                    font.pixelSize: 16
                }
            }

            // 2. 文字内容区
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // --- 第一行：玩家ID + 准备状态 ---
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 24
                    layoutDirection: slotRoot.isRightSide ? Qt.RightToLeft : Qt.LeftToRight

                    ScrollingLabelComponent {
                        id: nameLabel
                        Layout.fillWidth: true
                        text: slotRoot.isClosed ? qsTr("已关闭") : (slotRoot.playerName !== "" ? slotRoot.playerName : (slotRoot.isEmpty ? qsTr("等待玩家加入") : ""))
                        font {
                            family: ThemeManager.fontFamilyMain
                            pixelSize: ThemeManager.fontSizeSmall
                            bold: !slotRoot.isEmpty && !slotRoot.isClosed
                        }
                        color: slotRoot.isClosed ? ThemeManager.textDisabledColor : (slotRoot.isEmpty ? ThemeManager.textMutedColor : ThemeManager.textColor)
                        horizontalAlignment: slotRoot.isRightSide ? Text.AlignRight : Text.AlignLeft
                    }

                    // 准备状态
                    Row {
                        spacing: 4
                        visible: !slotRoot.isEmpty && !slotRoot.isClosed && !slotRoot.isComputer && !slotRoot.isHost
                        layoutDirection: slotRoot.isRightSide ? Qt.RightToLeft : Qt.LeftToRight

                        Text {
                            text: "(" + countdown + "s)"
                            color: ThemeManager.errorColor
                            font.pixelSize: ThemeManager.fontSizeBody
                            visible: !slotRoot.isReady
                            verticalAlignment: Text.AlignVCenter
                        }

                        Text {
                            text: slotRoot.isReady ? qsTr("已准备") : qsTr("未准备")
                            color: slotRoot.isReady ? ThemeManager.successColor : ThemeManager.textDisabledColor
                            font.pixelSize: ThemeManager.fontSizeBody
                            font.bold: slotRoot.isReady
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }

                // --- 第二行：玩家数据统计 + Ping ---
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 18
                    layoutDirection: slotRoot.isRightSide ? Qt.RightToLeft : Qt.LeftToRight
                    visible: !slotRoot.isEmpty && !slotRoot.isClosed && !slotRoot.isComputer

                    // 1. 战绩信息块（单击跳转战绩页）
                    // MouseArea 不能放进 Row 里用 anchors.fill（Row 会失效：「Cannot specify ... anchors for items inside Row」），
                    // 外面包一层 Item，Row 和 MouseArea 并列
                    Item {
                        z: 20
                        implicitWidth: slotStatsRow.implicitWidth
                        implicitHeight: slotStatsRow.implicitHeight
                        Layout.preferredWidth: implicitWidth
                        Layout.preferredHeight: implicitHeight

                        Row {
                            id: slotStatsRow
                            spacing: 4
                            layoutDirection: slotRoot.isRightSide ? Qt.RightToLeft : Qt.LeftToRight

                            Text {
                                text: slotRoot.score
                                color: ThemeManager.textColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                                font.family: ThemeManager.fontFamilyTime
                            }
                            Text {
                                text: "|"
                                color: ThemeManager.borderMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: slotRoot.rankName
                                color: ThemeManager.accentColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                                font.bold: true
                            }
                            Text {
                                text: "|"
                                color: ThemeManager.borderMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: "KDA " + slotRoot.kda
                                color: ThemeManager.textMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: "|"
                                color: ThemeManager.borderMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: slotRoot.winRate
                                color: ThemeManager.successColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: "|"
                                color: ThemeManager.borderMutedColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                            Text {
                                text: slotRoot.escapeRate
                                color: ThemeManager.errorColor
                                font.pixelSize: ThemeManager.fontSizeSmall
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            z: 21
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            acceptedButtons: Qt.LeftButton
                            enabled: !slotRoot.isEmpty && !slotRoot.isClosed && !slotRoot.isComputer
                                     && slotRoot.playerName !== ""
                                     && slotRoot.playerName !== qsTr("正在获取...")
                            onClicked: {
                                RoomManager.viewPlayerStats(slotRoot.playerName);
                            }
                        }
                    }

                    // 2. 弹簧
                    Item {
                        Layout.fillWidth: true
                    }

                    // 3. Ping显示
                    Text {
                        text: slotRoot.ping
                        color: ThemeManager.successColor
                        font.pixelSize: ThemeManager.fontSizeSmall
                        opacity: 0.8
                        horizontalAlignment: slotRoot.isRightSide ? Text.AlignLeft : Text.AlignRight
                    }
                }
            }
        }
    }

    component GamePlayerLiveSlot: Rectangle {
        id: liveSlotRoot
        property int teamSide: 0 // 0: 近卫, 1: 天灾
        property int playerSlotIndex: -1
        property string playerName: ""
        property bool isEmptySlot: false
        property bool isSlotClosed: false
        property bool isComputer: false
        property bool isHost: false
        property string score: ""
        property string rankName: ""
        property string kda: ""
        property string winRate: ""
        property string escapeRate: ""

        readonly property int heroIndex: teamSide === 0 ? playerSlotIndex + 1 : playerSlotIndex + 2

        Layout.fillWidth: true
        Layout.preferredHeight: 78
        radius: 6
        color: {
            if (isEmptySlot)
                return ThemeManager.alpha(ThemeManager.tertiaryColor, 0.1);
            if (liveSlotMouse.containsMouse)
                return ThemeManager.alpha(ThemeManager.secondaryColor, 0.55);
            return ThemeManager.alpha(ThemeManager.secondaryColor, 0.35);
        }
        border.color: isEmptySlot ? ThemeManager.alpha(ThemeManager.borderMutedColor, 0.2) : ThemeManager.alpha(teamSide === 0 ? ThemeManager.accentSecondaryColor : ThemeManager.accentColor, 0.25)
        border.width: 1

        MouseArea {
            id: liveSlotMouse
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: (!isEmptySlot && !isSlotClosed && !isComputer) ? Qt.PointingHandCursor : Qt.ArrowCursor
            enabled: !isEmptySlot && !isSlotClosed && !isComputer
            onClicked: mouse => {
                if (mouse.button !== Qt.RightButton)
                    return;
                roomComponent.openSlotActionMenu({
                                                    "slotIndex": liveSlotRoot.playerSlotIndex,
                                                    "playerName": liveSlotRoot.playerName,
                                                    "isEmpty": liveSlotRoot.isEmptySlot,
                                                    "isClosed": liveSlotRoot.isSlotClosed,
                                                    "isComputer": liveSlotRoot.isComputer,
                                                    "isHost": liveSlotRoot.isHost,
                                                    "score": liveSlotRoot.score,
                                                    "rankName": liveSlotRoot.rankName,
                                                    "kda": liveSlotRoot.kda,
                                                    "winRate": liveSlotRoot.winRate,
                                                    "escapeRate": liveSlotRoot.escapeRate,
                                                    "inGame": true
                                                }, liveSlotRoot, mouse.x, mouse.y);
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.margins: 6
            layoutDirection: teamSide === 1 ? Qt.RightToLeft : Qt.LeftToRight
            spacing: 10
            visible: !isEmptySlot

            // 1. 英雄头像
            Rectangle {
                width: 54
                height: 54
                radius: 4
                clip: true
                color: "#000"
                Layout.alignment: Qt.AlignVCenter
                border.width: liveSlotMouse.containsMouse ? 1 : 0
                border.color: ThemeManager.accentColor
                Image {
                    anchors.fill: parent
                    source: {
                        var trig = GameManager.refreshDataTrigger;
                        var icon = GameManager.getHeroIconSource(heroIndex);
                        return icon !== "" ? "image://war3/heroIcons/" + icon + "?t=" + trig : "";
                    }
                    fillMode: Image.PreserveAspectCrop
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.right: parent.right
                    width: 20
                    height: 15
                    color: ThemeManager.alpha(ThemeManager.primaryColor, 0.8)
                    radius: 2
                    Text {
                        anchors.centerIn: parent
                        text: GameManager.getHeroLevel(heroIndex)
                        color: ThemeManager.textHoverColor
                    }
                }
            }

            // 2. 名字与 KDA
            ColumnLayout {
                spacing: 0
                Layout.preferredWidth: 200
                Layout.alignment: teamSide === 1 ? Qt.AlignRight : Qt.AlignLeft

                Text {
                    text: playerName
                    color: ThemeManager.textColor
                    font {
                        pixelSize: ThemeManager.fontSizeBody
                        bold: true
                        family: ThemeManager.fontFamilyMain
                    }
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                    horizontalAlignment: teamSide === 1 ? Text.AlignRight : Text.AlignLeft
                    Layout.alignment: teamSide === 1 ? Qt.AlignRight : Qt.AlignLeft
                }

                Text {
                    text: {
                        var trig = GameManager.refreshDataTrigger;
                        return GameManager.getKills(heroIndex) + " | " + GameManager.getDeaths(heroIndex) + " | " + GameManager.getAssists(heroIndex);
                    }

                    color: teamSide === 0 ? ThemeManager.accentSecondaryColor : ThemeManager.accentColor

                    font {
                        pixelSize: 13
                        family: ThemeManager.fontFamilyTime
                        bold: true
                    }

                    Layout.fillWidth: true
                    horizontalAlignment: teamSide === 1 ? Text.AlignRight : Text.AlignLeft
                    Layout.alignment: teamSide === 1 ? Qt.AlignRight : Qt.AlignLeft
                    opacity: 0.9
                }
            }

            Item {
                Layout.fillWidth: true
            }

            // 3. 装备栏
            Grid {
                columns: 2
                rows: 3
                rowSpacing: 1
                columnSpacing: 1
                Layout.alignment: Qt.AlignVCenter

                Repeater {
                    model: 6
                    Rectangle {
                        width: 26
                        height: 21
                        color: ThemeManager.tertiaryColor
                        radius: 2
                        border.width: 1
                        border.color: ThemeManager.borderColor
                        Image {
                            anchors.fill: parent
                            anchors.margins: 1
                            source: {
                                var trig = GameManager.refreshDataTrigger;
                                var item = GameManager.getItem(heroIndex, index);
                                return item !== "" ? "image://war3/items/" + item + "?t=" + trig : "";
                            }
                            fillMode: Image.PreserveAspectFit
                        }
                    }
                }
            }
        }

        Text {
            anchors.centerIn: parent
            text: {
                var trig = GameManager.refreshDataTrigger;
                if (!isEmptySlot)
                    return model.name;
                if (RoomManager.isInGame) {
                    return "";
                }
                return isSlotClosed ? qsTr("已关闭") : qsTr("等待玩家加入");
            }
            color: ThemeManager.textDisabledColor
            font.pixelSize: ThemeManager.fontSizeSmall
            visible: isEmptySlot
            opacity: 0.5
        }
    }

    // --- 子组件：玩家选人槽位 ---
    component GamePlayerPickSlot: Column {
        id: gamePlayerPickSlot
        property int slotIndex: 0
        property bool isSentinelTeam: true
        readonly property bool isSdMode: (RoomManager.effectiveMode || "").toUpperCase().indexOf("SD") !== -1
        readonly property bool canShowSdRandomCandidates: {
            var trigger = GameManager.randomHeroStateTrigger;
            if (!isSdMode)
                return false;
            if (roomComponent.showOpponentSdRandomHeroes)
                return true;
            if (isEmptySlot || isSlotClosed)
                return false;

            var localSlot = GameManager.localPlayerSlot;
            if (localSlot < 1)
                return false;
            var localIsSentinel = localSlot >= 1 && localSlot <= 5;
            var localIsScourge = localSlot >= 7 && localSlot <= 11;
            return (isSentinelTeam && localIsSentinel) || (!isSentinelTeam && localIsScourge);
        }
        property int warcraftPlayerIndex: -1
        property color teamColor: ThemeManager.textColor
        property bool isEmptySlot: true
        property bool isSlotClosed: false
        property bool isTurnActive: false
        property string playerName: ""
        onIsTurnActiveChanged: {
            if (isTurnActive) {
                console.log("✨ [UI动画] 槽位", slotIndex, "开始闪烁 (Player:", playerName, ")");
            }
        }
        // 相应调大父容器宽度以适应 64 尺寸的头像
        spacing: 2
        width: 72

        Rectangle {
            id: avatarRect
            width: 64
            height: 64
            radius: ThemeManager.borderRadiusMd
            color: ThemeManager.secondaryColor
            border.color: isTurnActive ? teamColor : (pickedHeroImg.status === Image.Ready ? teamColor : ThemeManager.borderMutedColor)
            border.width: isTurnActive ? 3 : 2
            anchors.horizontalCenter: parent.horizontalCenter
            clip: true

            HoverHandler {
                id: avatarHoverHandler
                acceptedDevices: PointerDevice.Mouse
            }

            SequentialAnimation {
                id: blinkAnim
                running: isTurnActive
                loops: Animation.Infinite
                NumberAnimation {
                    target: avatarRect
                    property: "opacity"
                    from: 1.0
                    to: 0.2
                    duration: 600
                    easing.type: Easing.InOutQuad
                }
                NumberAnimation {
                    target: avatarRect
                    property: "opacity"
                    to: 1.0
                    duration: 600
                    easing.type: Easing.InOutQuad
                }
                onRunningChanged: {
                    if (!running)
                        avatarRect.opacity = 1.0;
                }
            }

            Image {
                id: pickedHeroImg
                anchors.fill: parent
                anchors.margins: 2
                source: {
                    var trig = GameManager.refreshDataTrigger;
                    var icon = GameManager.getHeroIconSource(slotIndex);
                    return icon !== "" ? "image://war3/heroIcons/" + icon + "?t=" + trig : "";
                }
                fillMode: Image.PreserveAspectCrop
            }

            Text {
                visible: pickedHeroImg.status !== Image.Ready
                anchors.centerIn: parent
                text: "?"
                color: ThemeManager.textDisabledColor
                font {
                    family: ThemeManager.fontFamilyMain
                    pixelSize: ThemeManager.fontSizeH1
                    bold: true
                }
            }

            MouseArea {
                anchors.fill: parent
                enabled: gamePlayerPickSlot.isSdMode
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    heroPickView.sdDrawersExpanded = !heroPickView.sdDrawersExpanded;
                }
            }
        }

        SDRandomHeroComponent {
            slotIndex: gamePlayerPickSlot.slotIndex
            isSentinelTeam: gamePlayerPickSlot.isSentinelTeam
            expanded: heroPickView.sdDrawersExpanded
            viewActive: roomComponent.visible && SettingsManager.currentMainTabIndex === 1 && RoomManager.isInGame && gamePlayerPickSlot.isSdMode && heroPickView.visible && heroPickView.opacity > 0
            gateDetails: "room=" + roomComponent.visible + ",tab=" + SettingsManager.currentMainTabIndex + ",inGame=" + RoomManager.isInGame + ",mode=" + RoomManager.selectedMode + ",sdMode=" + gamePlayerPickSlot.isSdMode + ",pickVisible=" + heroPickView.visible + ",pickOpacityPositive=" + (heroPickView.opacity > 0) + ",showOpponents=" + roomComponent.showOpponentSdRandomHeroes + ",empty=" + gamePlayerPickSlot.isEmptySlot + ",closed=" + gamePlayerPickSlot.isSlotClosed
            enabledForSlot: gamePlayerPickSlot.canShowSdRandomCandidates
            selectable: gamePlayerPickSlot.warcraftPlayerIndex === heroPickView.localPlayerWarcraftIndex && heroPoolArea.heroSelectionEnabled
            teamColor: gamePlayerPickSlot.teamColor
            playerIndex: gamePlayerPickSlot.warcraftPlayerIndex
            onHeroChosen: {
                GameManager.setPreviewHeroIndex(heroIndex);
                heroPickView.isCurrentHeroValid = imageReady;
                NetworkManager.sendHeroPickPreview(heroIndex);
            }
            onHeroImageReady: {
                if (heroIndex === heroPickView.localPickedHeroId)
                    heroPickView.isCurrentHeroValid = true;
            }
            onCloseRequested: heroPickView.sdDrawersExpanded = false
        }

        ScrollingLabelComponent {
            width: parent.width
            text: {
                var trig = GameManager.refreshDataTrigger;

                if (!isEmptySlot) {
                    // 1. 如果 model.name 是有效名字，直接显示
                    if (model.name && model.name !== qsTr("正在获取...")) {
                        return model.name;
                    }
                    // 2. 如果 model.name 卡在"正在获取..."，尝试从 GameManager 兜底获取
                    if (typeof GameManager.getPlayerName === "function") {
                        var memName = GameManager.getPlayerName(slotIndex);
                        if (memName && memName !== "")
                            return memName;
                    }
                    // 3. 兜底显示
                    return model.name;
                }

                if (RoomManager.isInGame) {
                    return "";
                }
                return isSlotClosed ? qsTr("已关闭") : qsTr("等待玩家加入");
            }
            color: pickedHeroImg.status === Image.Ready ? ThemeManager.textColor : ThemeManager.textMutedColor
            font.family: ThemeManager.fontFamilyMain
            font.pixelSize: ThemeManager.fontSizeSmall
            horizontalAlignment: Text.AlignHCenter
        }
    }

    component CmDraftHeroSlot: Column {
        id: cmDraftHeroSlot
        property int teamIndex: 1
        property int slotIndex: 0
        property bool isBanSlot: false
        property real cellWidth: 60
        readonly property real iconSize: Math.max(32, Math.min(52, cellWidth - 4))
        readonly property int heroIndex: {
            var trigger = GameManager.cmDraftUiTrigger;
            var count = isBanSlot ? GameManager.getCmBanHeroCount(teamIndex) : GameManager.getCmPickHeroCount(teamIndex);
            if (slotIndex >= count)
                return -1;
            return isBanSlot ? GameManager.getCmBanHeroIndex(teamIndex, slotIndex) : GameManager.getCmPickHeroIndex(teamIndex, slotIndex);
        }
        readonly property bool isCurrentActionSlot: {
            var trigger = GameManager.cmDraftUiTrigger;
            var phase = GameManager.getCmDraftPhase();
            var activeTeam = GameManager.getCmDraftTurnState();
            var count = isBanSlot ? GameManager.getCmBanHeroCount(teamIndex) : GameManager.getCmPickHeroCount(teamIndex);
            return activeTeam === teamIndex && ((isBanSlot && phase === 1) || (!isBanSlot && phase === 2)) && slotIndex === count && slotIndex < GameManager.maxCmDraftSide;
        }
        property bool actionSlotBlinkOn: false
        Timer {
            interval: 400
            repeat: true
            running: cmDraftHeroSlot.isCurrentActionSlot
            onTriggered: cmDraftHeroSlot.actionSlotBlinkOn = !cmDraftHeroSlot.actionSlotBlinkOn
        }
        readonly property string heroIconPath: {
            var trigger = GameManager.heroIconUpdatedTrigger;
            return heroIndex >= 0 ? GameManager.getAllHeroIconSource(heroIndex) : "";
        }

        readonly property bool isBanPassSlot: isBanSlot && heroIndex === 0

        width: cellWidth
        spacing: 1

        Rectangle {
            id: cmDraftHeroIcon
            width: iconSize
            height: iconSize
            anchors.horizontalCenter: parent.horizontalCenter
            radius: ThemeManager.borderRadiusSm
            color: ThemeManager.secondaryColor
            border.width: cmDraftHeroSlot.isCurrentActionSlot ? 3 : 1
            border.color: cmDraftHeroSlot.isCurrentActionSlot ? ThemeManager.errorColor : (heroIndex < 0 ? ThemeManager.borderMutedColor : (isBanSlot ? ThemeManager.errorColor : ThemeManager.successColor))
            opacity: (cmDraftHeroSlot.isCurrentActionSlot && cmDraftHeroSlot.actionSlotBlinkOn ? 0.35 : 1.0) * (isBanSlot && heroIndex >= 0 ? 0.68 : 1.0)
            Behavior on opacity {
                NumberAnimation {
                    duration: 180
                }
            }
            clip: true

            Image {
                anchors.fill: parent
                anchors.margins: 1
                visible: heroIndex >= 0 && !cmDraftHeroSlot.isBanPassSlot && heroIconPath !== ""
                source: visible ? "image://war3/heroIcons/" + heroIconPath + "?t=" + GameManager.heroIconUpdatedTrigger : ""
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
            }

            Text {
                anchors.centerIn: parent
                visible: heroIndex < 0 || heroIconPath === ""
                text: heroIndex >= 0 && !cmDraftHeroSlot.isBanPassSlot ? "?" : "·"
                color: ThemeManager.textDisabledColor
                font {
                    family: ThemeManager.fontFamilyMain
                    pixelSize: ThemeManager.fontSizeBody
                    bold: true
                }
            }

            Text {
                anchors.centerIn: parent
                visible: isBanSlot && heroIndex >= 0
                text: "×"
                color: ThemeManager.errorColor
                font {
                    family: ThemeManager.fontFamilyMain
                    pixelSize: 30
                    bold: true
                }
            }
        }

        Text {
            width: parent.width
            height: 14
            visible: heroIndex >= 0 || cmDraftHeroSlot.isCurrentActionSlot
            text: cmDraftHeroSlot.isBanPassSlot ? qsTr("放弃禁用") : (heroIndex >= 0 ? GameManager.getHeroName(heroIndex) : "")
            color: ThemeManager.textMutedColor
            font {
                family: ThemeManager.fontFamilyMain
                pixelSize: 8
            }
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }

    component CmDraftTeamPanel: Row {
        id: cmDraftTeamPanel
        property int teamIndex: 1
        property string teamName: ""
        property color teamColor: ThemeManager.textColor
        Layout.fillWidth: true
        Layout.preferredWidth: 300
        readonly property real heroSlotCellWidth: Math.max(36, Math.min(60, (width - 81) / Math.max(1, GameManager.maxCmDraftSide)))
        spacing: 2

        Text {
            width: cmDraftTeamPanel.teamIndex === 1 ? 42 : 0
            height: 140
            visible: cmDraftTeamPanel.teamIndex === 1
            text: cmDraftTeamPanel.teamName
            color: cmDraftTeamPanel.teamColor
            font {
                family: ThemeManager.fontFamilyMain
                pixelSize: ThemeManager.fontSizeSmall
                bold: true
            }
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }

        Column {
            width: Math.max(0, parent.width - 44)
            spacing: 1

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 1
                Text {
                    width: cmDraftTeamPanel.teamIndex === 1 ? 32 : 0
                    height: 68
                    visible: cmDraftTeamPanel.teamIndex === 1
                    text: qsTr("禁用")
                    color: ThemeManager.textMutedColor
                    font {
                        family: ThemeManager.fontFamilyMain
                        pixelSize: 9
                    }
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
                Repeater {
                    model: GameManager.maxCmDraftSide
                    delegate: CmDraftHeroSlot {
                        teamIndex: cmDraftTeamPanel.teamIndex
                        slotIndex: index
                        isBanSlot: true
                        cellWidth: cmDraftTeamPanel.heroSlotCellWidth
                    }
                }
                Text {
                    width: cmDraftTeamPanel.teamIndex === 2 ? 32 : 0
                    height: 68
                    visible: cmDraftTeamPanel.teamIndex === 2
                    text: qsTr("禁用")
                    color: ThemeManager.textMutedColor
                    font {
                        family: ThemeManager.fontFamilyMain
                        pixelSize: 9
                    }
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 1
                Text {
                    width: cmDraftTeamPanel.teamIndex === 1 ? 32 : 0
                    height: 48
                    visible: cmDraftTeamPanel.teamIndex === 1
                    text: qsTr("选择")
                    color: ThemeManager.textMutedColor
                    font {
                        family: ThemeManager.fontFamilyMain
                        pixelSize: 9
                    }
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
                Repeater {
                    model: GameManager.maxCmDraftSide
                    delegate: CmDraftHeroSlot {
                        teamIndex: cmDraftTeamPanel.teamIndex
                        slotIndex: index
                        isBanSlot: false
                        cellWidth: cmDraftTeamPanel.heroSlotCellWidth
                    }
                }
                Text {
                    width: cmDraftTeamPanel.teamIndex === 2 ? 32 : 0
                    height: 48
                    visible: cmDraftTeamPanel.teamIndex === 2
                    text: qsTr("选择")
                    color: ThemeManager.textMutedColor
                    font {
                        family: ThemeManager.fontFamilyMain
                        pixelSize: 9
                    }
                    verticalAlignment: Text.AlignVCenter
                    horizontalAlignment: Text.AlignHCenter
                }
            }
        }

        Text {
            width: cmDraftTeamPanel.teamIndex === 2 ? 42 : 0
            height: 140
            visible: cmDraftTeamPanel.teamIndex === 2
            text: cmDraftTeamPanel.teamName
            color: cmDraftTeamPanel.teamColor
            font {
                family: ThemeManager.fontFamilyMain
                pixelSize: ThemeManager.fontSizeSmall
                bold: true
            }
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }

    // --- 子组件：属性切换 Tab ---
    component AttributeTabButton: Rectangle {
        property int targetAttribute: 0
        property string label: ""
        property color attrColor: ThemeManager.accentColor
        width: 100
        height: 32
        radius: ThemeManager.borderRadiusSm
        color: heroPickView.selectedAttributeFilter === targetAttribute ? ThemeManager.alpha(attrColor, 0.3) : ThemeManager.secondaryColor
        border.color: heroPickView.selectedAttributeFilter === targetAttribute ? attrColor : ThemeManager.borderMutedColor
        border.width: 1
        Text {
            anchors.centerIn: parent
            text: label
            color: heroPickView.selectedAttributeFilter === targetAttribute ? ThemeManager.textColor : ThemeManager.textMutedColor
            font {
                family: ThemeManager.fontFamilyMain
                bold: true
                pixelSize: ThemeManager.fontSizeSmall
            }
        }
        MouseArea {
            anchors.fill: parent
            onClicked: heroPickView.selectedAttributeFilter = (heroPickView.selectedAttributeFilter === targetAttribute ? 0 : targetAttribute)
        }
    }

    component HeroAttributeColumn: Flickable {
        id: columnRoot
        contentHeight: flowLayout.height + 20
        property int attributeType: 1
        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        Component.onCompleted: {
            var attrName = attributeType === 1 ? "力量" : (attributeType === 2 ? "敏捷" : "智力");
            console.log("📊 [英雄池] 加载属性列: " + attrName + " | effectiveMode=" + RoomManager.effectiveMode + " | isNmMode=" + heroPickView.isNmMode + " | localPlayerTeam=" + heroPickView.localPlayerTeam);
        }

        Flow {
            id: flowLayout
            x: 10
            y: 10
            width: parent.width - 20
            spacing: 10

            Repeater {
                model: GameManager.maxDota83Hero
                delegate: Item {
                    id: heroDelegate
                    readonly property int heroIndex: index + 1
                    readonly property int heroAttribute: GameManager.getHeroAttribute(heroIndex)
                    readonly property int heroTeam: {
                        var poolTrig = GameManager.nmTeamHeroPoolTrigger;
                        return GameManager.getHeroTeam(heroIndex);
                    }
                    readonly property string heroPoolMode: (RoomManager.effectiveMode || "").trim().toUpperCase()
                    readonly property bool isAPMode: heroPoolMode === "AP" || heroPoolMode.indexOf("AP") === 0
                    readonly property bool isNMMode: heroPoolMode === "NM" || heroPoolMode.indexOf("NM") === 0
                    readonly property bool isCMMode: heroPoolMode === "CM" || heroPoolMode.indexOf("CM") === 0
                    readonly property bool isRDMode: heroPoolMode === "RD" || heroPoolMode.indexOf("RD") === 0
                    readonly property bool isSDMode: heroPoolMode === "SD" || heroPoolMode.indexOf("SD") === 0
                    readonly property bool isInLocalSdPool: {
                        var trigger = GameManager.randomHeroStateTrigger;
                        return isSDMode && heroPickView.isHeroInSdCandidatePool(heroIndex, true);
                    }
                    readonly property bool isInAnySdPool: {
                        var trigger = GameManager.randomHeroStateTrigger;
                        return isSDMode && heroPickView.isHeroInSdCandidatePool(heroIndex, false);
                    }
                    readonly property bool isNmTeamAllowed: {
                        var teamTrig = heroPickView.localPlayerTeam;
                        var poolTrig = GameManager.nmTeamHeroPoolTrigger;
                        if (!isNMMode)
                            return true;
                        return heroPickView.isHeroAllowedForLocalTeam(heroIndex);
                    }

                    // 与 RD 相同：只保留池内英雄为可选/可见
                    readonly property bool isInRandomPoolHero: {
                        var trig1 = GameManager.refreshDataTrigger;
                        var trig2 = GameManager.heroPoolRandomTrigger;
                        var nmTrig = GameManager.nmTeamHeroPoolTrigger;
                        var teamTrig = heroPickView.localPlayerTeam;
                        if (isSDMode)
                            return isInLocalSdPool;
                        if (isNMMode)
                            return isNmTeamAllowed;
                        if (isAPMode)
                            return true;
                        if (isCMMode)
                            return true;
                        if (!isRDMode)
                            return true;
                        return GameManager.isHeroInRandomPool(heroIndex);
                    }

                    readonly property bool isHeroVisibleInPool: {
                        if (heroAttribute !== columnRoot.attributeType)
                            return false;
                        // NM：只渲染本阵营池内英雄（IPC 优先，否则 getHeroTeam）
                        if (isNMMode)
                            return isInRandomPoolHero;
                        return true;
                    }

                    visible: isHeroVisibleInPool
                    width: visible ? 64 : 0
                    height: visible ? 64 : 0

                    readonly property bool isLocalConfirmedHero: {
                        var trig = GameManager.heroPickChangedTrigger;
                        var cmTrig = GameManager.cmDraftUiTrigger;
                        if (heroPickView.confirmedLocalHeroId !== -1 && heroIndex === heroPickView.confirmedLocalHeroId)
                            return true;
                        return heroPickView.isXlMode && GameManager.getXlLocalHeroIndex() === heroIndex;
                    }

                    // 确保悬停或选中的图标在最上层绘制
                    z: heroMouseArea.containsMouse ? 10 : (isLocalConfirmedHero || heroIndex === heroPickView.localPickedHeroId ? 5 : 1)

                    Rectangle {
                        id: heroContainer
                        anchors.fill: parent
                        radius: ThemeManager.borderRadiusSm
                        color: ThemeManager.alpha(ThemeManager.cardBackgroundColor, 0.65)

                        // 1. 核心判断逻辑
                        readonly property bool isPicked: {
                            var trig1 = GameManager.refreshDataTrigger;
                            var trig2 = GameManager.heroPickChangedTrigger;
                            return GameManager.isHeroPicked(heroIndex);
                        }

                        readonly property bool isBanned: {
                            var trigger = GameManager.cmDraftUiTrigger;
                            if (heroPickView.isXlMode) {
                                var xlBanCount = GameManager.getXlBanCount();
                                for (var xlSlot = 0; xlSlot < xlBanCount; ++xlSlot) {
                                    if (GameManager.getXlBanHeroIndex(xlSlot) === heroIndex)
                                        return true;
                                }
                                return false;
                            }
                            if (!heroPickView.isCmMode)
                                return false;
                            for (var team = 1; team <= 2; ++team) {
                                var banCount = GameManager.getCmBanHeroCount(team);
                                for (var slot = 0; slot < banCount; ++slot) {
                                    if (GameManager.getCmBanHeroIndex(team, slot) === heroIndex)
                                        return true;
                                }
                            }
                            return false;
                        }

                        property bool isFilterDimmed: heroPickView.selectedAttributeFilter !== 0 && heroPickView.selectedAttributeFilter !== heroAttribute

                        readonly property bool isArLocalHero: {
                            var trig1 = GameManager.heroPickChangedTrigger;
                            var trig2 = GameManager.refreshDataTrigger;
                            if (!heroPickView.isArMode || !isPicked)
                                return false;
                            var ownerSlot = GameManager.getArHeroOwnerSlot(heroIndex);
                            return ownerSlot > 0 && ownerSlot === GameManager.localPlayerSlot;
                        }
                        readonly property bool isPoolLocked: !heroPickView.isCmMode && !heroPickView.isArMode && heroPickView.isLocalHeroPickLocked
                        readonly property int xlBanTeam: {
                            var trigger = GameManager.cmDraftUiTrigger;
                            if (!heroPickView.isXlMode)
                                return 0;
                            var count = GameManager.getXlBanCount();
                            for (var banSlot = 0; banSlot < count; ++banSlot) {
                                if (GameManager.getXlBanHeroIndex(banSlot) !== heroIndex)
                                    continue;
                                var banPlayer = GameManager.getXlBanPlayerId(banSlot);
                                if (banPlayer >= 1 && banPlayer <= 5)
                                    return 1;
                                if (banPlayer >= 7 && banPlayer <= 11)
                                    return 2;
                            }
                            return 0;
                        }
                        readonly property bool isXlBanPending: {
                            var chosen = heroPickView.xlBanSelection;
                            return heroPickView.isXlMode && heroPickView.xlPhase === 1 && chosen.indexOf(heroIndex) !== -1;
                        }
                        readonly property bool showSelectedBorder: isArLocalHero || (isPoolLocked && heroDelegate.isLocalConfirmedHero) || (!isPoolLocked && !heroPickView.isArMode && heroIndex === heroPickView.localPickedHeroId)

                        property real xlBanPulse: 1.0
                        SequentialAnimation on xlBanPulse {
                            running: heroContainer.xlBanTeam > 0
                            loops: Animation.Infinite
                            NumberAnimation {
                                to: 0.28
                                duration: 420
                                easing.type: Easing.InOutQuad
                            }
                            NumberAnimation {
                                to: 1.0
                                duration: 420
                                easing.type: Easing.InOutQuad
                            }
                        }

                        // 2. 整体透明度：锁定后未选图标统一变灰，本地已选保持原亮度
                        opacity: {
                            if (xlBanTeam > 0)
                                return 0.42 + xlBanPulse * 0.58;
                            if (heroPickView.isArMode)
                                return isPicked ? 1.0 : 0.28;
                            if (isBanned)
                                return 1.0;
                            if (isPoolLocked)
                                return heroDelegate.isLocalConfirmedHero ? 1.0 : 0.35;
                            if (GameManager.isHeroWaiting)
                                return 0.35;
                            if (isSDMode && !isInLocalSdPool)
                                return isInAnySdPool ? 0.72 : 0.2;
                            if (isNMMode && !isNmTeamAllowed)
                                return 0.2;
                            if (isRDMode && !isInRandomPoolHero)
                                return 0.2;
                            if (isFilterDimmed)
                                return 0.5;
                            if (isPicked)
                                return 0.8;
                            return 1.0;
                        }
                        Behavior on opacity {
                            NumberAnimation {
                                duration: 200
                            }
                        }

                        // 缩放效果
                        scale: (heroIndex === heroPickView.localPickedHeroId || (heroMouseArea.containsMouse && (!isNMMode || isNmTeamAllowed))) ? 1.15 : 1.0
                        Behavior on scale {
                            NumberAnimation {
                                duration: 150
                                easing.type: Easing.OutCubic
                            }
                        }

                        border.width: xlBanTeam > 0 ? 3 : ((isXlBanPending || showSelectedBorder) ? 2 : (heroMouseArea.containsMouse ? 1 : 0))
                        border.color: xlBanTeam === 1 ? Qt.rgba(1.0, 0.28, 0.24, 0.35 + xlBanPulse * 0.65) : xlBanTeam === 2 ? Qt.rgba(0.62, 0.05, 0.08, 0.35 + xlBanPulse * 0.65) : isXlBanPending ? ThemeManager.warningColor : showSelectedBorder ? ThemeManager.successColor : Qt.rgba(1, 1, 1, 0.4)

                        // 3. 英雄图片：被选走时隐藏
                        Image {
                            id: heroImg
                            readonly property bool isThisSelected: heroIndex === heroPickView.localPickedHeroId
                            property string cachedHeroPath: {
                                var updated = GameManager.heroIconUpdatedTrigger;
                                return (RoomManager.isInGame && heroIndex > 0) ? GameManager.getAllHeroIconSource(heroIndex) : "";
                            }
                            anchors.fill: parent
                            anchors.margins: 2
                            fillMode: Image.PreserveAspectFit
                            asynchronous: true
                            source: cachedHeroPath !== "" ? "image://war3/heroIcons/" + cachedHeroPath + "?t=" + GameManager.heroIconUpdatedTrigger : ""
                            visible: true
                            // opacity: (heroContainer.isPicked || heroContainer.isPickPending) ? 0.8 : 1.0
                            opacity: heroContainer.xlBanTeam > 0 ? (0.35 + heroContainer.xlBanPulse * 0.65) : ((heroPickView.isArMode && heroContainer.isPicked) || heroContainer.isPoolLocked ? 1.0 : (heroContainer.isPicked ? 0.8 : 1.0))
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 200
                                }
                            }

                            onStatusChanged: {
                                if (isThisSelected) {
                                    heroPickView.isCurrentHeroValid = (status === Image.Ready);
                                }
                            }

                            onIsThisSelectedChanged: {
                                if (isThisSelected) {
                                    heroPickView.isCurrentHeroValid = (status === Image.Ready);
                                }
                            }
                        }

                        Rectangle {
                            id: flashMask
                            anchors.fill: parent
                            radius: parent.radius
                            color: ThemeManager.shadeColor
                            // opacity: (heroContainer.isPicked || heroContainer.isPickPending) ? 0.8 : 0
                            opacity: (heroPickView.isArMode || heroContainer.isPoolLocked || heroDelegate.isLocalConfirmedHero || !heroContainer.isPicked) ? 0 : 0.8
                            visible: opacity > 0
                            Behavior on opacity {
                                NumberAnimation {
                                    duration: 200
                                }
                            }
                        }

                        Rectangle {
                            id: sdLocalCandidatePulse
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: parent.radius
                            color: "transparent"
                            border.width: 2
                            border.color: ThemeManager.accentColor
                            opacity: 0.25
                            visible: heroDelegate.isSDMode && heroDelegate.isInLocalSdPool && heroPoolArea.heroSelectionEnabled
                            z: 2

                            SequentialAnimation {
                                running: sdLocalCandidatePulse.visible
                                loops: Animation.Infinite
                                NumberAnimation {
                                    target: sdLocalCandidatePulse
                                    property: "opacity"
                                    from: 0.25
                                    to: 1.0
                                    duration: 650
                                    easing.type: Easing.InOutSine
                                }
                                NumberAnimation {
                                    target: sdLocalCandidatePulse
                                    property: "opacity"
                                    from: 1.0
                                    to: 0.25
                                    duration: 650
                                    easing.type: Easing.InOutSine
                                }
                            }
                        }

                        Rectangle {
                            id: pickedBadge
                            width: 18
                            height: 18
                            radius: 9
                            anchors {
                                right: parent.right
                                bottom: parent.bottom
                                margins: 2
                            }
                            z: 3
                            visible: heroContainer.isPicked || heroContainer.isBanned
                            color: heroContainer.isBanned ? ThemeManager.errorColor : ThemeManager.successColor
                            border.color: "#FFFFFF"
                            border.width: 1

                            Text {
                                anchors.centerIn: parent
                                text: heroContainer.isBanned ? "×" : "✓"
                                color: "#FFFFFF"
                                font.pixelSize: 11
                                font.bold: true
                            }

                            scale: (heroContainer.isPicked || heroContainer.isBanned) ? 1.0 : 0.0
                            Behavior on scale {
                                NumberAnimation {
                                    duration: 200
                                    easing.type: Easing.OutBack
                                }
                            }
                        }

                        Rectangle {
                            id: nmTeamBadge
                            width: 8
                            height: 8
                            radius: 4
                            anchors {
                                top: parent.top
                                right: parent.right
                                margins: 3
                            }
                            z: 4
                            visible: heroPickView.isNmMode && (heroTeam === 1 || heroTeam === 2)
                            color: heroTeam === 1 ? ThemeManager.successColor : ThemeManager.errorColor
                            border.color: ThemeManager.alpha("#FFFFFF", 0.75)
                            border.width: 1
                        }

                        SequentialAnimation {
                            id: doubleClickFlashAnim
                            ParallelAnimation {
                                NumberAnimation {
                                    target: flashMask
                                    property: "opacity"
                                    from: 0
                                    to: 0.8
                                    duration: 80
                                }
                                NumberAnimation {
                                    target: heroContainer
                                    property: "scale"
                                    to: 1.3
                                    duration: 80
                                }
                            }
                            ParallelAnimation {
                                NumberAnimation {
                                    target: flashMask
                                    property: "opacity"
                                    to: 0
                                    duration: 200
                                }
                                NumberAnimation {
                                    target: heroContainer
                                    property: "scale"
                                    to: 1.15
                                    duration: 200
                                    easing.type: Easing.OutBack
                                }
                            }
                        }

                        // 4. 交互逻辑：被选走后禁用点击；NM模式敌方阵营点击提示警告
                        MouseArea {
                            id: heroMouseArea
                            anchors.fill: parent
                            cursorShape: (isNMMode && !isNmTeamAllowed) ? Qt.ForbiddenCursor : ((heroContainer.isPicked || heroContainer.isBanned) ? Qt.ArrowCursor : Qt.PointingHandCursor)
                            enabled: {
                                if (GameManager.isHeroWaiting)
                                    return false;
                                if (!RoomManager.isInGame)
                                    return false;
                                // NM 模式敌方阵营允许点击以弹出拦截提示
                                if (isNMMode && !isNmTeamAllowed)
                                    return true;
                                return !heroContainer.isPicked && !heroContainer.isBanned && !heroContainer.isFilterDimmed && heroPoolArea.heroSelectionEnabled && isInRandomPoolHero;
                            }

                            hoverEnabled: true

                            onClicked: {
                                if (isNMMode && !isNmTeamAllowed) {
                                    var myTeamName = heroPickView.localPlayerTeam === 1 ? qsTr("近卫") : (heroPickView.localPlayerTeam === 2 ? qsTr("天灾") : qsTr("本方"));
                                    MessagePopupComponent.show(qsTr("NM 模式%1玩家只能选择%1英雄").arg(myTeamName), MessageType.Warning, true);
                                    return;
                                }
                                if (heroPickView.isXlMode && heroPickView.xlPhase === 1) {
                                    heroPickView.toggleXlBan(heroIndex);
                                    return;
                                }
                                GameManager.setPreviewHeroIndex(heroIndex);
                                heroPickView.isCurrentHeroValid = (heroImg.status === Image.Ready);
                                if (heroPickView.isCurrentHeroValid) {
                                    NetworkManager.sendHeroPickPreview(heroIndex);
                                }
                            }

                            onDoubleClicked: {
                                if (isNMMode && !isNmTeamAllowed) {
                                    var myTeamName = heroPickView.localPlayerTeam === 1 ? qsTr("近卫") : (heroPickView.localPlayerTeam === 2 ? qsTr("天灾") : qsTr("本方"));
                                    MessagePopupComponent.show(qsTr("NM 模式%1玩家只能选择%1英雄").arg(myTeamName), MessageType.Warning, true);
                                    return;
                                }
                                if (heroPickView.isXlMode && heroPickView.xlPhase === 1)
                                    return;
                                doubleClickFlashAnim.start();
                                heroPickView.executePick(heroIndex);
                            }

                            ToolTip {
                                visible: parent.containsMouse && heroMouseArea.enabled
                                delay: 300
                                text: {
                                    var baseName = GameManager.getHeroName(heroIndex);
                                    if (isNMMode && !isNmTeamAllowed) {
                                        var oppTeamName = heroTeam === 1 ? qsTr("近卫") : (heroTeam === 2 ? qsTr("天灾") : "");
                                        return baseName + " (" + oppTeamName + " - " + qsTr("敌方阵营不可选") + ")";
                                    }
                                    return baseName;
                                }
                            }
                        }
                    }
                }
            }
        }
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 4
            anchors.right: parent.right
            anchors.rightMargin: -8
        }
    }
}
