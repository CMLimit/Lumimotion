import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes

Rectangle {
    id: panel
    objectName: "timelineToolbar"
    Accessible.role: Accessible.ToolBar
    Accessible.name: "时间轴工具栏"
    required property var theme
    required property var controller
    required property var selectedLayer
    readonly property bool canDeleteSelection: {
        const selected = controller.selectedIds
        return selected.length > 0 && !controller.layers.some(layer => layer.locked && selected.includes(layer.id))
    }
    property bool positionKeyHere: {
        const layers = controller.layers
        return controller.hasPositionKeyframe(controller.selectedId, controller.currentFrame)
    }
    readonly property point keyframeTargets: {
        const revision = controller.projectRevision, selection = controller.selectedIds
        const frame = controller.currentFrame
        return Qt.point(controller.adjacentKeyframe(frame, false), controller.adjacentKeyframe(frame, true))
    }
    function jumpToKeyframe(frame) {
        if (frame < 0) return
        if (controller.playing) controller.togglePlayback()
        controller.seekFrame(frame)
    }
    function timecode(frame) {
        const fps = panel.controller.fps
        const minutes = Math.floor(frame / fps / 60)
        const seconds = Math.floor(frame / fps) % 60
        const frames = frame % fps
        return String(minutes).padStart(2, "0") + ":" + String(seconds).padStart(2, "0") + ":" + String(frames).padStart(2, "0")
    }
    Layout.fillWidth: true; height: 56; color: panel.theme.frame
    Rectangle { width: parent.width; height: 1; color: panel.theme.stroke }
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 16; anchors.rightMargin: 16; spacing: 4
        ActionButton { theme: panel.theme; text: "↶"; font.pixelSize: 22; enabled: panel.controller.canUndo; onClicked: panel.controller.undo(); ToolTip.visible: hovered; ToolTip.text: "撤销" }
        ActionButton { theme: panel.theme; text: "↷"; font.pixelSize: 22; enabled: panel.controller.canRedo; onClicked: panel.controller.redo(); ToolTip.visible: hovered; ToolTip.text: "重做" }
        Rectangle { width: 1; height: 20; color: panel.theme.stroke; Layout.leftMargin: 4; Layout.rightMargin: 4 }
        ActionButton {
            objectName: "removeLayerAction"; theme: panel.theme
            readonly property bool ungrouping: panel.selectedLayer?.type === "group"
            text: ungrouping ? "解散组" : "删除所选"
            enabled: ungrouping ? !panel.selectedLayer.locked : panel.canDeleteSelection
            onClicked: {
                if (ungrouping) panel.controller.ungroup(panel.selectedLayer.id)
                else panel.controller.removeSelected()
            }
        }
        ActionButton {
            objectName: "splitLayer"
            theme: panel.theme
            text: "拆分片段"
            enabled: !!panel.selectedLayer && panel.controller.canSplitLayer(panel.selectedLayer.id, panel.controller.currentFrame)
            onClicked: panel.controller.splitSelectedLayer()
            ToolTip.visible: hovered
            ToolTip.text: "在播放头处拆分（Ctrl+K / Ctrl+Shift+D）"
        }
        ActionButton {
            objectName: "addPositionKeyframe"; theme: panel.theme
            text: panel.positionKeyHere ? "◆ 删除位置关键帧" : "◇ 添加位置关键帧"
            Layout.preferredWidth: 172; font.pixelSize: 16; enabled: !!panel.selectedLayer && !panel.selectedLayer.locked && panel.selectedLayer.type !== "group" && panel.selectedLayer.type !== "audio"
            onClicked: {
                if (panel.controller.hasPositionKeyframe(panel.controller.selectedId, panel.controller.currentFrame))
                    panel.controller.removePositionKeyframe()
                else panel.controller.addPositionKeyframe()
            }
            ToolTip.visible: hovered; ToolTip.text: "添加或删除位置关键帧（Alt+Shift+P）"
        }
        Item { Layout.fillWidth: true }
        ActionButton {
            objectName: "previousKeyframeButton"; theme: panel.theme; text: "◀◆"; font.pixelSize: 16
            Accessible.name: "上一关键帧"
            enabled: panel.keyframeTargets.x >= 0
            onClicked: panel.jumpToKeyframe(panel.keyframeTargets.x)
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
        }
        ActionButton {
            objectName: "nextKeyframeButton"; theme: panel.theme; text: "◆▶"; font.pixelSize: 16
            Accessible.name: "下一关键帧"
            enabled: panel.keyframeTargets.y >= 0
            onClicked: panel.jumpToKeyframe(panel.keyframeTargets.y)
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
        }
        Rectangle { width: 1; height: 20; color: panel.theme.stroke; Layout.leftMargin: 4; Layout.rightMargin: 4 }
        ActionButton { objectName: "previousFrameButton"; theme: panel.theme; text: "│◀"; font.pixelSize: 18; onClicked: panel.controller.seekFrame(panel.controller.currentFrame - 1); ToolTip.visible: hovered; ToolTip.text: "上一帧" }
        ActionButton {
            objectName: "playButton"
            theme: panel.theme
            Layout.minimumWidth: 44
            Layout.preferredWidth: 44
            Layout.maximumWidth: 44
            text: panel.controller.playing ? "暂停" : "播放"
            primary: true
            Accessible.name: text
            contentItem: Item {
                Shape {
                    anchors.centerIn: parent
                    width: 16; height: 16
                    ShapePath {
                        fillColor: panel.theme.accentInk
                        strokeWidth: -1
                        PathSvg {
                            path: panel.controller.playing
                                ? "M 2 2 H 6 V 14 H 2 Z M 10 2 H 14 V 14 H 10 Z"
                                : "M 2 2 L 14 8 L 2 14 Z"
                        }
                    }
                }
            }
            onClicked: panel.controller.togglePlayback()
            ToolTip.visible: hovered
            ToolTip.text: text
        }
        ActionButton { objectName: "nextFrameButton"; theme: panel.theme; text: "▶│"; font.pixelSize: 18; onClicked: panel.controller.seekFrame(panel.controller.currentFrame + 1); ToolTip.visible: hovered; ToolTip.text: "下一帧" }
        Rectangle {
            Layout.preferredWidth: timeReadout.implicitWidth + 22
            Layout.preferredHeight: 34
            radius: panel.theme.controlRadius
            color: panel.theme.panelDeep
            border.color: panel.theme.stroke
            RowLayout {
                id: timeReadout
                anchors.centerIn: parent
                spacing: 8
                Text { text: panel.timecode(panel.controller.currentFrame); color: panel.theme.playhead; font.family: "Consolas"; font.pixelSize: 15 }
                Text { text: "/"; color: panel.theme.muted; font.pixelSize: 13 }
                Text { text: panel.timecode(panel.controller.maxFrame + 1); color: panel.theme.muted; font.family: "Consolas"; font.pixelSize: 13 }
            }
        }
        Item { Layout.fillWidth: true }
        Text { text: panel.controller.fps + " FPS"; color: panel.theme.muted; font.pixelSize: 13 }
    }
}
