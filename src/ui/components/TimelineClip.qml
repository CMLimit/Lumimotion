import QtQuick
import QtQuick.Controls
import QtQuick.Window
import LumiMotion.Native 1.0

Rectangle {
    id: clipBar
    objectName: "timelineClip"
    required property var clipData
    required property var timeline
    required property var gesture
    required property ListView list
    required property int rowIndex
    required property real rowY
    readonly property var controller: timeline.controller
    readonly property var theme: timeline.theme
    readonly property bool isSelected: controller.selectedIds.includes(clipData.id)
    readonly property color edgeInk: theme.clipInk(clipData.type)
    readonly property real pixelsPerMs: parent.width / timeline.visibleDurationMs
    readonly property int shownStartMs: trimStartMs >= 0 ? trimStartMs : clipData.startMs
    readonly property int shownEndMs: trimEndMs >= 0 ? trimEndMs : clipData.endMs
    readonly property int firstFrame: Math.ceil(shownStartMs * controller.fps / 1000)
    readonly property int lastFrame: Math.ceil(shownEndMs * controller.fps / 1000) - 1
    readonly property real gripWidth: Math.min(7, width / 3)
    readonly property real visibleLeft: Math.max(0, -x)
    readonly property real visibleWidth: Math.min(width, parent.width - x) - visibleLeft
    property int trimStartMs: -1
    property int trimEndMs: -1
    property bool trimming: false

    x: timeline.xAtTime(shownStartMs, parent.width)
    width: (shownEndMs - shownStartMs) * pixelsPerMs
    height: 34; anchors.verticalCenter: parent.verticalCenter; radius: 5
    color: theme.clipColor(clipData.type)
    border.color: isSelected ? edgeInk : "transparent"
    opacity: gesture.sourceClip?.id === clipData.id ? (gesture.committing ? 0 : 0.22) : 1

    function stopTrim() {
        if (!trimming) return
        trimming = false
        timeline.trimmingClip = false
        trimStartMs = -1
        trimEndMs = -1
        list.currentIndex = -1
    }
    Component.onDestruction: { if (trimming && timeline) timeline.trimmingClip = false }

    Connections {
        target: clipBar.Window.window
        function onActiveChanged() { if (!clipBar.Window.window.active) clipBar.stopTrim() }
    }
    Shortcut { sequence: "Escape"; enabled: clipBar.trimming; onActivated: clipBar.stopTrim() }

    Loader {
        id: waveformLoader
        x: Math.max(1, -clipBar.x)
        width: Math.max(0, Math.min(clipBar.width - 1, clipBar.parent.width - clipBar.x) - x)
        height: 10
        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
        active: clipBar.clipData.mediaHasAudio && !clipBar.clipData.missing && width > 0
            && clipBar.rowY + clipBar.timeline.layerRowHeight > clipBar.list.contentY
            && clipBar.rowY < clipBar.list.contentY + clipBar.list.height
        sourceComponent: AudioWaveform {
            objectName: "timelineWaveform"
            source: clipBar.clipData.sourceUrl
            readonly property real visibleSourceStart: clipBar.shownStartMs
                - clipBar.clipData.mediaOriginMs + waveformLoader.x / clipBar.pixelsPerMs
            sourceRange: Qt.point(visibleSourceStart,
                visibleSourceStart + waveformLoader.width / clipBar.pixelsPerMs)
            color: clipBar.clipData.audioMuted ? clipBar.theme.muted : clipBar.edgeInk
            opacity: clipBar.clipData.audioMuted ? 0.42 : 0.68
        }
    }
    Image {
        id: thumbnail
        objectName: "timelineVideoThumbnail"
        anchors.verticalCenter: parent.verticalCenter
        x: clipBar.visibleLeft + 9
        width: 36; height: 22
        visible: status === Image.Ready
        source: clipBar.visibleWidth >= 75 && clipBar.rowY + clipBar.timeline.layerRowHeight > clipBar.list.contentY
            && clipBar.rowY < clipBar.list.contentY + clipBar.list.height ? clipBar.clipData.videoThumbnail : ""
        fillMode: Image.PreserveAspectFit
        asynchronous: true
    }
    Text {
        id: missingMark
        objectName: "timelineMissingMedia"
        anchors.verticalCenter: parent.verticalCenter
        x: clipBar.visibleLeft + 9
        visible: clipBar.clipData.missing && clipBar.visibleWidth >= 25
        text: "!"; font.bold: true; color: clipBar.theme.playhead
    }
    Text {
        anchors.verticalCenter: parent.verticalCenter
        x: clipBar.visibleLeft + (thumbnail.visible ? 51 : missingMark.visible ? 22 : 13)
        width: Math.max(0, Math.min(clipBar.width, clipBar.parent.width - clipBar.x) - x - 13)
        elide: Text.ElideRight; textFormat: Text.PlainText
        text: clipBar.clipData.name; color: clipBar.theme.foreground; font.pixelSize: 13
    }
    MouseArea {
        anchors.fill: parent; anchors.leftMargin: clipBar.gripWidth; anchors.rightMargin: clipBar.gripWidth
        cursorShape: clipBar.clipData.locked ? Qt.ArrowCursor : Qt.SizeAllCursor
        preventStealing: true
        property point start
        property bool dragged: false
        onPressed: mouse => {
            forceActiveFocus()
            start = mapToItem(clipBar.gesture, mouse.x, mouse.y)
            dragged = false
        }
        onPositionChanged: mouse => {
            if (!(pressedButtons & Qt.LeftButton) || clipBar.clipData.locked) return
            const position = mapToItem(clipBar.gesture, mouse.x, mouse.y)
            if (!dragged && Math.max(Math.abs(position.x - start.x), Math.abs(position.y - start.y)) >= Qt.styleHints.startDragDistance) {
                dragged = true
                clipBar.gesture.begin(clipBar.rowIndex, clipBar.clipData, start,
                    clipBar.mapToItem(clipBar.gesture, 0, clipBar.height / 2).y)
            }
            if (dragged) clipBar.gesture.move(position)
        }
        onReleased: mouse => {
            if (dragged) clipBar.gesture.finish(mapToItem(clipBar.gesture, mouse.x, mouse.y))
            else if (contains(Qt.point(mouse.x, mouse.y)))
                clipBar.controller.selectLayerRow(clipBar.clipData.id, !!(mouse.modifiers & Qt.ControlModifier), !!(mouse.modifiers & Qt.ShiftModifier))
            dragged = false
        }
        onCanceled: {
            if (dragged) clipBar.gesture.cancel()
            dragged = false
        }
    }
    MouseArea {
        anchors.fill: parent; acceptedButtons: Qt.RightButton
        onClicked: mouse => clipBar.timeline.openClipMenu(clipBar.clipData, mapToItem(Overlay.overlay, mouse.x, mouse.y))
    }
    Repeater {
        model: clipBar.clipData.positionKeys.filter(timeMs => timeMs >= clipBar.shownStartMs && timeMs < clipBar.shownEndMs)
        delegate: Rectangle {
            required property var modelData
            objectName: "timelineKeyframe"
            width: 12; height: 12; rotation: 45; radius: 1; z: 5
            x: (modelData - clipBar.shownStartMs) * clipBar.pixelsPerMs - width / 2
            y: -5; color: "#e8fff8"; border.color: "#225e53"
            MouseArea {
                anchors.centerIn: parent; width: 22; height: 22; cursorShape: Qt.PointingHandCursor
                onClicked: {
                    forceActiveFocus()
                    clipBar.controller.selectLayer(clipBar.clipData.id)
                    const frame = Math.round(modelData * clipBar.controller.fps / 1000)
                    clipBar.controller.seekFrame(Math.max(clipBar.firstFrame, Math.min(clipBar.lastFrame, frame)))
                }
            }
        }
    }
    Repeater {
        model: [true, false]
        Rectangle {
            id: handle
            required property bool modelData
            readonly property bool startEdge: modelData
            x: startEdge ? 0 : clipBar.width - width
            anchors.verticalCenter: parent.verticalCenter
            width: clipBar.gripWidth; height: Math.max(0, clipBar.height - 10)
            radius: 2; color: clipBar.edgeInk; opacity: clipBar.isSelected ? 0.85 : 0.4
            MouseArea {
                objectName: handle.startEdge ? "clipStartHandle" : "clipEndHandle"
                enabled: !clipBar.clipData.locked
                x: handle.startEdge ? 0 : handle.width - width
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(clipBar.width / 3, 8 + handle.width); height: clipBar.height
                cursorShape: Qt.SizeHorCursor; preventStealing: true; hoverEnabled: true
                ToolTip.visible: containsMouse && !pressed
                ToolTip.text: handle.startEdge ? "裁剪起点，关键帧保留原时间" : "裁剪终点，关键帧保留原时间"
                property real pressTime
                property int originalStart
                property int originalEnd
                property int minimum
                property int maximum
                function cursorTime(mouse) {
                    return clipBar.timeline.timeAt(mapToItem(clipBar.gesture, mouse.x, mouse.y).x, clipBar.gesture.width)
                }
                onPressed: mouse => {
                    forceActiveFocus()
                    const bounds = clipBar.controller.clipTrimBounds(clipBar.clipData.id)
                    originalStart = clipBar.clipData.startMs
                    originalEnd = clipBar.clipData.endMs
                    minimum = handle.startEdge ? bounds.minimumStartMs
                        : clipBar.timeline.frameBoundaryMs(clipBar.firstFrame) + 1
                    maximum = handle.startEdge ? clipBar.timeline.frameBoundaryMs(clipBar.lastFrame)
                        : bounds.maximumEndMs
                    pressTime = cursorTime(mouse)
                    clipBar.list.currentIndex = clipBar.rowIndex
                    clipBar.trimming = true
                    clipBar.timeline.trimmingClip = true
                }
                onPositionChanged: mouse => {
                    if (!pressed || !clipBar.trimming || minimum > maximum) return
                    const delta = cursorTime(mouse) - pressTime
                    const original = handle.startEdge ? originalStart : originalEnd
                    const value = Math.abs(delta) < 0.001 ? original
                        : clipBar.timeline.trimAt(original + delta, clipBar.gesture.width, minimum, maximum)
                    if (handle.startEdge) clipBar.trimStartMs = value
                    else clipBar.trimEndMs = value
                }
                onReleased: {
                    if (!clipBar.trimming) return
                    const editor = clipBar.controller, id = clipBar.clipData.id
                    const start = clipBar.shownStartMs, end = clipBar.shownEndMs
                    const changed = start !== originalStart || end !== originalEnd
                    clipBar.stopTrim()
                    if (changed) Qt.callLater(() => editor.setLayerTiming(id, start, end))
                    else editor.selectLayer(id)
                }
                onCanceled: clipBar.stopTrim()
            }
        }
    }
}
