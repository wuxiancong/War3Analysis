# Grok Batch 1g 交付说明

基线 War3Launcher main@389f164。主仓库没有改，没有提交，没有推送。

补丁在 `core.autocrlf=true` 的检出里生成：工作区是 CRLF，`git diff` 写出 LF 补丁。

## 内容

- `G1-launcher-roommanager-split.diff`
- `tools/split_batch1g.py`、`tools/verify_batch1g.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1g.py --root <干净的 War3Launcher 检出> --diff G1-launcher-roommanager-split.diff
python tools/verify_batch1g.py --baseline-cpp <基线 RoomManager.cpp> --split-root <拆分后的树> --baseline-header <基线 RoomManager.h>
```

## MSVC 编译

构建目录 `build\Desktop_Qt_5_15_2_MSVC_32bit_Release`，Ninja `-j2`，目标 `War3Launcher`。退出码 0。原样输出：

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
-- >> Automation test hooks (ENABLE_TEST_HOOKS): OFF
-- Final Hook Exports:
	initialize
	getHookStatus
	installAllHooks
	uninstallAllHooks
	isWar3HookInitialized
	getOriginalGameChatInputLogicInGame
-- >> Translation enabled. Prefix: War3Launcher_ | Mode: MODE_2
-- [AutoDeploy] 成功定位 v145 运行库路径: C:/Program Files (x86)/Microsoft Visual Studio/18/BuildTools/VC/Redist/MSVC/14.52.37025/x86/Microsoft.VC145.CRT
-- Configuring done (4.9s)
-- Generating done (1.6s)
-- Build files have been written to: C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release
[1/173] Automatic MOC and UIC for target War3Hook
[2/173] Automatic MOC and UIC for target War3Tester
[3/173] Automatic MOC and UIC for target War3Load
[4/173] Automatic RCC for analyzer.qrc
[5/173] Automatic MOC and UIC for target PerformanceMonitor
[6/173] Building CXX object CMakeFiles\War3Hook.dir\War3Hook_autogen\mocs_compilation.cpp.obj
[7/173] Building CXX object CMakeFiles\War3Hook.dir\logger\war3log.cpp.obj
[8/173] Building CXX object CMakeFiles\War3Hook.dir\logger\war3loga.cpp.obj
[9/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_globals.cpp.obj
[10/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook.cpp.obj
[11/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets.cpp.obj
[12/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_gfx.cpp.obj
[13/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_engine.cpp.obj
[14/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui.cpp.obj
[15/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet.cpp.obj
[16/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_mainmenu.cpp.obj
[17/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_ingame.cpp.obj
[18/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby.cpp.obj
[19/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_bnet.cpp.obj
[20/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_list.cpp.obj
[21/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_ingame.cpp.obj
[22/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_jass.cpp.obj
[23/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_net.cpp.obj
[24/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_storm.cpp.obj
[25/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto.cpp.obj
[26/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_bncs.cpp.obj
[27/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_w3gs.cpp.obj
[28/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process.cpp.obj
[29/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process_commands.cpp.obj
[30/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process_hero.cpp.obj
[31/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process_room.cpp.obj
[32/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process_util.cpp.obj
[33/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process_version.cpp.obj
[34/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ipc.cpp.obj
[35/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ai.cpp.obj
[36/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_watchdog.cpp.obj
[37/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay.cpp.obj
[38/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_threads.cpp.obj
[39/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_widgets.cpp.obj
[40/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_physics.cpp.obj
[41/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_hud.cpp.obj
[42/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_panels.cpp.obj
[43/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_game.cpp.obj
[44/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_memhud.cpp.obj
[45/173] Building CXX object CMakeFiles\War3Load.dir\War3Load_autogen\mocs_compilation.cpp.obj
[46/173] Building CXX object CMakeFiles\War3Load.dir\logger\war3log.cpp.obj
[47/173] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_translate_send.cpp.obj
[48/173] Building CXX object CMakeFiles\War3Load.dir\logger\war3loga.cpp.obj
[49/173] Building CXX object CMakeFiles\War3Load.dir\loader\war3load.cpp.obj
[50/173] Building CXX object CMakeFiles\War3Load.dir\loader\war3version.cpp.obj
[51/173] Building CXX object CMakeFiles\War3Load.dir\loader\war3load_functions.cpp.obj
[52/173] Building CXX object CMakeFiles\War3Load.dir\loader\war3load_dep.cpp.obj
[53/173] Building CXX object tester\CMakeFiles\War3Tester.dir\War3Tester_autogen\mocs_compilation.cpp.obj
[54/173] Building CXX object tester\CMakeFiles\War3Tester.dir\analyzer_main.cpp.obj
[55/173] Building CXX object tester\CMakeFiles\War3Tester.dir\PerformanceAnalysisModel.cpp.obj
[56/173] Building RC object tester\CMakeFiles\War3Tester.dir\analyzer.rc.res
[57/173] Building CXX object tester\CMakeFiles\War3Tester.dir\War3Tester_autogen\EWIEGA46WW\qrc_analyzer.cpp.obj
[58/173] Building CXX object tester\CMakeFiles\War3Tester.dir\AiTestProvider.cpp.obj
[59/173] Building CXX object tester\CMakeFiles\PerformanceMonitor.dir\PerformanceMonitor_autogen\mocs_compilation.cpp.obj
[60/173] Building CXX object tester\CMakeFiles\PerformanceMonitor.dir\PerformanceMonitor.cpp.obj
[61/173] Linking CXX shared library load.dll
[62/173] Linking CXX static library tester\PerformanceMonitor.lib
[63/173] Linking CXX executable War3Tester.exe
C:\War3Build\g1g\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Tester.exe 32 bit, release executable [QML]
Scanning C:\War3Build\g1g\tester:
QML imports:
  'QtQuick' D:\Qt\5.15.2\msvc2019\qml\QtQuick.2
  'QtQuick.Controls' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2
  'QtQuick.Layouts' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Layouts
  'QtQml' D:\Qt\5.15.2\msvc2019\qml\QtQml
  'QtQuick.Templates' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Templates.2
  'QtQml.Models' D:\Qt\5.15.2\msvc2019\qml\QtQml\Models.2
  'QtQml.WorkerScript' D:\Qt\5.15.2\msvc2019\qml\QtQml\WorkerScript.2
  'QtQuick.Window' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Window.2
  'QtQuick.Controls.Fusion' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Fusion
  'QtQuick.Controls.Imagine' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Imagine
  'QtGraphicalEffects' D:\Qt\5.15.2\msvc2019\qml\QtGraphicalEffects
  'QtGraphicalEffects/private' D:\Qt\5.15.2\msvc2019\qml\QtGraphicalEffects\private
  'QtQuick.Controls.Material' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Material
  'QtQuick.Controls.Universal' D:\Qt\5.15.2\msvc2019\qml\QtQuick\Controls.2\Universal
Adding Qt5Svg Qt5Widgets for qsvgicon.dll
Direct dependencies: Qt5Core Qt5Gui Qt5Qml
All dependencies   : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick
To be deployed     : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick Qt5Svg Qt5Widgets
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
Updating Qt5Svg.dll.
Updating Qt5Widgets.dll.
Updating libGLESv2.dll.
Updating libEGL.dll.
Updating d3dcompiler_47.dll.
Updating opengl32sw.dll.
Updating vc_redist.x86.exe.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/bearer.
Updating qgenericbearer.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/iconengines.
Updating qsvgicon.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/imageformats.
Updating qgif.dll.
Updating qicns.dll.
Updating qico.dll.
Updating qjpeg.dll.
Updating qsvg.dll.
Updating qtga.dll.
Updating qtiff.dll.
Updating qwbmp.dll.
Updating qwebp.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/platforms.
Updating qwindows.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/qmltooling.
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
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/scenegraph.
Updating qsgd3d12backend.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/styles.
Updating qwindowsvistastyle.dll.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick.2.
Updating qtquick2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:\War3Build\g1g\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\QtQuick...
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Fusion.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Imagine.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Material.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Universal.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Layouts.
Updating qquicklayoutsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml.
Updating qmlplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/Models.2.
Updating modelsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/RemoteObjects.
Updating qtqmlremoteobjects.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/StateMachine.
Updating qtqmlstatemachine.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/WorkerScript.2.
Updating workerscriptplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Templates.2.
Updating qtquicktemplates2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
modelsplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
workerscriptplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Window.2.
Updating windowplugin.dll.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects/private.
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
[64/173] Linking CXX shared library hook.dll
[65/173] Automatic MOC and UIC for target War3Launcher
[66/173] Scanning sources and updating War3Launcher_zh_TW.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_zh_TW.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_zh_TW.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[67/173] Scanning sources and updating War3Launcher_zh_CN.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_zh_CN.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_zh_CN.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[68/173] Scanning sources and updating War3Launcher_en.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_en.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_en.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[69/173] Scanning sources and updating War3Launcher_ru.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ru.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ru.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[70/173] Scanning sources and updating War3Launcher_es.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_es.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_es.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[71/173] Scanning sources and updating War3Launcher_de.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_de.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_de.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[72/173] Scanning sources and updating War3Launcher_fr.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_fr.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_fr.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[73/173] Scanning sources and updating War3Launcher_it.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_it.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_it.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[74/173] Scanning sources and updating War3Launcher_ja.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ja.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ja.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[75/173] Scanning sources and updating War3Launcher_ko.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ko.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ko.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[76/173] Scanning sources and updating War3Launcher_th.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_th.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_th.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[77/173] Scanning sources and updating War3Launcher_vi.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_vi.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_vi.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[78/173] Scanning sources and updating War3Launcher_pl.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_pl.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_pl.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[79/173] Scanning sources and updating War3Launcher_pt.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_pt.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_pt.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[80/173] Scanning sources and updating War3Launcher_uk.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_uk.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_uk.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[81/173] Scanning sources and updating War3Launcher_ar.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ar.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ar.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[82/173] Scanning sources and updating War3Launcher_ca.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ca.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 71 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ca.qm'...
    Generated 2072 translation(s) (2001 finished and 71 unfinished)
    Ignored 112 untranslated source text(s)
[83/173] Scanning sources and updating War3Launcher_bg.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_bg.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 72 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_bg.qm'...
    Generated 2073 translation(s) (2001 finished and 72 unfinished)
    Ignored 111 untranslated source text(s)
[84/173] Scanning sources and updating War3Launcher_da.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_da.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_da.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[85/173] Scanning sources and updating War3Launcher_cs.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_cs.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_cs.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[86/173] Scanning sources and updating War3Launcher_fi.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_fi.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_fi.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[87/173] Scanning sources and updating War3Launcher_gd.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_gd.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_gd.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[88/173] Scanning sources and updating War3Launcher_he.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_he.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 72 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_he.qm'...
    Generated 2073 translation(s) (2001 finished and 72 unfinished)
    Ignored 111 untranslated source text(s)
[89/173] Scanning sources and updating War3Launcher_hu.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_hu.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_hu.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[90/173] Scanning sources and updating War3Launcher_sk.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_sk.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_sk.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[91/173] Scanning sources and updating War3Launcher_lv.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_lv.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_lv.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[92/173] Scanning sources and updating War3Launcher_uz.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_uz.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_uz.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[93/173] Scanning sources and updating War3Launcher_tr.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_tr.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_tr.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[94/173] Automatic RCC for qml.qrc
[95/173] Automatic RCC for utils.qrc
[96/173] Generating qrc_translations_generated.cpp
[97/173] Automatic RCC for images.qrc
[98/173] Building RC object CMakeFiles\War3Launcher.dir\resource.rc.res
[99/173] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\mocs_compilation.cpp.obj
[100/173] Building CXX object CMakeFiles\War3Launcher.dir\main.cpp.obj
[101/173] Building CXX object CMakeFiles\War3Launcher.dir\SingleApplication.cpp.obj
[102/173] Building CXX object CMakeFiles\War3Launcher.dir\GlobalConfig.cpp.obj
[103/173] Building CXX object CMakeFiles\War3Launcher.dir\handlers\LogHandler.cpp.obj
[104/173] Building CXX object CMakeFiles\War3Launcher.dir\monitors\DataMonitor.cpp.obj
[105/173] Building CXX object CMakeFiles\War3Launcher.dir\monitors\CrashMonitor.cpp.obj
[106/173] Building CXX object CMakeFiles\War3Launcher.dir\monitors\GameMonitor.cpp.obj
[107/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\PingHelper.cpp.obj
[108/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\FileHelper.cpp.obj
[109/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\DebugHelper.cpp.obj
[110/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\PathHelper.cpp.obj
[111/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\UiRemoteHelper.cpp.obj
[112/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\BnetVersionCheckHelper.cpp.obj
[113/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\StringHelper.cpp.obj
[114/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\ProcessHelper.cpp.obj
[115/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\KeyboardHelper.cpp.obj
[116/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\HardwareHelper.cpp.obj
[117/173] Building CXX object CMakeFiles\War3Launcher.dir\helpers\DotaHeroHelper.cpp.obj
[118/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\WmiWorker.cpp.obj
[119/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\CrashWorker.cpp.obj
[120/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\DebugWorker.cpp.obj
[121/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\UpdatesWorker.cpp.obj
[122/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\VisualPCWorker.cpp.obj
[123/173] Building CXX object CMakeFiles\War3Launcher.dir\workers\MapVerifyWorker.cpp.obj
[124/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\IpcManager.cpp.obj
[125/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\MapManager.cpp.obj
[126/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\ChatManager.cpp.obj
[127/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager.cpp.obj
[128/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Requests.cpp.obj
[129/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Receive.cpp.obj
[130/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Players.cpp.obj
[131/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_State.cpp.obj
[132/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager_Properties.cpp.obj
[133/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\GameManager.cpp.obj
[134/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\HookManager.cpp.obj
[135/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\ImageManager.cpp.obj
[136/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\ThreadManager.cpp.obj
[137/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager.cpp.obj
[138/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager.cpp.obj
[139/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\CaptchaManager.cpp.obj
[140/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
[141/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Turn.cpp.obj
[142/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Ipc.cpp.obj
[143/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Chat.cpp.obj
[144/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Responses.cpp.obj
[145/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
[146/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Receive.cpp.obj
[147/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Timers.cpp.obj
[148/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
[149/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\UpdatesManager.cpp.obj
[150/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\VersionManager.cpp.obj
[151/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\LanguageManager.cpp.obj
[152/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\RegisterManager.cpp.obj
[153/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager.cpp.obj
[154/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\TranslateManager.cpp.obj
[155/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\AnimationManager.cpp.obj
[156/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\PermissionManager.cpp.obj
[157/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiControlManager.cpp.obj
C:\War3Build\g1g\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1g\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[158/173] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiRemoteCommands.cpp.obj
[159/173] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnetSrp3Function.cpp.obj
[160/173] Building CXX object CMakeFiles\War3Launcher.dir\functions\BigintFunction.cpp.obj
[161/173] Building CXX object CMakeFiles\War3Launcher.dir\functions\IconicThumbnail.cpp.obj
[162/173] Building CXX object CMakeFiles\War3Launcher.dir\functions\MainUIFunction.cpp.obj
[163/173] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnethashFunction.cpp.obj
[164/173] Building CXX object CMakeFiles\War3Launcher.dir\extractors\JassExtractor.cpp.obj
[165/173] Building CXX object CMakeFiles\War3Launcher.dir\detectors\NetworkDetector.cpp.obj
[166/173] Building CXX object CMakeFiles\War3Launcher.dir\detectors\ChinaIPDetector.cpp.obj
[167/173] Building CXX object CMakeFiles\War3Launcher.dir\blockers\SystemHotkeyBlocker.cpp.obj
[168/173] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
[169/173] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[170/173] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[171/173] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
[172/173] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[173/173] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线对照编译原样输出：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
=== baseline RoomManager.cpp ===
RoomManager.cpp
=== baseline AiControlManager.cpp ===
AiControlManager.cpp
C:\War3Build\g1g\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1g\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。配置原样输出：

```
-- The CXX compiler identification is GNU 8.1.0
-- Detecting CXX compiler ABI info
-- Detecting CXX compiler ABI info - done
-- Check for working CXX compiler: D:/Qt/Tools/mingw810_32/bin/g++.exe - skipped
-- Detecting CXX compile features
-- Detecting CXX compile features - done
-- >> Automation test hooks (ENABLE_TEST_HOOKS): OFF
-- Final Hook Exports:
	initialize
	getHookStatus
	installAllHooks
	uninstallAllHooks
	isWar3HookInitialized
	getOriginalGameChatInputLogicInGame
-- >> Translation enabled. Prefix: War3Launcher_ | Mode: MODE_2
-- Configuring done (5.1s)
-- Generating done (1.9s)
CMake Warning:
  Manually-specified variables were not used by the project:

    CMAKE_C_COMPILER


-- Build files have been written to: C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release
```

六个动过的 `.cpp` 编成 `.obj` 的原样输出：

```
ninja: Entering directory `C:\War3Build\g1g\build\Desktop_Qt_5_15_2_MinGW_32bit_Release'
[1/103] Automatic MOC and UIC for target War3Hook
[2/103] Automatic MOC and UIC for target War3Load
[3/103] Automatic MOC and UIC for target PerformanceMonitor
[4/103] Automatic MOC and UIC for target War3Tester
[5/103] Building CXX object CMakeFiles/War3Hook.dir/War3Hook_autogen/mocs_compilation.cpp.obj
[6/103] Building CXX object CMakeFiles/War3Hook.dir/logger/war3log.cpp.obj
[7/103] Automatic RCC for analyzer.qrc
[8/103] Building CXX object CMakeFiles/War3Hook.dir/logger/war3loga.cpp.obj
[9/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_globals.cpp.obj
[10/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_gfx.cpp.obj
[11/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui.cpp.obj
[12/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_offsets.cpp.obj
[13/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_engine.cpp.obj
[14/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_bnet.cpp.obj
[15/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_ingame.cpp.obj
[16/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ui_mainmenu.cpp.obj
[17/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby.cpp.obj
[18/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_bnet.cpp.obj
[19/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook.cpp.obj
[20/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_ingame.cpp.obj
[21/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_lobby_list.cpp.obj
[22/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_storm.cpp.obj
[23/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_net.cpp.obj
[24/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_jass.cpp.obj
[25/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto.cpp.obj
[26/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_w3gs.cpp.obj
[27/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process.cpp.obj
[28/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_proto_bncs.cpp.obj
[29/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_hero.cpp.obj
[30/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_room.cpp.obj
[31/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_util.cpp.obj
[32/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_commands.cpp.obj
[33/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_process_version.cpp.obj
[34/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_watchdog.cpp.obj
[35/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ipc.cpp.obj
[36/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_widgets.cpp.obj
[37/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_physics.cpp.obj
[38/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay.cpp.obj
[39/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_hud.cpp.obj
C:/War3Build/g1g/hooker/war3hook_overlay_hud.cpp: In function 'void drawGamePingHud(void**)':
C:/War3Build/g1g/hooker/war3hook_overlay_hud.cpp:282:17: warning: unused variable 'panelHeight' [-Wunused-variable]
     const float panelHeight = 26.0f * scaleY;
                 ^~~~~~~~~~~
[40/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_threads.cpp.obj
[41/103] Building CXX object CMakeFiles/War3Load.dir/War3Load_autogen/mocs_compilation.cpp.obj
[42/103] Building CXX object CMakeFiles/War3Load.dir/logger/war3log.cpp.obj
[43/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_game.cpp.obj
[44/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_overlay_panels.cpp.obj
[45/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_translate_send.cpp.obj
[46/103] Building CXX object CMakeFiles/War3Load.dir/logger/war3loga.cpp.obj
[47/103] Building CXX object CMakeFiles/War3Load.dir/loader/war3load.cpp.obj
[48/103] Building CXX object CMakeFiles/War3Load.dir/loader/war3version.cpp.obj
[49/103] Building CXX object CMakeFiles/War3Load.dir/loader/war3load_functions.cpp.obj
[50/103] Building CXX object CMakeFiles/War3Load.dir/loader/war3load_dep.cpp.obj
[51/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_memhud.cpp.obj
C:/War3Build/g1g/hooker/war3hook_memhud.cpp: In function 'void drawAiHud(void**)':
C:/War3Build/g1g/hooker/war3hook_memhud.cpp:1832:21: warning: unused variable 'now' [-Wunused-variable]
     const ULONGLONG now = GetTickCount64();
                     ^~~
[52/103] Building CXX object tester/CMakeFiles/War3Tester.dir/War3Tester_autogen/mocs_compilation.cpp.obj
[53/103] Building RC object tester/CMakeFiles/War3Tester.dir/analyzer.rc.obj
[54/103] Building CXX object tester/CMakeFiles/War3Tester.dir/War3Tester_autogen/EWIEGA46WW/qrc_analyzer.cpp.obj
[55/103] Building CXX object tester/CMakeFiles/War3Tester.dir/analyzer_main.cpp.obj
C:/War3Build/g1g/tester/analyzer_main.cpp:13: warning: "NOMINMAX" redefined
 #define NOMINMAX
 
In file included from D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/i686-w64-mingw32/bits/c++config.h:508,
                 from D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/type_traits:38,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qglobal.h:45,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qatomic.h:41,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qvariant.h:43,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qabstractitemmodel.h:43,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/QAbstractListModel:1,
                 from C:/War3Build/g1g/tester/PerformanceAnalysisModel.h:3,
                 from C:/War3Build/g1g/tester/analyzer_main.cpp:1:
D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/i686-w64-mingw32/bits/os_defines.h:45: note: this is the location of the previous definition
 #define NOMINMAX 1
 
[56/103] Building CXX object tester/CMakeFiles/War3Tester.dir/PerformanceAnalysisModel.cpp.obj
[57/103] Linking CXX shared library load.dll
[58/103] Building CXX object tester/CMakeFiles/PerformanceMonitor.dir/PerformanceMonitor_autogen/mocs_compilation.cpp.obj
[59/103] Building CXX object tester/CMakeFiles/War3Tester.dir/AiTestProvider.cpp.obj
C:/War3Build/g1g/tester/AiTestProvider.cpp:23: warning: "NOMINMAX" redefined
 #define NOMINMAX
 
In file included from D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/i686-w64-mingw32/bits/c++config.h:508,
                 from D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/type_traits:38,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qglobal.h:45,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qiterator.h:43,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/qmap.h:43,
                 from D:/Qt/5.15.2/mingw81_32/include/QtCore/QMap:1,
                 from C:/War3Build/g1g/tester/AiTestProvider.h:4,
                 from C:/War3Build/g1g/tester/AiTestProvider.cpp:1:
D:/Qt/Tools/mingw810_32/lib/gcc/i686-w64-mingw32/8.1.0/include/c++/i686-w64-mingw32/bits/os_defines.h:45: note: this is the location of the previous definition
 #define NOMINMAX 1
 
[60/103] Building CXX object tester/CMakeFiles/PerformanceMonitor.dir/PerformanceMonitor.cpp.obj
[61/103] Linking CXX static library tester\libPerformanceMonitor.a
[62/103] Building CXX object CMakeFiles/War3Hook.dir/hooker/war3hook_ai.cpp.obj
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4607:
C:/War3Build/g1g/hooker/war3hook_ai_score.inl:151:1: warning: multi-line comment [-Wcomment]
 // 目录：hook.dll 同目录 records\block\<英雄缩写>\
 ^
C:/War3Build/g1g/hooker/war3hook_ai.cpp: In function 'void aiTickRoutine(ULONGLONG)':
C:/War3Build/g1g/hooker/war3hook_ai.cpp:2280:11: warning: variable 'bestEnemyPred' set but not used [-Wunused-but-set-variable]
     float bestEnemyPred = 0.0f, bestEnemyPredNow = 0.0f, bestEnemyTime = 0.0f, bestEnemyDmg = 0.0f;
           ^~~~~~~~~~~~~
C:/War3Build/g1g/hooker/war3hook_ai.cpp:2282:11: warning: variable 'bestAllyPred' set but not used [-Wunused-but-set-variable]
     float bestAllyPred = 0.0f, bestAllyPredNow = 0.0f, bestAllyTime = 0.0f, bestAllyDmg = 0.0f;
           ^~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4612:
C:/War3Build/g1g/hooker/war3hook_ai_jungle_common.inl: In function 'bool aiJungleCampHasBigCreep(float, float)':
C:/War3Build/g1g/hooker/war3hook_ai_jungle_common.inl:622:24: warning: unused variable 'tid' [-Wunused-variable]
         const uint32_t tid = std::get<1>(hc);
                        ^~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4621:
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl: In function 'bool aiAxeModeAreaSwitch(AiAxeTick&)':
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl:1664:16: warning: unused variable 'f5SmallAvail' [-Wunused-variable]
     const bool f5SmallAvail = (aiJungleCampAlive(f5Only[0]) > 0 && !aiJungleCampHasBigCreep(kAiAxeAreas[1].campX[0], kAiAxeAreas[1].campY[0]));
                ^~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4621:
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl: In function 'bool aiAxeSenseArea(AiAxeTick&)':
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl:1754:10: warning: variable 'justClearedCamp' set but not used [-Wunused-but-set-variable]
     bool justClearedCamp = false;
          ^~~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4621:
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl: In function 'bool aiAxeModePull(AiAxeTick&)':
C:/War3Build/g1g/hooker/war3hook_ai_jungle_axe.inl:3023:16: warning: unused variable 'blinkSprint' [-Wunused-variable]
     const bool blinkSprint = (!hasBlink && clock >= 525.0f);
                ^~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4624:
C:/War3Build/g1g/hooker/war3hook_ai_courier_pull.inl: At global scope:
C:/War3Build/g1g/hooker/war3hook_ai_courier_pull.inl:241:13: warning: 'void aiCPullAttackHero(float, float)' defined but not used [-Wunused-function]
 static void aiCPullAttackHero(float x, float y)
             ^~~~~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4615:
C:/War3Build/g1g/hooker/war3hook_ai_tranquil.inl:131:13: warning: 'bool aiTranqNeedWalkToTrees(const AiHeroCtx&, float*, float*)' defined but not used [-Wunused-function]
 static bool aiTranqNeedWalkToTrees(const AiHeroCtx &c, float *outX, float *outY)
             ^~~~~~~~~~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4613:
C:/War3Build/g1g/hooker/war3hook_ai_combat_eval.inl:63:14: warning: 'float aiMagicMult683(float)' defined but not used [-Wunused-function]
 static float aiMagicMult683(float magicRes)
              ^~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4612:
C:/War3Build/g1g/hooker/war3hook_ai_jungle_common.inl:1223:13: warning: 'void aiJungleWaveRecordSkill(int, uint8_t)' defined but not used [-Wunused-function]
 static void aiJungleWaveRecordSkill(int box, uint8_t bit)
             ^~~~~~~~~~~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4611:
C:/War3Build/g1g/hooker/war3hook_ai_pull_exp.inl:654:13: warning: 'bool aiPullExpQuery(const char*, const char*, const char*, const char*, int, const char*, uint16_t, uint8_t, AiPullExpAdvice*)' defined but not used [-Wunused-function]
 static bool aiPullExpQuery(const char *mapVer, const char *ruleVer, const char *hero, const char *camp,
             ^~~~~~~~~~~~~~
C:/War3Build/g1g/hooker/war3hook_ai_pull_exp.inl:604:13: warning: 'void aiPullExpReset()' defined but not used [-Wunused-function]
 static void aiPullExpReset()
             ^~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4610:
C:/War3Build/g1g/hooker/war3hook_ai_lane_front.inl:229:13: warning: 'bool aiBotSideShopAllowed(int)' defined but not used [-Wunused-function]
 static bool aiBotSideShopAllowed(int myTeam)
             ^~~~~~~~~~~~~~~~~~~~
In file included from C:/War3Build/g1g/hooker/war3hook_ai.cpp:4606:
C:/War3Build/g1g/hooker/war3hook_ai_tactics.inl:2612:21: warning: 'AiTacticStep aiStepAttack(uint32_t, uint32_t)' defined but not used [-Wunused-function]
 static AiTacticStep aiStepAttack(uint32_t unit, uint32_t delay)
                     ^~~~~~~~~~~~
[63/103] Linking CXX executable War3Tester.exe
C:\War3Build\g1g\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Tester.exe 32 bit, release executable [QML]
Scanning C:\War3Build\g1g\tester:
QML imports:
  'QtQuick' D:\Qt\5.15.2\mingw81_32\qml\QtQuick.2
  'QtQuick.Controls' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2
  'QtQuick.Layouts' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Layouts
  'QtQml' D:\Qt\5.15.2\mingw81_32\qml\QtQml
  'QtQuick.Templates' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Templates.2
  'QtQml.Models' D:\Qt\5.15.2\mingw81_32\qml\QtQml\Models.2
  'QtQml.WorkerScript' D:\Qt\5.15.2\mingw81_32\qml\QtQml\WorkerScript.2
  'QtQuick.Window' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Window.2
  'QtQuick.Controls.Fusion' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2\Fusion
  'QtQuick.Controls.Imagine' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2\Imagine
  'QtGraphicalEffects' D:\Qt\5.15.2\mingw81_32\qml\QtGraphicalEffects
  'QtGraphicalEffects/private' D:\Qt\5.15.2\mingw81_32\qml\QtGraphicalEffects\private
  'QtQuick.Controls.Material' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2\Material
  'QtQuick.Controls.Universal' D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2\Universal
Adding Qt5Svg Qt5Widgets for qsvgicon.dll
Direct dependencies: Qt5Core Qt5Gui Qt5Qml
All dependencies   : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick
To be deployed     : Qt5Core Qt5Gui Qt5Network Qt5Qml Qt5Quick Qt5Svg Qt5Widgets
Updating Qt5QmlModels.dll.
Updating Qt5QmlWorkerScript.dll.
Updating Qt5QuickControls2.dll.
Updating Qt5QuickTemplates2.dll.
Updating Qt5RemoteObjects.dll.
Updating Qt5Core.dll.
Updating Qt5Gui.dll.
Updating Qt5Network.dll.
Updating Qt5Qml.dll.
Updating Qt5Quick.dll.
Updating Qt5Svg.dll.
Updating Qt5Widgets.dll.
Updating libGLESv2.dll.
Updating libEGL.dll.
Updating D3Dcompiler_47.dll.
Updating opengl32sw.dll.
Updating libgcc_s_dw2-1.dll.
Updating libstdc++-6.dll.
Updating libwinpthread-1.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/bearer.
Updating qgenericbearer.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/iconengines.
Updating qsvgicon.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/imageformats.
Updating qgif.dll.
Updating qicns.dll.
Updating qico.dll.
Updating qjpeg.dll.
Updating qsvg.dll.
Updating qtga.dll.
Updating qtiff.dll.
Updating qwbmp.dll.
Updating qwebp.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/platforms.
Updating qwindows.dll.
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/qmltooling.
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
Creating directory C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/styles.
Updating qwindowsvistastyle.dll.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick.2.
Updating qtquick2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:\War3Build\g1g\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\QtQuick...
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Controls.2.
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
Skipping D:\Qt\5.15.2\mingw81_32\qml\QtQuick\Controls.2\designer.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Controls.2/Fusion.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Controls.2/Imagine.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Controls.2/Material.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Controls.2/Universal.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Layouts.
Updating qquicklayoutsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQml.
Updating qmlplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQml/Models.2.
Updating modelsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQml/RemoteObjects.
Updating qtqmlremoteobjects.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQml/StateMachine.
Updating qtqmlstatemachine.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQml/WorkerScript.2.
Updating workerscriptplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Templates.2.
Updating qtquicktemplates2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
modelsplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
workerscriptplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtQuick/Window.2.
Updating windowplugin.dll.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtGraphicalEffects.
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
Creating C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/QtGraphicalEffects/private.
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
[64/103] Linking CXX shared library hook.dll
[65/103] Automatic MOC and UIC for target War3Launcher
[66/103] Scanning sources and updating War3Launcher_zh_CN.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_zh_CN.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_zh_CN.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[67/103] Scanning sources and updating War3Launcher_ru.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ru.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_ru.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[68/103] Scanning sources and updating War3Launcher_de.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_de.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_de.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[69/103] Scanning sources and updating War3Launcher_es.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_es.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_es.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[70/103] Scanning sources and updating War3Launcher_zh_TW.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_zh_TW.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_zh_TW.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[71/103] Scanning sources and updating War3Launcher_en.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_en.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_en.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[72/103] Scanning sources and updating War3Launcher_ja.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ja.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_ja.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[73/103] Scanning sources and updating War3Launcher_it.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_it.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_it.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[74/103] Scanning sources and updating War3Launcher_ko.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ko.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_ko.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[75/103] Scanning sources and updating War3Launcher_fr.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_fr.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_fr.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[76/103] Scanning sources and updating War3Launcher_vi.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_vi.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_vi.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[77/103] Scanning sources and updating War3Launcher_th.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_th.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_th.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[78/103] Scanning sources and updating War3Launcher_pl.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_pl.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_pl.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[79/103] Scanning sources and updating War3Launcher_pt.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_pt.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_pt.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[80/103] Scanning sources and updating War3Launcher_uk.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_uk.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_uk.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[81/103] Scanning sources and updating War3Launcher_bg.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_bg.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 72 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_bg.qm'...
    Generated 2073 translation(s) (2001 finished and 72 unfinished)
    Ignored 111 untranslated source text(s)
[82/103] Scanning sources and updating War3Launcher_ar.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ar.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_ar.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[83/103] Scanning sources and updating War3Launcher_ca.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_ca.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 71 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_ca.qm'...
    Generated 2072 translation(s) (2001 finished and 71 unfinished)
    Ignored 112 untranslated source text(s)
[84/103] Scanning sources and updating War3Launcher_da.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_da.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_da.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[85/103] Scanning sources and updating War3Launcher_cs.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_cs.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_cs.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[86/103] Scanning sources and updating War3Launcher_fi.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_fi.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_fi.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[87/103] Scanning sources and updating War3Launcher_gd.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_gd.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_gd.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[88/103] Scanning sources and updating War3Launcher_he.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_he.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 72 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_he.qm'...
    Generated 2073 translation(s) (2001 finished and 72 unfinished)
    Ignored 111 untranslated source text(s)
[89/103] Scanning sources and updating War3Launcher_hu.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_hu.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_hu.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[90/103] Automatic RCC for qml.qrc
[91/103] Scanning sources and updating War3Launcher_sk.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_sk.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_sk.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[92/103] Scanning sources and updating War3Launcher_lv.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_lv.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 73 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_lv.qm'...
    Generated 2074 translation(s) (2001 finished and 73 unfinished)
    Ignored 110 untranslated source text(s)
[93/103] Scanning sources and updating War3Launcher_tr.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_tr.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_tr.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[94/103] Scanning sources and updating War3Launcher_uz.ts in translations_new...
Scanning directory 'C:/War3Build/g1g/components'...
Scanning directory 'C:/War3Build/g1g/managers'...
Scanning directory 'C:/War3Build/g1g/helpers'...
Scanning directory 'C:/War3Build/g1g/workers'...
Scanning directory 'C:/War3Build/g1g/functions'...
Scanning directory 'C:/War3Build/g1g/detectors'...
Scanning directory 'C:/War3Build/g1g/handlers'...
Scanning directory 'C:/War3Build/g1g/monitors'...
Scanning directory 'C:/War3Build/g1g/blockers'...
Scanning directory 'C:/War3Build/g1g/extractors'...
Scanning directory 'C:/War3Build/g1g/hooker'...
Scanning directory 'C:/War3Build/g1g/loader'...
Scanning directory 'C:/War3Build/g1g/logger'...
Scanning directory 'C:/War3Build/g1g/shared'...
Scanning directory 'C:/War3Build/g1g/widgets'...
Scanning directory 'C:/War3Build/g1g/utils'...
C:/War3Build/g1g/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,
               ^
C:/War3Build/g1g/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',
           ^

Updating '../../translations_new/War3Launcher_uz.ts'...
    Found 2184 source text(s) (183 new and 2001 already existing)
    Removed 44 obsolete entries
    Same-text heuristic provided 74 translation(s)
Updating 'C:/War3Build/g1g/build/Desktop_Qt_5_15_2_MinGW_32bit_Release/translations/War3Launcher_uz.qm'...
    Generated 2075 translation(s) (2001 finished and 74 unfinished)
    Ignored 109 untranslated source text(s)
[95/103] Automatic RCC for utils.qrc
[96/103] Automatic RCC for images.qrc
[97/103] Generating qrc_translations_generated.cpp
[98/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_State.cpp.obj
[99/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Requests.cpp.obj
[100/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Properties.cpp.obj
[101/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager.cpp.obj
[102/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Players.cpp.obj
[103/103] Building CXX object CMakeFiles/War3Launcher.dir/managers/RoomManager_Receive.cpp.obj
```

## git apply

在只含基线 `CMakeLists.txt`、`managers/RoomManager.cpp` 和 `managers/RoomManager.h` 的干净目录执行。原样输出：

```
COMMAND git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1g\G1-launcher-roommanager-split.diff
exit=0
stdout:
stderr:

COMMAND git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1g\G1-launcher-roommanager-split.diff
exit=0
stdout:
stderr:
D:/Qt/workspace/War3Analysis/patches/refactor-batch1g/G1-launcher-roommanager-split.diff:5363: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1g/G1-launcher-roommanager-split.diff:6587: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1g/G1-launcher-roommanager-split.diff:7203: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1g/G1-launcher-roommanager-split.diff:8038: new blank line at EOF.
+
warning: 4 lines add whitespace errors.

```

应用后的文件与拆分树逐字节相同。`split_batch1g.py` 重跑生成的 diff 与交付 diff 逐字节相同。
