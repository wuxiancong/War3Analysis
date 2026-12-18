# Grok Batch 1e 交付说明

基线 War3Bot main@3a3f813ae376e42761075c116ffbe6c849eb49dc。主仓库没有改，没有提交，没有推送。

## 内容

- K0-loadmatch-dump-tool/：校验工具源码、compare_dumps.py、构建说明。不含样本，不含 exe。
- K1-loadmatch-split.diff：loadMatch 拆分补丁。
- index-baseline.txt、index-after.txt：100 个样本的文件名和输出 SHA-256，两份相同。
- MOVE-CHECK.md、DESIGN.md。

## 编译

MSVC 32-bit Release，构建目录 build\Desktop_Qt_5_15_2_MSVC_32bit_Release，Ninja -j2。退出码 0。原样输出：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
-- The CXX compiler identification is MSVC 19.52.37029.0
-- Detecting CXX compiler ABI info
-- Detecting CXX compiler ABI info - done
-- Check for working CXX compiler: C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Tools/MSVC/14.52.37025/bin/Hostx86/x86/cl.exe - skipped
-- Detecting CXX compile features
-- Detecting CXX compile features - done
-- >> Windows 环境：启用 QML 现代 UI 支持
-- Configuring done (8.9s)
-- Generating done (1.7s)
-- Build files have been written to: C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release
[0/2] Re-checking globbed directories...
[1/66] Automatic MOC and UIC for target War3Bot
AutoGen warning: "SRC:/src/ingame.cpp" is empty.

[2/66] Automatic RCC for resources.qrc
[3/66] Building CXX object CMakeFiles\War3Bot.dir\src\aicontrolmanager.cpp.obj
[4/66] Building CXX object CMakeFiles\War3Bot.dir\War3Bot_autogen\mocs_compilation.cpp.obj
[5/66] Building CXX object CMakeFiles\War3Bot.dir\src\anticheatmonitor.cpp.obj
[6/66] Building CXX object CMakeFiles\War3Bot.dir\src\bigint.cpp.obj
[7/66] Building CXX object CMakeFiles\War3Bot.dir\src\bnethash.cpp.obj
[8/66] Building CXX object CMakeFiles\War3Bot.dir\src\bnetsrp3.cpp.obj
[9/66] Building CXX object CMakeFiles\War3Bot.dir\src\botconfig.cpp.obj
[10/66] Building CXX object CMakeFiles\War3Bot.dir\src\bot.cpp.obj
[11/66] Building CXX object CMakeFiles\War3Bot.dir\src\botlistmodel.cpp.obj
[12/66] Building CXX object CMakeFiles\War3Bot.dir\src\botmanager_accounts.cpp.obj
[13/66] Building CXX object CMakeFiles\War3Bot.dir\src\botmanager.cpp.obj
[14/66] Building CXX object CMakeFiles\War3Bot.dir\src\botmanager_commands.cpp.obj
[15/66] Building CXX object CMakeFiles\War3Bot.dir\src\botmanager_events.cpp.obj
[16/66] Building CXX object CMakeFiles\War3Bot.dir\src\calculate.cpp.obj
[17/66] Building CXX object CMakeFiles\War3Bot.dir\src\botmanager_sessions.cpp.obj
[18/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_auth.cpp.obj
[19/66] Building CXX object CMakeFiles\War3Bot.dir\src\client.cpp.obj
[20/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_chat.cpp.obj
[21/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_bncs.cpp.obj
[22/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_match.cpp.obj
[23/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_room.cpp.obj
[24/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_slots.cpp.obj
[25/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_w3gs.cpp.obj
[26/66] Building CXX object CMakeFiles\War3Bot.dir\src\command.cpp.obj
[27/66] Building CXX object CMakeFiles\War3Bot.dir\src\client_w3gs_join.cpp.obj
[28/66] Building CXX object CMakeFiles\War3Bot.dir\src\dbadminprovider.cpp.obj
[29/66] Building CXX object CMakeFiles\War3Bot.dir\src\imagemanager.cpp.obj
[30/66] Building CXX object CMakeFiles\War3Bot.dir\src\dbmanager.cpp.obj
[31/66] Building CXX object CMakeFiles\War3Bot.dir\src\ingame.cpp.obj
[32/66] Building CXX object CMakeFiles\War3Bot.dir\src\ladderscoreengine.cpp.obj
[33/66] Building CXX object CMakeFiles\War3Bot.dir\src\logger.cpp.obj
[34/66] Building CXX object CMakeFiles\War3Bot.dir\src\main.cpp.obj
[35/66] Building CXX object CMakeFiles\War3Bot.dir\src\main_commands.cpp.obj
[36/66] Building CXX object CMakeFiles\War3Bot.dir\src\matchstatsprovider.cpp.obj
[37/66] Building CXX object CMakeFiles\War3Bot.dir\src\matchmanager.cpp.obj
[38/66] Building CXX object CMakeFiles\War3Bot.dir\src\monitorworker.cpp.obj
[39/66] Building CXX object CMakeFiles\War3Bot.dir\src\netaddress.cpp.obj
[40/66] Building CXX object CMakeFiles\War3Bot.dir\src\netmanager.cpp.obj
[41/66] Building CXX object CMakeFiles\War3Bot.dir\src\matchstatsprovider_load.cpp.obj
[42/66] Building CXX object CMakeFiles\War3Bot.dir\src\netmanager_handlers.cpp.obj
[43/66] Building CXX object CMakeFiles\War3Bot.dir\src\netmanager_send.cpp.obj
[44/66] Building CXX object CMakeFiles\War3Bot.dir\src\platformcodec.cpp.obj
[45/66] Building CXX object CMakeFiles\War3Bot.dir\src\portlistmodel.cpp.obj
[46/66] Building CXX object CMakeFiles\War3Bot.dir\src\netmanager_sessions.cpp.obj
[47/66] Building CXX object CMakeFiles\War3Bot.dir\src\singleapplication.cpp.obj
[48/66] Building CXX object CMakeFiles\War3Bot.dir\src\securitywatchdog.cpp.obj
[49/66] Building CXX object CMakeFiles\War3Bot.dir\src\uiremoteops.cpp.obj
[50/66] Building CXX object CMakeFiles\War3Bot.dir\src\testresultsprovider.cpp.obj
[51/66] Building CXX object CMakeFiles\War3Bot.dir\src\war3bot.cpp.obj
[52/66] Building CXX object CMakeFiles\War3Bot.dir\src\war3map.cpp.obj
[53/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\bsha1.cpp.obj
[54/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\cdkeydecoder.cpp.obj
[55/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\decodekey.cpp.obj
[56/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\checkrevision.cpp.obj
[57/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\libinfo.cpp.obj
[58/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\file.cpp.obj
[59/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\oldauth.cpp.obj
[60/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\nls.cpp.obj
[61/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\pe.cpp.obj
[62/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\stack.cpp.obj
[63/66] Building CXX object CMakeFiles\War3Bot.dir\bncsutil\sha1.cpp.obj
[64/66] Building CXX object CMakeFiles\War3Bot.dir\War3Bot_autogen\EWIEGA46WW\qrc_resources.cpp.obj
[65/66] Linking CXX executable War3Bot.exe
-- 复制新配置: bots_auto_00.json
-- 复制新配置: bots_auto_01.json
-- 复制新配置: bots_auto_02.json
-- 复制新配置: war3bot.ini
-- 复制新配置: war3bot.service
Deploying Qt dependencies for Release...
C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Bot.exe 32 bit, release executable [QML]
Scanning C:\War3Build\b6k:
QML imports:
  'QtQuick' D:\Qt\5.15.2\msvc2019\qml\QtQuick.2
  'QtQuick.Controls' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2
  'QtQuick.Layouts' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Layouts
  'QtQuick.Window' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Window.2
  'QtGraphicalEffects' D:\Qt\5.15.2\msvc2019\qml\QtGraphicalEffects
  'Qt.labs.platform' D:\Qt\5.15.2\msvc2019\qml\Qt\labs\platform
  'QtQml' D:\Qt\5.15.2\msvc2019\qml\QtQml
  'QtQuick.Templates' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Templates.2
  'QtGraphicalEffects/private' D:\Qt\5.15.2\msvc2019\qml\QtGraphicalEffects\private
  'QtQml.Models' D:\Qt\5.15.2\msvc2019\qml\QtQml\Models.2
  'QtQml.WorkerScript' D:\Qt\5.15.2\msvc2019\qml\QtQml\WorkerScript.2
  'QtQuick.Dialogs' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Dialogs
  'Qt.labs.folderlistmodel' D:\Qt\5.15.2\msvc2019\qml\Qt\labs\folderlistmodel
  'Qt.labs.settings' D:\Qt\5.15.2\msvc2019\qml\Qt\labs\settings
  'QtQuick.Dialogs.Private' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Dialogs\Private
  'QtQuick.Controls' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls
  'QtQuick.PrivateWidgets' D:\Qt\5.15.2\msvc2019\qml\QtQuick\PrivateWidgets
  'QtQuick.Controls.Fusion' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Fusion
  'QtQuick.Controls.Imagine' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Imagine
  'QtQuick.Controls.Material' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Material
  'QtQuick.Controls.Universal' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Universal
  'QtQuick.Controls.Private' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls\Private
  'QtQuick.Controls.Styles' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls\Styles
  'QtQuick.Extras.Private' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Extras\Private
  'QtQuick.Extras' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Extras
Adding Qt5Svg for qsvgicon.dll
Direct dependencies: Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick Qt5Sql
All dependencies   : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick Qt5Sql Qt5Widgets
To be deployed     : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick Qt5Sql Qt5Svg Qt5Widgets
Updating Qt5QmlModels.dll.
Updating Qt5QmlWorkerScript.dll.
Updating Qt5QuickTemplates2.dll.
Updating Qt5QuickControls2.dll.
Updating Qt5RemoteObjects.dll.
Updating Qt5Core.dll.
Updating Qt5Gui.dll.
Updating Qt5Network.dll.
Updating Qt5Qml.dll.
Updating Qt5Quick.dll.
Updating Qt5Sql.dll.
Updating Qt5Svg.dll.
Updating Qt5Widgets.dll.
Updating libGLESv2.dll.
Updating libEGL.dll.
Updating d3dcompiler_47.dll.
Updating opengl32sw.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/bearer.
Updating qgenericbearer.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/iconengines.
Updating qsvgicon.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/imageformats.
Updating qgif.dll.
Updating qicns.dll.
Updating qico.dll.
Updating qjpeg.dll.
Updating qsvg.dll.
Updating qtga.dll.
Updating qtiff.dll.
Updating qwbmp.dll.
Updating qwebp.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/platforms.
Updating qwindows.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/qmltooling.
Updating qmldbg_debugger.dll.
Updating qmldbg_inspector.dll.
Updating qmldbg_local.dll.
Updating qmldbg_messages.dll.
Updating qmldbg_native.dll.
Updating qmldbg_nativedebugger.dll.
Updating qmldbg_preview.dll.
Updating qmldbg_profiler.dll.
Updating qmldbg_quickprofiler.dll.
Updating qmldbg_server.dll.
Updating qmldbg_tcp.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/scenegraph.
Updating qsgd3d12backend.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/sqldrivers.
Updating qsqlite.dll.
Updating qsqlodbc.dll.
Updating qsqlpsql.dll.
Creating directory C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/styles.
Updating qwindowsvistastyle.dll.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick.2.
Updating qtquick2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\QtQuick...
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2.
Updating qtquickcontrols2plugin.dll.
Updating AbstractButton.qml.
Updating Action.qml.
Updating ActionGroup.qml.
Updating ApplicationWindow.qml.
Updating BusyIndicator.qml.
Updating Button.qml.
Updating ButtonGroup.qml.
Updating CheckBox.qml.
Updating CheckDelegate.qml.
Updating ComboBox.qml.
Updating Container.qml.
Updating Control.qml.
Updating DelayButton.qml.
Updating Dial.qml.
Updating Dialog.qml.
Updating DialogButtonBox.qml.
Updating Drawer.qml.
Updating Frame.qml.
Updating GroupBox.qml.
Updating HorizontalHeaderView.qml.
Updating ItemDelegate.qml.
Updating Label.qml.
Updating Menu.qml.
Updating MenuBar.qml.
Updating MenuBarItem.qml.
Updating MenuItem.qml.
Updating MenuSeparator.qml.
Updating Page.qml.
Updating PageIndicator.qml.
Updating Pane.qml.
Updating plugins.qmltypes.
Updating Popup.qml.
Updating ProgressBar.qml.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioDelegate.qml.
Updating RangeSlider.qml.
Updating RoundButton.qml.
Updating ScrollBar.qml.
Updating ScrollIndicator.qml.
Updating ScrollView.qml.
Updating Slider.qml.
Updating SpinBox.qml.
Updating SplitView.qml.
Updating StackView.qml.
Updating SwipeDelegate.qml.
Updating SwipeView.qml.
Updating Switch.qml.
Updating SwitchDelegate.qml.
Updating TabBar.qml.
Updating TabButton.qml.
Updating TextArea.qml.
Updating TextField.qml.
Updating ToolBar.qml.
Updating ToolButton.qml.
Updating ToolSeparator.qml.
Updating ToolTip.qml.
Updating Tumbler.qml.
Updating VerticalHeaderView.qml.
Skipping D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\designer.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Fusion.
Updating qtquickcontrols2fusionstyleplugin.dll.
Updating ApplicationWindow.qml.
Updating BusyIndicator.qml.
Updating Button.qml.
Updating ButtonPanel.qml.
Updating CheckBox.qml.
Updating CheckDelegate.qml.
Updating CheckIndicator.qml.
Updating ComboBox.qml.
Updating DelayButton.qml.
Updating Dial.qml.
Updating Dialog.qml.
Updating DialogButtonBox.qml.
Updating Drawer.qml.
Updating Frame.qml.
Updating GroupBox.qml.
Updating HorizontalHeaderView.qml.
Updating ItemDelegate.qml.
Updating Label.qml.
Updating Menu.qml.
Updating MenuBar.qml.
Updating MenuBarItem.qml.
Updating MenuItem.qml.
Updating MenuSeparator.qml.
Updating Page.qml.
Updating PageIndicator.qml.
Updating Pane.qml.
Updating plugins.qmltypes.
Updating Popup.qml.
Updating ProgressBar.qml.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioDelegate.qml.
Updating RadioIndicator.qml.
Updating RangeSlider.qml.
Updating RoundButton.qml.
Updating ScrollBar.qml.
Updating ScrollIndicator.qml.
Updating Slider.qml.
Updating SliderGroove.qml.
Updating SliderHandle.qml.
Updating SpinBox.qml.
Updating SplitView.qml.
Updating SwipeDelegate.qml.
Updating Switch.qml.
Updating SwitchDelegate.qml.
Updating SwitchIndicator.qml.
Updating TabBar.qml.
Updating TabButton.qml.
Updating TextArea.qml.
Updating TextField.qml.
Updating ToolBar.qml.
Updating ToolButton.qml.
Updating ToolSeparator.qml.
Updating ToolTip.qml.
Updating Tumbler.qml.
Updating VerticalHeaderView.qml.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Imagine.
Updating qtquickcontrols2imaginestyleplugin.dll.
Updating ApplicationWindow.qml.
Updating BusyIndicator.qml.
Updating Button.qml.
Updating CheckBox.qml.
Updating CheckDelegate.qml.
Updating ComboBox.qml.
Updating DelayButton.qml.
Updating Dial.qml.
Updating Dialog.qml.
Updating DialogButtonBox.qml.
Updating Drawer.qml.
Updating Frame.qml.
Updating GroupBox.qml.
Updating HorizontalHeaderView.qml.
Updating ItemDelegate.qml.
Updating Label.qml.
Updating Menu.qml.
Updating MenuItem.qml.
Updating MenuSeparator.qml.
Updating Page.qml.
Updating PageIndicator.qml.
Updating Pane.qml.
Updating plugins.qmltypes.
Updating Popup.qml.
Updating ProgressBar.qml.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioDelegate.qml.
Updating RangeSlider.qml.
Updating RoundButton.qml.
Updating ScrollBar.qml.
Updating ScrollIndicator.qml.
Updating Slider.qml.
Updating SpinBox.qml.
Updating SplitView.qml.
Updating StackView.qml.
Updating SwipeDelegate.qml.
Updating SwipeView.qml.
Updating Switch.qml.
Updating SwitchDelegate.qml.
Updating TabBar.qml.
Updating TabButton.qml.
Updating TextArea.qml.
Updating TextField.qml.
Updating ToolBar.qml.
Updating ToolButton.qml.
Updating ToolSeparator.qml.
Updating ToolTip.qml.
Updating Tumbler.qml.
Updating VerticalHeaderView.qml.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Material.
Updating qtquickcontrols2materialstyleplugin.dll.
Updating ApplicationWindow.qml.
Updating BoxShadow.qml.
Updating BusyIndicator.qml.
Updating Button.qml.
Updating CheckBox.qml.
Updating CheckDelegate.qml.
Updating CheckIndicator.qml.
Updating ComboBox.qml.
Updating CursorDelegate.qml.
Updating DelayButton.qml.
Updating Dial.qml.
Updating Dialog.qml.
Updating DialogButtonBox.qml.
Updating Drawer.qml.
Updating ElevationEffect.qml.
Updating Frame.qml.
Updating GroupBox.qml.
Updating HorizontalHeaderView.qml.
Updating ItemDelegate.qml.
Updating Label.qml.
Updating Menu.qml.
Updating MenuBar.qml.
Updating MenuBarItem.qml.
Updating MenuItem.qml.
Updating MenuSeparator.qml.
Updating Page.qml.
Updating PageIndicator.qml.
Updating Pane.qml.
Updating plugins.qmltypes.
Updating Popup.qml.
Updating ProgressBar.qml.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioDelegate.qml.
Updating RadioIndicator.qml.
Updating RangeSlider.qml.
Updating RectangularGlow.qml.
Updating RoundButton.qml.
Updating ScrollBar.qml.
Updating ScrollIndicator.qml.
Updating Slider.qml.
Updating SliderHandle.qml.
Updating SpinBox.qml.
Updating SplitView.qml.
Updating StackView.qml.
Updating SwipeDelegate.qml.
Updating SwipeView.qml.
Updating Switch.qml.
Updating SwitchDelegate.qml.
Updating SwitchIndicator.qml.
Updating TabBar.qml.
Updating TabButton.qml.
Updating TextArea.qml.
Updating TextField.qml.
Updating ToolBar.qml.
Updating ToolButton.qml.
Updating ToolSeparator.qml.
Updating ToolTip.qml.
Updating Tumbler.qml.
Updating VerticalHeaderView.qml.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Universal.
Updating qtquickcontrols2universalstyleplugin.dll.
Updating ApplicationWindow.qml.
Updating BusyIndicator.qml.
Updating Button.qml.
Updating CheckBox.qml.
Updating CheckDelegate.qml.
Updating CheckIndicator.qml.
Updating ComboBox.qml.
Updating DelayButton.qml.
Updating Dial.qml.
Updating Dialog.qml.
Updating DialogButtonBox.qml.
Updating Drawer.qml.
Updating Frame.qml.
Updating GroupBox.qml.
Updating HorizontalHeaderView.qml.
Updating ItemDelegate.qml.
Updating Label.qml.
Updating Menu.qml.
Updating MenuBar.qml.
Updating MenuBarItem.qml.
Updating MenuItem.qml.
Updating MenuSeparator.qml.
Updating Page.qml.
Updating PageIndicator.qml.
Updating Pane.qml.
Updating plugins.qmltypes.
Updating Popup.qml.
Updating ProgressBar.qml.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioDelegate.qml.
Updating RadioIndicator.qml.
Updating RangeSlider.qml.
Updating RoundButton.qml.
Updating ScrollBar.qml.
Updating ScrollIndicator.qml.
Updating Slider.qml.
Updating SpinBox.qml.
Updating SplitView.qml.
Updating StackView.qml.
Updating SwipeDelegate.qml.
Updating Switch.qml.
Updating SwitchDelegate.qml.
Updating SwitchIndicator.qml.
Updating TabBar.qml.
Updating TabButton.qml.
Updating TextArea.qml.
Updating TextField.qml.
Updating ToolBar.qml.
Updating ToolButton.qml.
Updating ToolSeparator.qml.
Updating ToolTip.qml.
Updating Tumbler.qml.
Updating VerticalHeaderView.qml.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Layouts.
Updating qquicklayoutsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Window.2.
Updating windowplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects.
Updating qtgraphicaleffectsplugin.dll.
Updating Blend.qml.
Updating BrightnessContrast.qml.
Updating Colorize.qml.
Updating ColorOverlay.qml.
Updating ConicalGradient.qml.
Updating Desaturate.qml.
Updating DirectionalBlur.qml.
Updating Displace.qml.
Updating DropShadow.qml.
Updating FastBlur.qml.
Updating GammaAdjust.qml.
Updating GaussianBlur.qml.
Updating Glow.qml.
Updating HueSaturation.qml.
Updating InnerShadow.qml.
Updating LevelAdjust.qml.
Updating LinearGradient.qml.
Updating MaskedBlur.qml.
Updating OpacityMask.qml.
Updating plugins.qmltypes.
Updating qmldir.
Updating RadialBlur.qml.
Updating RadialGradient.qml.
Updating RectangularGlow.qml.
Updating RecursiveBlur.qml.
Updating ThresholdMask.qml.
Updating ZoomBlur.qml.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects/private.
Updating qtgraphicaleffectsprivate.dll.
Updating DropShadowBase.qml.
Updating DropShadowBase.qmlc.
Updating FastGlow.qml.
Updating FastGlow.qmlc.
Updating FastInnerShadow.qml.
Updating FastInnerShadow.qmlc.
Updating FastMaskedBlur.qml.
Updating FastMaskedBlur.qmlc.
Updating GaussianDirectionalBlur.qml.
Updating GaussianDirectionalBlur.qmlc.
Updating GaussianGlow.qml.
Updating GaussianGlow.qmlc.
Updating GaussianInnerShadow.qml.
Updating GaussianInnerShadow.qmlc.
Updating GaussianMaskedBlur.qml.
Updating GaussianMaskedBlur.qmlc.
Updating qmldir.
Creating C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\Qt\labs...
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/Qt/labs/platform.
Updating qtlabsplatformplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml.
Updating qmlplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/Models.2.
Updating modelsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/RemoteObjects.
Updating qtqmlremoteobjects.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/StateMachine.
Updating qtqmlstatemachine.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/WorkerScript.2.
Updating workerscriptplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Templates.2.
Updating qtquicktemplates2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
qtgraphicaleffectsprivate.dll is up to date.
DropShadowBase.qml is up to date.
DropShadowBase.qmlc is up to date.
FastGlow.qml is up to date.
FastGlow.qmlc is up to date.
FastInnerShadow.qml is up to date.
FastInnerShadow.qmlc is up to date.
FastMaskedBlur.qml is up to date.
FastMaskedBlur.qmlc is up to date.
GaussianDirectionalBlur.qml is up to date.
GaussianDirectionalBlur.qmlc is up to date.
GaussianGlow.qml is up to date.
GaussianGlow.qmlc is up to date.
GaussianInnerShadow.qml is up to date.
GaussianInnerShadow.qmlc is up to date.
GaussianMaskedBlur.qml is up to date.
GaussianMaskedBlur.qmlc is up to date.
qmldir is up to date.
modelsplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
workerscriptplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Dialogs.
Updating dialogplugin.dll.
Updating DefaultColorDialog.qml.
Updating DefaultColorDialog.qmlc.
Updating DefaultDialogWrapper.qml.
Updating DefaultDialogWrapper.qmlc.
Updating DefaultFileDialog.qml.
Updating DefaultFileDialog.qmlc.
Updating DefaultFontDialog.qml.
Updating DefaultFontDialog.qmlc.
Updating DefaultMessageDialog.qml.
Updating DefaultMessageDialog.qmlc.
Updating plugins.qmltypes.
Updating qmldir.
Updating WidgetColorDialog.qml.
Updating WidgetColorDialog.qmlc.
Updating WidgetFileDialog.qml.
Updating WidgetFileDialog.qmlc.
Updating WidgetFontDialog.qml.
Updating WidgetFontDialog.qmlc.
Updating WidgetMessageDialog.qml.
Updating WidgetMessageDialog.qmlc.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Dialogs/images.
Updating checkers.png.
Updating checkmark.png.
Updating copy.png.
Updating critical.png.
Updating crosshairs.png.
Updating information.png.
Updating question.png.
Updating slider_handle.png.
Updating sunken_frame.png.
Updating warning.png.
Updating window_border.png.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Dialogs/Private.
Updating dialogsprivateplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Dialogs/qml.
Updating ColorSlider.qml.
Updating ColorSlider.qmlc.
Updating DefaultWindowDecoration.qml.
Updating DefaultWindowDecoration.qmlc.
Updating IconButtonStyle.qml.
Updating IconButtonStyle.qmlc.
Updating IconGlyph.qml.
Updating IconGlyph.qmlc.
Updating icons.ttf.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/Qt/labs/folderlistmodel.
Updating qmlfolderlistmodelplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/Qt/labs/settings.
Updating qmlsettingsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
dialogsprivateplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.
Updating qtquickcontrolsplugin.dll.
Updating ApplicationWindow.qml.
Updating ApplicationWindow.qmlc.
Updating BusyIndicator.qml.
Updating BusyIndicator.qmlc.
Updating Button.qml.
Updating Button.qmlc.
Updating Calendar.qml.
Updating Calendar.qmlc.
Updating CheckBox.qml.
Updating CheckBox.qmlc.
Updating ComboBox.qml.
Updating ComboBox.qmlc.
Updating GroupBox.qml.
Updating GroupBox.qmlc.
Updating Label.qml.
Updating Label.qmlc.
Updating Menu.qml.
Updating Menu.qmlc.
Updating MenuBar.qml.
Updating MenuBar.qmlc.
Updating plugins.qmltypes.
Updating ProgressBar.qml.
Updating ProgressBar.qmlc.
Updating qmldir.
Updating RadioButton.qml.
Updating RadioButton.qmlc.
Updating ScrollView.qml.
Updating ScrollView.qmlc.
Updating Slider.qml.
Updating Slider.qmlc.
Updating SpinBox.qml.
Updating SpinBox.qmlc.
Updating SplitView.qml.
Updating SplitView.qmlc.
Updating StackView.qml.
Updating StackView.qmlc.
Updating StackViewDelegate.qml.
Updating StackViewDelegate.qmlc.
Updating StackViewTransition.qml.
Updating StackViewTransition.qmlc.
Updating StatusBar.qml.
Updating StatusBar.qmlc.
Updating Switch.qml.
Updating Switch.qmlc.
Updating Tab.qml.
Updating Tab.qmlc.
Updating TableView.qml.
Updating TableView.qmlc.
Updating TableViewColumn.qml.
Updating TableViewColumn.qmlc.
Updating TabView.qml.
Updating TabView.qmlc.
Updating TextArea.qml.
Updating TextArea.qmlc.
Updating TextField.qml.
Updating TextField.qmlc.
Updating ToolBar.qml.
Updating ToolBar.qmlc.
Updating ToolButton.qml.
Updating ToolButton.qmlc.
Updating TreeView.qml.
Updating TreeView.qmlc.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Private.
Updating AbstractCheckable.qml.
Updating AbstractCheckable.qmlc.
Updating BasicButton.qml.
Updating BasicButton.qmlc.
Updating BasicTableView.qml.
Updating BasicTableView.qmlc.
Updating CalendarHeaderModel.qml.
Updating CalendarHeaderModel.qmlc.
Updating CalendarUtils.js.
Updating CalendarUtils.jsc.
Updating ColumnMenuContent.qml.
Updating ColumnMenuContent.qmlc.
Updating ContentItem.qml.
Updating ContentItem.qmlc.
Updating Control.qml.
Updating Control.qmlc.
Updating EditMenu.qml.
Updating EditMenu.qmlc.
Updating EditMenu_base.qml.
Updating EditMenu_base.qmlc.
Updating FastGlow.qml.
Updating FastGlow.qmlc.
Updating FocusFrame.qml.
Updating FocusFrame.qmlc.
Updating HoverButton.qml.
Updating HoverButton.qmlc.
Updating MenuContentItem.qml.
Updating MenuContentItem.qmlc.
Updating MenuContentScroller.qml.
Updating MenuContentScroller.qmlc.
Updating MenuItemSubControls.qml.
Updating MenuItemSubControls.qmlc.
Updating ModalPopupBehavior.qml.
Updating ModalPopupBehavior.qmlc.
Updating qmldir.
Updating ScrollBar.qml.
Updating ScrollBar.qmlc.
Updating ScrollViewHelper.qml.
Updating ScrollViewHelper.qmlc.
Updating SourceProxy.qml.
Updating SourceProxy.qmlc.
Updating StackView.js.
Updating StackView.jsc.
Updating StackViewSlideDelegate.qml.
Updating StackViewSlideDelegate.qmlc.
Updating style.js.
Updating style.jsc.
Updating Style.qml.
Updating Style.qmlc.
Updating SystemPaletteSingleton.qml.
Updating SystemPaletteSingleton.qmlc.
Updating TabBar.qml.
Updating TabBar.qmlc.
Updating TableViewItemDelegateLoader.qml.
Updating TableViewItemDelegateLoader.qmlc.
Updating TableViewSelection.qml.
Updating TableViewSelection.qmlc.
Updating TextHandle.qml.
Updating TextHandle.qmlc.
Updating TextInputWithHandles.qml.
Updating TextInputWithHandles.qmlc.
Updating TextSingleton.qml.
Updating TextSingleton.qmlc.
Updating ToolMenuButton.qml.
Updating ToolMenuButton.qmlc.
Updating TreeViewItemDelegateLoader.qml.
Updating TreeViewItemDelegateLoader.qmlc.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Styles.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Styles/Base.
Updating ApplicationWindowStyle.qml.
Updating ApplicationWindowStyle.qmlc.
Updating BasicTableViewStyle.qml.
Updating BasicTableViewStyle.qmlc.
Updating BusyIndicatorStyle.qml.
Updating BusyIndicatorStyle.qmlc.
Updating ButtonStyle.qml.
Updating ButtonStyle.qmlc.
Updating CalendarStyle.qml.
Updating CalendarStyle.qmlc.
Updating CheckBoxStyle.qml.
Updating CheckBoxStyle.qmlc.
Updating CircularButtonStyle.qml.
Updating CircularButtonStyle.qmlc.
Updating CircularGaugeStyle.qml.
Updating CircularGaugeStyle.qmlc.
Updating CircularTickmarkLabelStyle.qml.
Updating CircularTickmarkLabelStyle.qmlc.
Updating ComboBoxStyle.qml.
Updating ComboBoxStyle.qmlc.
Updating CommonStyleHelper.qml.
Updating CommonStyleHelper.qmlc.
Updating DelayButtonStyle.qml.
Updating DelayButtonStyle.qmlc.
Updating DialStyle.qml.
Updating DialStyle.qmlc.
Updating FocusFrameStyle.qml.
Updating FocusFrameStyle.qmlc.
Updating GaugeStyle.qml.
Updating GaugeStyle.qmlc.
Updating GroupBoxStyle.qml.
Updating GroupBoxStyle.qmlc.
Updating HandleStyle.qml.
Updating HandleStyle.qmlc.
Updating HandleStyleHelper.qml.
Updating HandleStyleHelper.qmlc.
Updating MenuBarStyle.qml.
Updating MenuBarStyle.qmlc.
Updating MenuStyle.qml.
Updating MenuStyle.qmlc.
Updating PieMenuStyle.qml.
Updating PieMenuStyle.qmlc.
Updating ProgressBarStyle.qml.
Updating ProgressBarStyle.qmlc.
Updating RadioButtonStyle.qml.
Updating RadioButtonStyle.qmlc.
Updating ScrollViewStyle.qml.
Updating ScrollViewStyle.qmlc.
Updating SliderStyle.qml.
Updating SliderStyle.qmlc.
Updating SpinBoxStyle.qml.
Updating SpinBoxStyle.qmlc.
Updating StatusBarStyle.qml.
Updating StatusBarStyle.qmlc.
Updating StatusIndicatorStyle.qml.
Updating StatusIndicatorStyle.qmlc.
Updating SwitchStyle.qml.
Updating SwitchStyle.qmlc.
Updating TableViewStyle.qml.
Updating TableViewStyle.qmlc.
Updating TabViewStyle.qml.
Updating TabViewStyle.qmlc.
Updating TextAreaStyle.qml.
Updating TextAreaStyle.qmlc.
Updating TextFieldStyle.qml.
Updating TextFieldStyle.qmlc.
Updating ToggleButtonStyle.qml.
Updating ToggleButtonStyle.qmlc.
Updating ToolBarStyle.qml.
Updating ToolBarStyle.qmlc.
Updating ToolButtonStyle.qml.
Updating ToolButtonStyle.qmlc.
Updating TreeViewStyle.qml.
Updating TreeViewStyle.qmlc.
Updating TumblerStyle.qml.
Updating TumblerStyle.qmlc.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Styles/Base/images.
Updating arrow-down.png.
Updating arrow-down@2x.png.
Updating arrow-left.png.
Updating arrow-left@2x.png.
Updating arrow-right.png.
Updating arrow-right@2x.png.
Updating arrow-up.png.
Updating arrow-up@2x.png.
Updating button.png.
Updating button_down.png.
Updating check.png.
Updating check@2x.png.
Updating editbox.png.
Updating focusframe.png.
Updating groupbox.png.
Updating header.png.
Updating knob.png.
Updating leftanglearrow.png.
Updating needle.png.
Updating progress-indeterminate.png.
Updating rightanglearrow.png.
Updating scrollbar-handle-horizontal.png.
Updating scrollbar-handle-transient.png.
Updating scrollbar-handle-vertical.png.
Updating slider-groove.png.
Updating slider-handle.png.
Updating spinner_large.png.
Updating spinner_medium.png.
Updating spinner_small.png.
Updating tab.png.
Updating tab_selected.png.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Styles/Desktop.
Updating ApplicationWindowStyle.qml.
Updating ApplicationWindowStyle.qmlc.
Updating BusyIndicatorStyle.qml.
Updating BusyIndicatorStyle.qmlc.
Updating ButtonStyle.qml.
Updating ButtonStyle.qmlc.
Updating CalendarStyle.qml.
Updating CalendarStyle.qmlc.
Updating CheckBoxStyle.qml.
Updating CheckBoxStyle.qmlc.
Updating ComboBoxStyle.qml.
Updating ComboBoxStyle.qmlc.
Updating FocusFrameStyle.qml.
Updating FocusFrameStyle.qmlc.
Updating GroupBoxStyle.qml.
Updating GroupBoxStyle.qmlc.
Updating MenuBarStyle.qml.
Updating MenuBarStyle.qmlc.
Updating MenuStyle.qml.
Updating MenuStyle.qmlc.
Updating ProgressBarStyle.qml.
Updating ProgressBarStyle.qmlc.
Updating qmldir.
Updating RadioButtonStyle.qml.
Updating RadioButtonStyle.qmlc.
Updating RowItemSingleton.qml.
Updating RowItemSingleton.qmlc.
Updating ScrollViewStyle.qml.
Updating ScrollViewStyle.qmlc.
Updating SliderStyle.qml.
Updating SliderStyle.qmlc.
Updating SpinBoxStyle.qml.
Updating SpinBoxStyle.qmlc.
Updating StatusBarStyle.qml.
Updating StatusBarStyle.qmlc.
Updating SwitchStyle.qml.
Updating SwitchStyle.qmlc.
Updating TableViewStyle.qml.
Updating TableViewStyle.qmlc.
Updating TabViewStyle.qml.
Updating TabViewStyle.qmlc.
Updating TextAreaStyle.qml.
Updating TextAreaStyle.qmlc.
Updating TextFieldStyle.qml.
Updating TextFieldStyle.qmlc.
Updating ToolBarStyle.qml.
Updating ToolBarStyle.qmlc.
Updating ToolButtonStyle.qml.
Updating ToolButtonStyle.qmlc.
Updating TreeViewStyle.qml.
Updating TreeViewStyle.qmlc.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls/Styles/Flat.
Updating qtquickextrasflatplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/PrivateWidgets.
Updating widgetsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
qtquickcontrols2fusionstyleplugin.dll is up to date.
ApplicationWindow.qml is up to date.
BusyIndicator.qml is up to date.
Button.qml is up to date.
ButtonPanel.qml is up to date.
CheckBox.qml is up to date.
CheckDelegate.qml is up to date.
CheckIndicator.qml is up to date.
ComboBox.qml is up to date.
DelayButton.qml is up to date.
Dial.qml is up to date.
Dialog.qml is up to date.
DialogButtonBox.qml is up to date.
Drawer.qml is up to date.
Frame.qml is up to date.
GroupBox.qml is up to date.
HorizontalHeaderView.qml is up to date.
ItemDelegate.qml is up to date.
Label.qml is up to date.
Menu.qml is up to date.
MenuBar.qml is up to date.
MenuBarItem.qml is up to date.
MenuItem.qml is up to date.
MenuSeparator.qml is up to date.
Page.qml is up to date.
PageIndicator.qml is up to date.
Pane.qml is up to date.
plugins.qmltypes is up to date.
Popup.qml is up to date.
ProgressBar.qml is up to date.
qmldir is up to date.
RadioButton.qml is up to date.
RadioDelegate.qml is up to date.
RadioIndicator.qml is up to date.
RangeSlider.qml is up to date.
RoundButton.qml is up to date.
ScrollBar.qml is up to date.
ScrollIndicator.qml is up to date.
Slider.qml is up to date.
SliderGroove.qml is up to date.
SliderHandle.qml is up to date.
SpinBox.qml is up to date.
SplitView.qml is up to date.
SwipeDelegate.qml is up to date.
Switch.qml is up to date.
SwitchDelegate.qml is up to date.
SwitchIndicator.qml is up to date.
TabBar.qml is up to date.
TabButton.qml is up to date.
TextArea.qml is up to date.
TextField.qml is up to date.
ToolBar.qml is up to date.
ToolButton.qml is up to date.
ToolSeparator.qml is up to date.
ToolTip.qml is up to date.
Tumbler.qml is up to date.
VerticalHeaderView.qml is up to date.
qtquickcontrols2imaginestyleplugin.dll is up to date.
ApplicationWindow.qml is up to date.
BusyIndicator.qml is up to date.
Button.qml is up to date.
CheckBox.qml is up to date.
CheckDelegate.qml is up to date.
ComboBox.qml is up to date.
DelayButton.qml is up to date.
Dial.qml is up to date.
Dialog.qml is up to date.
DialogButtonBox.qml is up to date.
Drawer.qml is up to date.
Frame.qml is up to date.
GroupBox.qml is up to date.
HorizontalHeaderView.qml is up to date.
ItemDelegate.qml is up to date.
Label.qml is up to date.
Menu.qml is up to date.
MenuItem.qml is up to date.
MenuSeparator.qml is up to date.
Page.qml is up to date.
PageIndicator.qml is up to date.
Pane.qml is up to date.
plugins.qmltypes is up to date.
Popup.qml is up to date.
ProgressBar.qml is up to date.
qmldir is up to date.
RadioButton.qml is up to date.
RadioDelegate.qml is up to date.
RangeSlider.qml is up to date.
RoundButton.qml is up to date.
ScrollBar.qml is up to date.
ScrollIndicator.qml is up to date.
Slider.qml is up to date.
SpinBox.qml is up to date.
SplitView.qml is up to date.
StackView.qml is up to date.
SwipeDelegate.qml is up to date.
SwipeView.qml is up to date.
Switch.qml is up to date.
SwitchDelegate.qml is up to date.
TabBar.qml is up to date.
TabButton.qml is up to date.
TextArea.qml is up to date.
TextField.qml is up to date.
ToolBar.qml is up to date.
ToolButton.qml is up to date.
ToolSeparator.qml is up to date.
ToolTip.qml is up to date.
Tumbler.qml is up to date.
VerticalHeaderView.qml is up to date.
qtquickcontrols2materialstyleplugin.dll is up to date.
ApplicationWindow.qml is up to date.
BoxShadow.qml is up to date.
BusyIndicator.qml is up to date.
Button.qml is up to date.
CheckBox.qml is up to date.
CheckDelegate.qml is up to date.
CheckIndicator.qml is up to date.
ComboBox.qml is up to date.
CursorDelegate.qml is up to date.
DelayButton.qml is up to date.
Dial.qml is up to date.
Dialog.qml is up to date.
DialogButtonBox.qml is up to date.
Drawer.qml is up to date.
ElevationEffect.qml is up to date.
Frame.qml is up to date.
GroupBox.qml is up to date.
HorizontalHeaderView.qml is up to date.
ItemDelegate.qml is up to date.
Label.qml is up to date.
Menu.qml is up to date.
MenuBar.qml is up to date.
MenuBarItem.qml is up to date.
MenuItem.qml is up to date.
MenuSeparator.qml is up to date.
Page.qml is up to date.
PageIndicator.qml is up to date.
Pane.qml is up to date.
plugins.qmltypes is up to date.
Popup.qml is up to date.
ProgressBar.qml is up to date.
qmldir is up to date.
RadioButton.qml is up to date.
RadioDelegate.qml is up to date.
RadioIndicator.qml is up to date.
RangeSlider.qml is up to date.
RectangularGlow.qml is up to date.
RoundButton.qml is up to date.
ScrollBar.qml is up to date.
ScrollIndicator.qml is up to date.
Slider.qml is up to date.
SliderHandle.qml is up to date.
SpinBox.qml is up to date.
SplitView.qml is up to date.
StackView.qml is up to date.
SwipeDelegate.qml is up to date.
SwipeView.qml is up to date.
Switch.qml is up to date.
SwitchDelegate.qml is up to date.
SwitchIndicator.qml is up to date.
TabBar.qml is up to date.
TabButton.qml is up to date.
TextArea.qml is up to date.
TextField.qml is up to date.
ToolBar.qml is up to date.
ToolButton.qml is up to date.
ToolSeparator.qml is up to date.
ToolTip.qml is up to date.
Tumbler.qml is up to date.
VerticalHeaderView.qml is up to date.
qtquickcontrols2universalstyleplugin.dll is up to date.
ApplicationWindow.qml is up to date.
BusyIndicator.qml is up to date.
Button.qml is up to date.
CheckBox.qml is up to date.
CheckDelegate.qml is up to date.
CheckIndicator.qml is up to date.
ComboBox.qml is up to date.
DelayButton.qml is up to date.
Dial.qml is up to date.
Dialog.qml is up to date.
DialogButtonBox.qml is up to date.
Drawer.qml is up to date.
Frame.qml is up to date.
GroupBox.qml is up to date.
HorizontalHeaderView.qml is up to date.
ItemDelegate.qml is up to date.
Label.qml is up to date.
Menu.qml is up to date.
MenuBar.qml is up to date.
MenuBarItem.qml is up to date.
MenuItem.qml is up to date.
MenuSeparator.qml is up to date.
Page.qml is up to date.
PageIndicator.qml is up to date.
Pane.qml is up to date.
plugins.qmltypes is up to date.
Popup.qml is up to date.
ProgressBar.qml is up to date.
qmldir is up to date.
RadioButton.qml is up to date.
RadioDelegate.qml is up to date.
RadioIndicator.qml is up to date.
RangeSlider.qml is up to date.
RoundButton.qml is up to date.
ScrollBar.qml is up to date.
ScrollIndicator.qml is up to date.
Slider.qml is up to date.
SpinBox.qml is up to date.
SplitView.qml is up to date.
StackView.qml is up to date.
SwipeDelegate.qml is up to date.
Switch.qml is up to date.
SwitchDelegate.qml is up to date.
SwitchIndicator.qml is up to date.
TabBar.qml is up to date.
TabButton.qml is up to date.
TextArea.qml is up to date.
TextField.qml is up to date.
ToolBar.qml is up to date.
ToolButton.qml is up to date.
ToolSeparator.qml is up to date.
ToolTip.qml is up to date.
Tumbler.qml is up to date.
VerticalHeaderView.qml is up to date.
AbstractCheckable.qml is up to date.
AbstractCheckable.qmlc is up to date.
BasicButton.qml is up to date.
BasicButton.qmlc is up to date.
BasicTableView.qml is up to date.
BasicTableView.qmlc is up to date.
CalendarHeaderModel.qml is up to date.
CalendarHeaderModel.qmlc is up to date.
CalendarUtils.js is up to date.
CalendarUtils.jsc is up to date.
ColumnMenuContent.qml is up to date.
ColumnMenuContent.qmlc is up to date.
ContentItem.qml is up to date.
ContentItem.qmlc is up to date.
Control.qml is up to date.
Control.qmlc is up to date.
EditMenu.qml is up to date.
EditMenu.qmlc is up to date.
EditMenu_base.qml is up to date.
EditMenu_base.qmlc is up to date.
FastGlow.qml is up to date.
FastGlow.qmlc is up to date.
FocusFrame.qml is up to date.
FocusFrame.qmlc is up to date.
HoverButton.qml is up to date.
HoverButton.qmlc is up to date.
MenuContentItem.qml is up to date.
MenuContentItem.qmlc is up to date.
MenuContentScroller.qml is up to date.
MenuContentScroller.qmlc is up to date.
MenuItemSubControls.qml is up to date.
MenuItemSubControls.qmlc is up to date.
ModalPopupBehavior.qml is up to date.
ModalPopupBehavior.qmlc is up to date.
qmldir is up to date.
ScrollBar.qml is up to date.
ScrollBar.qmlc is up to date.
ScrollViewHelper.qml is up to date.
ScrollViewHelper.qmlc is up to date.
SourceProxy.qml is up to date.
SourceProxy.qmlc is up to date.
StackView.js is up to date.
StackView.jsc is up to date.
StackViewSlideDelegate.qml is up to date.
StackViewSlideDelegate.qmlc is up to date.
style.js is up to date.
style.jsc is up to date.
Style.qml is up to date.
Style.qmlc is up to date.
SystemPaletteSingleton.qml is up to date.
SystemPaletteSingleton.qmlc is up to date.
TabBar.qml is up to date.
TabBar.qmlc is up to date.
TableViewItemDelegateLoader.qml is up to date.
TableViewItemDelegateLoader.qmlc is up to date.
TableViewSelection.qml is up to date.
TableViewSelection.qmlc is up to date.
TextHandle.qml is up to date.
TextHandle.qmlc is up to date.
TextInputWithHandles.qml is up to date.
TextInputWithHandles.qmlc is up to date.
TextSingleton.qml is up to date.
TextSingleton.qmlc is up to date.
ToolMenuButton.qml is up to date.
ToolMenuButton.qmlc is up to date.
TreeViewItemDelegateLoader.qml is up to date.
TreeViewItemDelegateLoader.qmlc is up to date.
qmldir is up to date.
ApplicationWindowStyle.qml is up to date.
ApplicationWindowStyle.qmlc is up to date.
BasicTableViewStyle.qml is up to date.
BasicTableViewStyle.qmlc is up to date.
BusyIndicatorStyle.qml is up to date.
BusyIndicatorStyle.qmlc is up to date.
ButtonStyle.qml is up to date.
ButtonStyle.qmlc is up to date.
CalendarStyle.qml is up to date.
CalendarStyle.qmlc is up to date.
CheckBoxStyle.qml is up to date.
CheckBoxStyle.qmlc is up to date.
CircularButtonStyle.qml is up to date.
CircularButtonStyle.qmlc is up to date.
CircularGaugeStyle.qml is up to date.
CircularGaugeStyle.qmlc is up to date.
CircularTickmarkLabelStyle.qml is up to date.
CircularTickmarkLabelStyle.qmlc is up to date.
ComboBoxStyle.qml is up to date.
ComboBoxStyle.qmlc is up to date.
CommonStyleHelper.qml is up to date.
CommonStyleHelper.qmlc is up to date.
DelayButtonStyle.qml is up to date.
DelayButtonStyle.qmlc is up to date.
DialStyle.qml is up to date.
DialStyle.qmlc is up to date.
FocusFrameStyle.qml is up to date.
FocusFrameStyle.qmlc is up to date.
GaugeStyle.qml is up to date.
GaugeStyle.qmlc is up to date.
GroupBoxStyle.qml is up to date.
GroupBoxStyle.qmlc is up to date.
HandleStyle.qml is up to date.
HandleStyle.qmlc is up to date.
HandleStyleHelper.qml is up to date.
HandleStyleHelper.qmlc is up to date.
MenuBarStyle.qml is up to date.
MenuBarStyle.qmlc is up to date.
MenuStyle.qml is up to date.
MenuStyle.qmlc is up to date.
PieMenuStyle.qml is up to date.
PieMenuStyle.qmlc is up to date.
ProgressBarStyle.qml is up to date.
ProgressBarStyle.qmlc is up to date.
RadioButtonStyle.qml is up to date.
RadioButtonStyle.qmlc is up to date.
ScrollViewStyle.qml is up to date.
ScrollViewStyle.qmlc is up to date.
SliderStyle.qml is up to date.
SliderStyle.qmlc is up to date.
SpinBoxStyle.qml is up to date.
SpinBoxStyle.qmlc is up to date.
StatusBarStyle.qml is up to date.
StatusBarStyle.qmlc is up to date.
StatusIndicatorStyle.qml is up to date.
StatusIndicatorStyle.qmlc is up to date.
SwitchStyle.qml is up to date.
SwitchStyle.qmlc is up to date.
TableViewStyle.qml is up to date.
TableViewStyle.qmlc is up to date.
TabViewStyle.qml is up to date.
TabViewStyle.qmlc is up to date.
TextAreaStyle.qml is up to date.
TextAreaStyle.qmlc is up to date.
TextFieldStyle.qml is up to date.
TextFieldStyle.qmlc is up to date.
ToggleButtonStyle.qml is up to date.
ToggleButtonStyle.qmlc is up to date.
ToolBarStyle.qml is up to date.
ToolBarStyle.qmlc is up to date.
ToolButtonStyle.qml is up to date.
ToolButtonStyle.qmlc is up to date.
TreeViewStyle.qml is up to date.
TreeViewStyle.qmlc is up to date.
TumblerStyle.qml is up to date.
TumblerStyle.qmlc is up to date.
arrow-down.png is up to date.
arrow-down@2x.png is up to date.
arrow-left.png is up to date.
arrow-left@2x.png is up to date.
arrow-right.png is up to date.
arrow-right@2x.png is up to date.
arrow-up.png is up to date.
arrow-up@2x.png is up to date.
button.png is up to date.
button_down.png is up to date.
check.png is up to date.
check@2x.png is up to date.
editbox.png is up to date.
focusframe.png is up to date.
groupbox.png is up to date.
header.png is up to date.
knob.png is up to date.
leftanglearrow.png is up to date.
needle.png is up to date.
progress-indeterminate.png is up to date.
rightanglearrow.png is up to date.
scrollbar-handle-horizontal.png is up to date.
scrollbar-handle-transient.png is up to date.
scrollbar-handle-vertical.png is up to date.
slider-groove.png is up to date.
slider-handle.png is up to date.
spinner_large.png is up to date.
spinner_medium.png is up to date.
spinner_small.png is up to date.
tab.png is up to date.
tab_selected.png is up to date.
ApplicationWindowStyle.qml is up to date.
ApplicationWindowStyle.qmlc is up to date.
BusyIndicatorStyle.qml is up to date.
BusyIndicatorStyle.qmlc is up to date.
ButtonStyle.qml is up to date.
ButtonStyle.qmlc is up to date.
CalendarStyle.qml is up to date.
CalendarStyle.qmlc is up to date.
CheckBoxStyle.qml is up to date.
CheckBoxStyle.qmlc is up to date.
ComboBoxStyle.qml is up to date.
ComboBoxStyle.qmlc is up to date.
FocusFrameStyle.qml is up to date.
FocusFrameStyle.qmlc is up to date.
GroupBoxStyle.qml is up to date.
GroupBoxStyle.qmlc is up to date.
MenuBarStyle.qml is up to date.
MenuBarStyle.qmlc is up to date.
MenuStyle.qml is up to date.
MenuStyle.qmlc is up to date.
ProgressBarStyle.qml is up to date.
ProgressBarStyle.qmlc is up to date.
qmldir is up to date.
RadioButtonStyle.qml is up to date.
RadioButtonStyle.qmlc is up to date.
RowItemSingleton.qml is up to date.
RowItemSingleton.qmlc is up to date.
ScrollViewStyle.qml is up to date.
ScrollViewStyle.qmlc is up to date.
SliderStyle.qml is up to date.
SliderStyle.qmlc is up to date.
SpinBoxStyle.qml is up to date.
SpinBoxStyle.qmlc is up to date.
StatusBarStyle.qml is up to date.
StatusBarStyle.qmlc is up to date.
SwitchStyle.qml is up to date.
SwitchStyle.qmlc is up to date.
TableViewStyle.qml is up to date.
TableViewStyle.qmlc is up to date.
TabViewStyle.qml is up to date.
TabViewStyle.qmlc is up to date.
TextAreaStyle.qml is up to date.
TextAreaStyle.qmlc is up to date.
TextFieldStyle.qml is up to date.
TextFieldStyle.qmlc is up to date.
ToolBarStyle.qml is up to date.
ToolBarStyle.qmlc is up to date.
ToolButtonStyle.qml is up to date.
ToolButtonStyle.qmlc is up to date.
TreeViewStyle.qml is up to date.
TreeViewStyle.qmlc is up to date.
qtquickextrasflatplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\QtQuick\Extras...
Creating C:/War3Build/b6k/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Extras/Private.
Updating CircularButton.qml.
Updating CircularButton.qmlc.
Updating CircularButtonStyleHelper.qml.
Updating CircularButtonStyleHelper.qmlc.
Updating CircularTickmarkLabel.qml.
Updating CircularTickmarkLabel.qmlc.
Updating Handle.qml.
Updating Handle.qmlc.
Updating PieMenuIcon.qml.
Updating PieMenuIcon.qmlc.
Updating qmldir.
Updating TextSingleton.qml.
Updating TextSingleton.qmlc.
Updating qtquickextrasplugin.dll.
Updating CircularGauge.qml.
Updating CircularGauge.qmlc.
Updating DelayButton.qml.
Updating DelayButton.qmlc.
Updating Dial.qml.
Updating Dial.qmlc.
Updating Gauge.qml.
Updating Gauge.qmlc.
Updating PieMenu.qml.
Updating PieMenu.qmlc.
Updating plugins.qmltypes.
Updating qmldir.
Updating StatusIndicator.qml.
Updating StatusIndicator.qmlc.
Updating ToggleButton.qml.
Updating ToggleButton.qmlc.
Updating Tumbler.qml.
Updating Tumbler.qmlc.
Updating TumblerColumn.qml.
Updating TumblerColumn.qmlc.
Skipping D:\Qt\5.15.2\msvc2019\qml\QtQuick\Extras\designer.
CircularButton.qml is up to date.
CircularButton.qmlc is up to date.
CircularButtonStyleHelper.qml is up to date.
CircularButtonStyleHelper.qmlc is up to date.
CircularTickmarkLabel.qml is up to date.
CircularTickmarkLabel.qmlc is up to date.
Handle.qml is up to date.
Handle.qmlc is up to date.
PieMenuIcon.qml is up to date.
PieMenuIcon.qmlc is up to date.
qmldir is up to date.
TextSingleton.qml is up to date.
TextSingleton.qmlc is up to date.
Creating C:\War3Build\b6k\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\translations...
Creating qt_ar.qm...
Creating qt_bg.qm...
Creating qt_ca.qm...
Creating qt_cs.qm...
Creating qt_da.qm...
Creating qt_de.qm...
Creating qt_en.qm...
Creating qt_es.qm...
Creating qt_fi.qm...
Creating qt_fr.qm...
Creating qt_gd.qm...
Creating qt_he.qm...
Creating qt_hu.qm...
Creating qt_it.qm...
Creating qt_ja.qm...
Creating qt_ko.qm...

Creating qt_lv.qm...

Creating qt_pl.qm...

Creating qt_ru.qm...

Creating qt_sk.qm...

Creating qt_tr.qm...

Creating qt_uk.qm...

Creating qt_zh_TW.qm...

BOT_BUILD_OK

```

## git apply

在干净的 3a3f813 工作树上执行。

git apply --check 退出码 0。原样输出：

```

```

git apply 退出码 0。原样输出：

```
D:/Qt/workspace/War3Analysis/patches/refactor-batch1e/K1-loadmatch-split.diff:406: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1e/K1-loadmatch-split.diff:4306: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1e/K1-loadmatch-split.diff:4347: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1e/K1-loadmatch-split.diff:4355: trailing whitespace.
    
D:/Qt/workspace/War3Analysis/patches/refactor-batch1e/K1-loadmatch-split.diff:4372: trailing whitespace.
    
warning: squelched 3 whitespace errors
warning: 8 lines add whitespace errors.

```

应用后的 include/matchstatsprovider.h、include/matchstatsprovider_load.h、src/matchstatsprovider.cpp、src/matchstatsprovider_load.cpp 与拆分工作树逐字节相同。
