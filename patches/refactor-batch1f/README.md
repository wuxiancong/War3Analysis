# Grok Batch 1f 交付说明

基线 War3Launcher main@7eb7b1b。主仓库没有改，没有提交，没有推送。

## 内容

- `F1-launcher-networkmanager-split.diff`
- `tools/split_batch1f.py`、`tools/verify_batch1f.py`
- `MOVE-CHECK.md`、`DESIGN.md`

重放：

```bat
python tools/split_batch1f.py --root <干净的 War3Launcher 树> --diff F1-launcher-networkmanager-split.diff
python tools/verify_batch1f.py --baseline-cpp <基线 NetworkManager.cpp> --split-root <拆分后的树> --baseline-header <基线 NetworkManager.h>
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
-- Configuring done (2.4s)
-- Generating done (0.6s)
-- Build files have been written to: C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release
[1/163] Automatic MOC and UIC for target War3Hook
[2/163] Automatic MOC and UIC for target War3Tester
[3/163] Automatic MOC and UIC for target War3Load
[4/163] Automatic RCC for analyzer.qrc
[5/163] Automatic MOC and UIC for target PerformanceMonitor
[6/163] Building CXX object CMakeFiles\War3Hook.dir\War3Hook_autogen\mocs_compilation.cpp.obj
[7/163] Building CXX object CMakeFiles\War3Hook.dir\logger\war3log.cpp.obj
[8/163] Building CXX object CMakeFiles\War3Hook.dir\logger\war3loga.cpp.obj
[9/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_globals.cpp.obj
[10/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook.cpp.obj
[11/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_offsets.cpp.obj
[12/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_engine.cpp.obj
[13/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_gfx.cpp.obj
[14/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui.cpp.obj
[15/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_bnet.cpp.obj
[16/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_ingame.cpp.obj
[17/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ui_mainmenu.cpp.obj
[18/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby.cpp.obj
[19/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_bnet.cpp.obj
[20/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_ingame.cpp.obj
[21/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_lobby_list.cpp.obj
[22/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_jass.cpp.obj
[23/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_net.cpp.obj
[24/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_storm.cpp.obj
[25/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto.cpp.obj
[26/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_bncs.cpp.obj
[27/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_proto_w3gs.cpp.obj
[28/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_process.cpp.obj
[29/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ipc.cpp.obj
[30/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_ai.cpp.obj
[31/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_watchdog.cpp.obj
[32/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_threads.cpp.obj
[33/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay.cpp.obj
[34/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_widgets.cpp.obj
[35/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_physics.cpp.obj
[36/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_hud.cpp.obj
[37/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_overlay_panels.cpp.obj
[38/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_memhud.cpp.obj
[39/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_game.cpp.obj
[40/163] Building CXX object CMakeFiles\War3Load.dir\War3Load_autogen\mocs_compilation.cpp.obj
[41/163] Building CXX object CMakeFiles\War3Load.dir\logger\war3log.cpp.obj
[42/163] Building CXX object CMakeFiles\War3Hook.dir\hooker\war3hook_translate_send.cpp.obj
[43/163] Building CXX object CMakeFiles\War3Load.dir\logger\war3loga.cpp.obj
[44/163] Building CXX object CMakeFiles\War3Load.dir\loader\war3load.cpp.obj
[45/163] Building CXX object CMakeFiles\War3Load.dir\loader\war3version.cpp.obj
[46/163] Building CXX object CMakeFiles\War3Load.dir\loader\war3load_functions.cpp.obj
[47/163] Building CXX object CMakeFiles\War3Load.dir\loader\war3load_dep.cpp.obj
[48/163] Building CXX object tester\CMakeFiles\War3Tester.dir\War3Tester_autogen\mocs_compilation.cpp.obj
[49/163] Building CXX object tester\CMakeFiles\War3Tester.dir\analyzer_main.cpp.obj
[50/163] Building CXX object tester\CMakeFiles\War3Tester.dir\PerformanceAnalysisModel.cpp.obj
[51/163] Building RC object tester\CMakeFiles\War3Tester.dir\analyzer.rc.res
[52/163] Building CXX object tester\CMakeFiles\War3Tester.dir\War3Tester_autogen\EWIEGA46WW\qrc_analyzer.cpp.obj
[53/163] Building CXX object tester\CMakeFiles\PerformanceMonitor.dir\PerformanceMonitor_autogen\mocs_compilation.cpp.obj
[54/163] Building CXX object tester\CMakeFiles\War3Tester.dir\AiTestProvider.cpp.obj
[55/163] Building CXX object tester\CMakeFiles\PerformanceMonitor.dir\PerformanceMonitor.cpp.obj
[56/163] Linking CXX shared library load.dll
[57/163] Linking CXX static library tester\PerformanceMonitor.lib
[58/163] Linking CXX executable War3Tester.exe
C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\War3Tester.exe 32 bit, release executable [QML]
Scanning C:\War3Build\g1f\tester:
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
Updating d3dcompiler_47.dll.
Updating opengl32sw.dll.
Updating vc_redist.x86.exe.
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/bearer.
Updating qgenericbearer.dll.
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/iconengines.
Updating qsvgicon.dll.
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/imageformats.
Updating qgif.dll.
Updating qicns.dll.
Updating qico.dll.
Updating qjpeg.dll.
Updating qsvg.dll.
Updating qtga.dll.
Updating qtiff.dll.
Updating qwbmp.dll.
Updating qwebp.dll.
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/platforms.
Updating qwindows.dll.
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/qmltooling.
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
Creating directory C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/styles.
Updating qwindowsvistastyle.dll.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick.2.
Updating qtquick2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MSVC_32bit_Release\QtQuick...
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Fusion.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Imagine.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Material.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Controls.2/Universal.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Layouts.
Updating qquicklayoutsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml.
Updating qmlplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/Models.2.
Updating modelsplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/RemoteObjects.
Updating qtqmlremoteobjects.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/StateMachine.
Updating qtqmlstatemachine.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQml/WorkerScript.2.
Updating workerscriptplugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Templates.2.
Updating qtquicktemplates2plugin.dll.
Updating plugins.qmltypes.
Updating qmldir.
modelsplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
workerscriptplugin.dll is up to date.
plugins.qmltypes is up to date.
qmldir is up to date.
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtQuick/Window.2.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects.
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
Creating C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/QtGraphicalEffects/private.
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

[59/163] Linking CXX shared library hook.dll
[60/163] Automatic MOC and UIC for target War3Launcher
[61/163] Scanning sources and updating War3Launcher_zh_TW.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_zh_TW.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_zh_TW.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[62/163] Scanning sources and updating War3Launcher_zh_CN.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_zh_CN.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_zh_CN.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[63/163] Scanning sources and updating War3Launcher_en.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_en.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_en.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[64/163] Scanning sources and updating War3Launcher_ru.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_ru.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ru.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[65/163] Scanning sources and updating War3Launcher_de.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_de.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_de.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[66/163] Scanning sources and updating War3Launcher_es.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_es.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_es.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[67/163] Scanning sources and updating War3Launcher_fr.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_fr.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_fr.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[68/163] Scanning sources and updating War3Launcher_it.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_it.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_it.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[69/163] Scanning sources and updating War3Launcher_ja.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_ja.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ja.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[70/163] Scanning sources and updating War3Launcher_ko.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_ko.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ko.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[71/163] Scanning sources and updating War3Launcher_th.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_th.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_th.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[72/163] Scanning sources and updating War3Launcher_vi.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_vi.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_vi.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[73/163] Scanning sources and updating War3Launcher_pt.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_pt.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_pt.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[74/163] Scanning sources and updating War3Launcher_pl.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_pl.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_pl.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[75/163] Scanning sources and updating War3Launcher_uk.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_uk.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_uk.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[76/163] Scanning sources and updating War3Launcher_ar.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_ar.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ar.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[77/163] Scanning sources and updating War3Launcher_ca.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_ca.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 71 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_ca.qm'...

    Generated 2072 translation(s) (2001 finished and 71 unfinished)

    Ignored 112 untranslated source text(s)

[78/163] Scanning sources and updating War3Launcher_bg.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_bg.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 72 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_bg.qm'...

    Generated 2073 translation(s) (2001 finished and 72 unfinished)

    Ignored 111 untranslated source text(s)

[79/163] Scanning sources and updating War3Launcher_cs.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_cs.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_cs.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[80/163] Scanning sources and updating War3Launcher_da.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_da.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_da.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[81/163] Scanning sources and updating War3Launcher_fi.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_fi.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_fi.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[82/163] Scanning sources and updating War3Launcher_gd.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_gd.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_gd.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[83/163] Scanning sources and updating War3Launcher_he.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_he.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 72 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_he.qm'...

    Generated 2073 translation(s) (2001 finished and 72 unfinished)

    Ignored 111 untranslated source text(s)

[84/163] Scanning sources and updating War3Launcher_hu.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_hu.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_hu.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[85/163] Scanning sources and updating War3Launcher_lv.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_lv.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_lv.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[86/163] Scanning sources and updating War3Launcher_sk.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_sk.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 73 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_sk.qm'...

    Generated 2074 translation(s) (2001 finished and 73 unfinished)

    Ignored 110 untranslated source text(s)

[87/163] Scanning sources and updating War3Launcher_uz.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_uz.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_uz.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[88/163] Scanning sources and updating War3Launcher_tr.ts in translations_new...
Scanning directory 'C:/War3Build/g1f/components'...
Scanning directory 'C:/War3Build/g1f/managers'...
Scanning directory 'C:/War3Build/g1f/helpers'...
Scanning directory 'C:/War3Build/g1f/workers'...
Scanning directory 'C:/War3Build/g1f/functions'...
Scanning directory 'C:/War3Build/g1f/detectors'...
Scanning directory 'C:/War3Build/g1f/handlers'...
Scanning directory 'C:/War3Build/g1f/monitors'...
Scanning directory 'C:/War3Build/g1f/blockers'...
Scanning directory 'C:/War3Build/g1f/extractors'...
Scanning directory 'C:/War3Build/g1f/hooker'...
Scanning directory 'C:/War3Build/g1f/loader'...
Scanning directory 'C:/War3Build/g1f/logger'...
Scanning directory 'C:/War3Build/g1f/shared'...
Scanning directory 'C:/War3Build/g1f/widgets'...
Scanning directory 'C:/War3Build/g1f/utils'...
C:/War3Build/g1f/utils/QrCode.js:632:16: error: Unexpected token `'
        '██': '�,

               ^
C:/War3Build/g1f/utils/QrCode.js:633:12: error: Expected token `,'
        '�': '▀',

           ^



Updating '../../translations_new/War3Launcher_tr.ts'...

    Found 2184 source text(s) (183 new and 2001 already existing)

    Removed 44 obsolete entries

    Same-text heuristic provided 74 translation(s)

Updating 'C:/War3Build/g1f/build/Desktop_Qt_5_15_2_MSVC_32bit_Release/translations/War3Launcher_tr.qm'...

    Generated 2075 translation(s) (2001 finished and 74 unfinished)

    Ignored 109 untranslated source text(s)

[89/163] Automatic RCC for qml.qrc
[90/163] Automatic RCC for utils.qrc
[91/163] Generating qrc_translations_generated.cpp
[92/163] Automatic RCC for images.qrc
[93/163] Building RC object CMakeFiles\War3Launcher.dir\resource.rc.res
[94/163] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\mocs_compilation.cpp.obj
[95/163] Building CXX object CMakeFiles\War3Launcher.dir\main.cpp.obj
[96/163] Building CXX object CMakeFiles\War3Launcher.dir\GlobalConfig.cpp.obj
[97/163] Building CXX object CMakeFiles\War3Launcher.dir\SingleApplication.cpp.obj
[98/163] Building CXX object CMakeFiles\War3Launcher.dir\handlers\LogHandler.cpp.obj
[99/163] Building CXX object CMakeFiles\War3Launcher.dir\monitors\DataMonitor.cpp.obj
[100/163] Building CXX object CMakeFiles\War3Launcher.dir\monitors\CrashMonitor.cpp.obj
[101/163] Building CXX object CMakeFiles\War3Launcher.dir\monitors\GameMonitor.cpp.obj
[102/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\PingHelper.cpp.obj
[103/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\FileHelper.cpp.obj
[104/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\DebugHelper.cpp.obj
[105/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\PathHelper.cpp.obj
[106/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\UiRemoteHelper.cpp.obj
[107/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\BnetVersionCheckHelper.cpp.obj
[108/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\StringHelper.cpp.obj
[109/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\ProcessHelper.cpp.obj
[110/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\KeyboardHelper.cpp.obj
[111/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\HardwareHelper.cpp.obj
[112/163] Building CXX object CMakeFiles\War3Launcher.dir\helpers\DotaHeroHelper.cpp.obj
[113/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\CrashWorker.cpp.obj
[114/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\WmiWorker.cpp.obj
[115/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\UpdatesWorker.cpp.obj
[116/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\DebugWorker.cpp.obj
[117/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\VisualPCWorker.cpp.obj
[118/163] Building CXX object CMakeFiles\War3Launcher.dir\workers\MapVerifyWorker.cpp.obj
[119/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\IpcManager.cpp.obj
[120/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\MapManager.cpp.obj
[121/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\ChatManager.cpp.obj
[122/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\GameManager.cpp.obj
[123/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\RoomManager.cpp.obj
[124/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\HookManager.cpp.obj
[125/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\ImageManager.cpp.obj
[126/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\ThreadManager.cpp.obj
[127/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\ReplayManager.cpp.obj
[128/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\ClientManager.cpp.obj
[129/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\CaptchaManager.cpp.obj
[130/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
[131/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Turn.cpp.obj
[132/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Ipc.cpp.obj
[133/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Chat.cpp.obj
[134/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Responses.cpp.obj
[135/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
[136/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Receive.cpp.obj
[137/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Timers.cpp.obj
[138/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
[139/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\UpdatesManager.cpp.obj
[140/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\VersionManager.cpp.obj
[141/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\LanguageManager.cpp.obj
[142/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\RegisterManager.cpp.obj
[143/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\SettingsManager.cpp.obj
[144/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\TranslateManager.cpp.obj
[145/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\AnimationManager.cpp.obj
[146/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\PermissionManager.cpp.obj
[147/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiControlManager.cpp.obj
C:\War3Build\g1f\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1f\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
[148/163] Building CXX object CMakeFiles\War3Launcher.dir\managers\AiRemoteCommands.cpp.obj
[149/163] Building CXX object CMakeFiles\War3Launcher.dir\functions\BigintFunction.cpp.obj
[150/163] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnetSrp3Function.cpp.obj
[151/163] Building CXX object CMakeFiles\War3Launcher.dir\functions\IconicThumbnail.cpp.obj
[152/163] Building CXX object CMakeFiles\War3Launcher.dir\functions\MainUIFunction.cpp.obj
[153/163] Building CXX object CMakeFiles\War3Launcher.dir\functions\BnethashFunction.cpp.obj
[154/163] Building CXX object CMakeFiles\War3Launcher.dir\extractors\JassExtractor.cpp.obj
[155/163] Building CXX object CMakeFiles\War3Launcher.dir\detectors\NetworkDetector.cpp.obj
[156/163] Building CXX object CMakeFiles\War3Launcher.dir\detectors\ChinaIPDetector.cpp.obj
[157/163] Building CXX object CMakeFiles\War3Launcher.dir\blockers\SystemHotkeyBlocker.cpp.obj
[158/163] Building CXX object CMakeFiles\War3Launcher.dir\detectors\VisualPCDetector.cpp.obj
[159/163] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_qml.cpp.obj
[160/163] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_utils.cpp.obj
[161/163] Building CXX object CMakeFiles\War3Launcher.dir\qrc_translations_generated.cpp.obj
[162/163] Building CXX object CMakeFiles\War3Launcher.dir\War3Launcher_autogen\EWIEGA46WW\qrc_images.cpp.obj
[163/163] Linking CXX executable War3Launcher.exe
MSVC_BUILD_OK
```

基线对照编译原样输出：

```
**********************************************************************
** Visual Studio 2026 Developer Command Prompt v18.12.1
** Copyright (c) 2026 Microsoft Corporation
**********************************************************************
[vcvarsall.bat] Environment initialized for: 'x86'
=== baseline NetworkManager.cpp ===
NetworkManager.cpp
=== baseline AiControlManager.cpp ===
AiControlManager.cpp
C:\War3Build\g1f\managers\AiControlManager.cpp(2066): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
C:\War3Build\g1f\managers\AiControlManager.cpp(2088): warning C4573: the usage of 'QObject::connect' requires the compiler to capture 'this' but the current default capture mode does not allow it
MSVC_BASELINE_OBJ_OK
```

## MinGW 编译

构建目录 `build\Desktop_Qt_5_15_2_MinGW_32bit_Release`。Ninja 编 `.obj` 会先编 `War3Hook`，基线 hook 源在 MinGW 下失败，与本批无关。五个动过的 `.cpp` 用同一套 g++ 参数单独编译。基线 `NetworkManager.cpp` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj exists True size 426261
```

`mingw-split-NetworkManager.cpp.log` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager.cpp.obj exists True size 135080
```

`mingw-split-NetworkManager_Commands.cpp.log` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager_Commands.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Commands.cpp.obj exists True size 118047
```

`mingw-split-NetworkManager_Receive.cpp.log` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager_Receive.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Receive.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Receive.cpp.obj exists True size 92771
```

`mingw-split-NetworkManager_Timers.cpp.log` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager_Timers.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Timers.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Timers.cpp.obj exists True size 41847
```

`mingw-split-NetworkManager_Helpers.cpp.log` 原样输出：

```
D:\Qt\Tools\mingw810_32\bin\g++.exe -DENABLE_PERFORMANCE_MONITOR -DQT_3DCORE_LIB -DQT_3DEXTRAS_LIB -DQT_3DINPUT_LIB -DQT_3DLOGIC_LIB -DQT_3DQUICK_LIB -DQT_3DRENDER_LIB -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_GAMEPAD_LIB -DQT_GUI_LIB -DQT_MESSAGELOGCONTEXT -DQT_NETWORK_LIB -DQT_NO_DEBUG -DQT_QMLMODELS_LIB -DQT_QML_LIB -DQT_QUICK_LIB -DQT_SVG_LIB -DQT_WIDGETS_LIB -DWIN32_LEAN_AND_MEAN -D_WIN32_WINNT=0x0601 -IC:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\War3Launcher_autogen\include -IC:/War3Build/g1f/3rdparty/mingw/stormLib/include -IC:/War3Build/g1f/tester -isystem D:/Qt/5.15.2/mingw81_32/include -isystem D:/Qt/5.15.2/mingw81_32/include/QtCore -isystem D:/Qt/5.15.2/mingw81_32/./mkspecs/win32-g++ -isystem D:/Qt/5.15.2/mingw81_32/include/QtConcurrent -isystem D:/Qt/5.15.2/mingw81_32/include/QtWidgets -isystem D:/Qt/5.15.2/mingw81_32/include/QtGui -isystem D:/Qt/5.15.2/mingw81_32/include/QtANGLE -isystem D:/Qt/5.15.2/mingw81_32/include/QtNetwork -isystem D:/Qt/5.15.2/mingw81_32/include/QtQuick -isystem D:/Qt/5.15.2/mingw81_32/include/QtQmlModels -isystem D:/Qt/5.15.2/mingw81_32/include/QtQml -isystem D:/Qt/5.15.2/mingw81_32/include/QtSvg -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DCore -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DQuick -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DInput -isystem D:/Qt/5.15.2/mingw81_32/include/QtGamepad -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DLogic -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DRender -isystem D:/Qt/5.15.2/mingw81_32/include/Qt3DExtras -fexec-charset=utf-8 -finput-charset=utf-8 -O3 -DNDEBUG -std=gnu++17 -finput-charset=utf-8 -fexec-charset=utf-8 -O1 -ftemplate-depth=128 -Wno-unknown-pragmas -c C:\War3Build\g1f\managers\NetworkManager_Helpers.cpp -o C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj
RC 0
OBJ C:\War3Build\g1f\build\Desktop_Qt_5_15_2_MinGW_32bit_Release\CMakeFiles\War3Launcher.dir\managers\NetworkManager_Helpers.cpp.obj exists True size 119739
```

## git apply

在只含基线 `CMakeLists.txt` 和 `managers/NetworkManager.cpp` 的干净目录执行。原样输出：

```
COMMAND git apply --check D:\Qt\workspace\War3Analysis\patches\refactor-batch1f\F1-launcher-networkmanager-split.diff
exit=0
stdout:
stderr:

COMMAND git apply D:\Qt\workspace\War3Analysis\patches\refactor-batch1f\F1-launcher-networkmanager-split.diff
exit=0
stdout:
stderr:
D:/Qt/workspace/War3Analysis/patches/refactor-batch1f/F1-launcher-networkmanager-split.diff:5642: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1f/F1-launcher-networkmanager-split.diff:6651: new blank line at EOF.
+
D:/Qt/workspace/War3Analysis/patches/refactor-batch1f/F1-launcher-networkmanager-split.diff:7033: new blank line at EOF.
+
warning: 3 lines add whitespace errors.

```

应用后的文件与拆分树逐字节相同。`split_batch1f.py` 重跑生成的 diff 与交付 diff 逐字节相同。
