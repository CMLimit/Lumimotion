import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models

Item {
    id: bindings
    required property var host
    required property var controller
    required property var preview
    required property var timelinePanel
    required property var tools
    required property var toolbar
    required property var windowDialogs
    required property var renderDialog
    required property var theme

    readonly property bool fileEnabled: !host.exporting && !modalFocused
    readonly property bool editing: fileEnabled && host.layerShortcutsEnabled
    readonly property bool modalFocused: {
        const overlay = bindings.Overlay.overlay
        for (let item = host.activeFocusItem; item; item = item.parent)
            if (item === overlay) return true
        return false
    }
    readonly property bool brushActive: ["brush", "eraser", "localEraser"].includes(host.activeTool)
    readonly property bool selected: !!host.selectedLayer
    readonly property bool animated: selected && !host.selectedLayer.locked
        && !["group", "audio"].includes(host.selectedLayer.type)
    readonly property bool canTimeEdit: selected && !host.selectedLayer.locked && host.selectedLayer.type !== "group"

    function command(label, keys, action, available, repeat = false) {
        return {label, keys, action, available, repeat}
    }
    function tool(label, key, id, available) {
        return command(label, [key], () => host.activeTool = id, available)
    }
    function cycle(ids) { host.activeTool = ids[(ids.indexOf(host.activeTool) + 1) % ids.length] }
    function toggleKey(name) {
        preview.endEraser()
        controller.togglePropertyKey(controller.selectedId, name, controller.currentFrame)
    }
    function clipBoundary(start, trim) {
        timelinePanel.clipBoundary(host.selectedLayer, start, trim)
    }
    function brushSize(delta) {
        controller.brushWidth = Math.max(1, Math.min(500, controller.brushWidth + delta))
    }
    function selectNeighbor(direction) {
        const rows = controller.timelineRows()
        const index = rows.findIndex(layer => layer.trackId === host.selectedLayer?.trackId)
        const next = rows[Math.max(0, Math.min(rows.length - 1, index + direction))]
        if (next) controller.selectTrackRow(next.trackId, false, false)
    }

    readonly property var toolHints: ({move: "V", selectRect: "M", selectEllipse: "Shift+M", lasso: "L",
        polygonLasso: "Shift+L", eyedropper: "I", brush: "B", localEraser: "E", eraser: "Shift+E",
        pen: "P", text: "T", rectangle: "U", ellipse: "Shift+U", polygon: "Shift+U", triangle: "Shift+U",
        line: "Shift+U", freePolygon: "Shift+U", importMedia: "Ctrl+I", addCamera: "Ctrl+Alt+Shift+C"})

    readonly property var categories: [
        {title: "文件与项目", commands: [
            command("新建项目", ["Ctrl+N"], () => windowDialogs.showNewProject(), () => fileEnabled),
            command("打开项目", ["Ctrl+O"], () => windowDialogs.openFile(), () => fileEnabled),
            command("保存项目", ["Ctrl+S"], () => { host.clearPending(); host.saveCurrent() }, () => fileEnabled && controller.hasOpenProject),
            command("项目另存为", ["Ctrl+Shift+S"], () => host.saveAsCurrent(), () => fileEnabled && controller.hasOpenProject),
            command("关闭项目", ["Ctrl+W"], () => host.requestAction("close"), () => fileEnabled && controller.hasOpenProject),
            command("导入图片、SVG 或音视频", ["Ctrl+I"], () => tools.openImport()),
            command("导出", ["Ctrl+M"], () => renderDialog.showOptions(), () => editing && !!host.exportJob),
            command("项目属性", ["Ctrl+Alt+Shift+K"], () => windowDialogs.showProjectSettings()),
            command("快捷键", ["Ctrl+Alt+K"], () => showHelp(), () => fileEnabled)
        ]},
        {title: "绘图与选区", commands: [
            tool("移动工具", "V", "move"),
            tool("矩形选框", "M", "selectRect", () => editing && !controller.playing),
            command("切换矩形／椭圆选框", ["Shift+M"], () => cycle(["selectRect", "selectEllipse"])),
            tool("套索工具", "L", "lasso"),
            command("切换普通／多边形套索", ["Shift+L"], () => cycle(["lasso", "polygonLasso"])),
            tool("吸管工具", "I", "eyedropper"), tool("画笔工具", "B", "brush"),
            tool("局部橡皮", "E", "localEraser"),
            command("切换局部／整笔橡皮", ["Shift+E"], () => cycle(["localEraser", "eraser"])),
            tool("钢笔工具", "P", "pen"), tool("文字工具", "T", "text"), tool("矩形工具", "U", "rectangle"),
            command("循环切换图形工具", ["Shift+U"], () => cycle(["rectangle", "ellipse", "polygon", "triangle", "line", "freePolygon"])),
            command("全选画布", ["Ctrl+A"], () => preview.selectCanvas()),
            command("取消选区", ["Ctrl+D"], () => preview.clearSelection()),
            command("删除选区内像素", ["Delete", "Backspace"], () => preview.deleteBitmapSelection(),
                () => editing && preview.canEditBitmapSelection && !timelinePanel.keyframeSelectionFocused && !timelinePanel.beatMarkerFocused),
            command("应用选区蒙版", ["Ctrl+Shift+N"], () => preview.applySelectionMask(), () => editing && preview.canApplySelectionMask),
            command("缩小画笔或橡皮", ["["], () => brushSize(-1), () => editing && brushActive, true),
            command("增大画笔或橡皮", ["]"], () => brushSize(1), () => editing && brushActive, true),
            command("画布适应窗口", ["Ctrl+0"], () => preview.fitCanvas()),
            command("放大画布", ["Ctrl+=", "Ctrl++"], () => preview.zoomCanvas(1), undefined, true),
            command("缩小画布", ["Ctrl+-"], () => preview.zoomCanvas(-1), undefined, true)
        ]},
        {title: "图层、片段与关键帧", commands: [
            command("撤销", ["Ctrl+Z"], () => controller.undo()),
            command("重做", ["Ctrl+Shift+Z", "Ctrl+Y"], () => controller.redo()),
            command("复制所选", ["Ctrl+J"], () => { preview.endEraser(); controller.duplicateSelectedLayers() }, () => editing && selected),
            command("删除所选", ["Delete"], () => controller.removeSelected(), () => editing && host.activeTool === "move"
                && !preview.hasCanvasSelection && toolbar.canDeleteSelection && !timelinePanel.keyframeSelectionFocused && !timelinePanel.beatMarkerFocused),
            command("重命名图层", ["F2"], () => { preview.endEraser(); timelinePanel.rename(host.selectedLayer) },
                () => editing && selected && !host.selectedLayer.locked),
            command("创建组", ["Ctrl+G"], () => { preview.endEraser(); controller.createGroupForSelected() }, () => editing && timelinePanel.canGroupSelection),
            command("解散所选组", ["Ctrl+Shift+G"], () => controller.ungroup(controller.selectedId),
                () => editing && host.selectedLayer?.type === "group" && !host.selectedLayer.locked),
            command("锁定或解锁当前片段或组", ["Ctrl+L"], () => controller.toggleLock(controller.selectedId), () => editing && selected),
            command("显示或隐藏当前片段或组", ["Ctrl+Alt+Shift+V"], () => controller.toggleVisibility(controller.selectedId), () => editing && selected),
            command("选择所有可见图层行", ["Ctrl+Alt+A"], () => controller.selectAllLayers()),
            command("取消图层选择", ["Ctrl+Shift+A"], () => controller.selectLayer("")),
            command("选择上一图层", ["Ctrl+Up"], () => selectNeighbor(-1), undefined, true),
            command("选择下一图层", ["Ctrl+Down"], () => selectNeighbor(1), undefined, true),
            command("展开或收起片段关键帧", ["Ctrl+`"], () => timelinePanel.toggleTracks(host.selectedLayer.trackId), () => editing && animated),
            command("添加摄像机", ["Ctrl+Alt+Shift+C"], () => controller.addCamera()),
            command("添加或删除位置关键帧", ["Alt+Shift+P"], () => toggleKey("position"), () => editing && animated),
            command("添加或删除缩放／字号关键帧", ["Alt+Shift+S"], () => {
                const type = host.selectedLayer.type
                toggleKey(type === "null" ? "uniformScale" : type === "text" ? "fontSize" : "scale")
            },
                () => editing && animated && !["camera", "audio"].includes(host.selectedLayer.type)),
            command("添加或删除旋转关键帧", ["Alt+Shift+R"], () => toggleKey("rotation"), () => editing && animated),
            command("添加或删除不透明度关键帧", ["Alt+Shift+T"], () => toggleKey("opacity"), () => editing && animated && host.selectedLayer.type !== "camera"),
            command("添加或删除深度关键帧", ["Alt+Shift+Z"], () => toggleKey("depth"), () => editing && animated),
            command("添加或删除视场角关键帧", ["Alt+Shift+F"], () => toggleKey("fov"), () => editing && host.selectedLayer?.type === "camera" && animated),
            {label: "复制／粘贴关键帧（属性轨道聚焦时）", keys: ["Ctrl+C", "Ctrl+V"]}
        ]},
        {title: "时间轴", commands: [
            {label: "播放或暂停", keys: ["Space"]},
            command("上一帧", ["Left"], () => controller.seekFrame(controller.currentFrame - 1), undefined, true),
            command("下一帧", ["Right"], () => controller.seekFrame(controller.currentFrame + 1), undefined, true),
            command("跳到项目开头", ["Home"], () => controller.seekFrame(0)),
            command("跳到项目末尾", ["End"], () => controller.seekFrame(controller.maxFrame)),
            command("在播放头处拆分片段", ["Ctrl+K", "Ctrl+Shift+D", "Ctrl+B"], () => { preview.endEraser(); controller.splitSelectedLayer() },
                () => editing && selected && controller.canSplitLayer(controller.selectedId, controller.currentFrame)),
            command("将片段起点对齐播放头", ["["], () => clipBoundary(true, false), () => editing && canTimeEdit && !brushActive),
            command("将片段末帧对齐播放头", ["]"], () => clipBoundary(false, false), () => editing && canTimeEdit && !brushActive),
            command("将片段起点裁到播放头", ["Alt+["], () => clipBoundary(true, true), () => editing && canTimeEdit),
            command("将片段末帧裁到播放头", ["Alt+]"], () => clipBoundary(false, true), () => editing && canTimeEdit),
            command("放大时间轴", ["="], () => timelinePanel.zoomAtPlayhead(1.5), undefined, true),
            command("缩小时间轴", ["-"], () => timelinePanel.zoomAtPlayhead(1 / 1.5), undefined, true),
            command("切换节拍吸附", ["S"], () => timelinePanel.snapBeats = !timelinePanel.snapBeats),
            command("添加节拍标记", ["Ctrl+Alt+M"], () => timelinePanel.addBeatRequested(), () => editing && timelinePanel.canEditBeats),
            command("播放中添加节拍标记", ["M"], () => timelinePanel.addBeatRequested(), () => editing && controller.playing && timelinePanel.canEditBeats)
        ]}
    ]

    function showHelp() { help.open() }

    Instantiator {
        model: bindings.categories.reduce((result, category) => result.concat(category.commands.filter(command => !!command.action)), [])
        delegate: Shortcut {
            required property var modelData
            sequences: modelData.keys
            enabled: modelData.available ? modelData.available() : bindings.editing
            autoRepeat: !!modelData.repeat
            onActivated: modelData.action()
        }
    }

    StyledDialog {
        id: help
        objectName: "keyboardShortcutsDialog"
        theme: bindings.theme; title: "键盘快捷键"; modal: true
        parent: bindings.host.contentItem; anchors.centerIn: parent
        width: Math.min(660, parent.width - 48); height: Math.min(660, parent.height - 48)
        standardButtons: Dialog.Close
        contentItem: ScrollView {
            id: helpScroll
            contentWidth: availableWidth
            clip: true
            Column {
                width: helpScroll.availableWidth
                spacing: 8
                Repeater {
                    model: bindings.categories
                    delegate: Column {
                        required property var modelData
                        width: parent.width
                        Text { text: modelData.title; color: bindings.theme.accent; font.weight: Font.DemiBold; height: 30 }
                        Repeater {
                            model: modelData.commands
                            delegate: RowLayout {
                                required property var modelData
                                width: parent.width; height: 29
                                Text { text: modelData.label; color: bindings.theme.foreground; Layout.fillWidth: true; elide: Text.ElideRight }
                                Text { text: modelData.keys.join(" / "); color: bindings.theme.muted; Layout.rightMargin: 12 }
                            }
                        }
                    }
                }
            }
        }
    }
}
