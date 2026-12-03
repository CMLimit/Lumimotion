import QtQuick
import QtQuick.Controls

Item {
    id: markers
    required property var timeline
    readonly property var controller: timeline.controller
    readonly property var theme: timeline.theme
    property int selectedTime: -1
    readonly property bool editingMarker: (activeFocus && selectedTime >= 0) || menu.visible

    function remove(timeMs) {
        if (controller.removeBeatMarker(timeMs) && selectedTime === timeMs) selectedTime = -1
    }
    function move(sourceTime, frame) {
        if (!controller.moveBeatMarker(sourceTime, frame)) return
        selectedTime = timeline.frameBoundaryMs(frame)
        if (!controller.playing) controller.seekFrame(frame)
    }

    Keys.onDeletePressed: event => {
        if (!editingMarker) return
        remove(selectedTime)
        event.accepted = true
    }
    Keys.onEscapePressed: event => {
        if (!editingMarker) return
        selectedTime = -1
        event.accepted = true
    }

    Connections {
        target: markers.controller
        function onProjectReplaced() { markers.selectedTime = -1 }
    }
    Connections {
        target: markers.timeline
        function onBeatsChanged() {
            if (!markers.timeline.beats.includes(markers.selectedTime)) markers.selectedTime = -1
        }
    }

    StyledMenu {
        id: menu
        theme: markers.theme
        property int targetTime: -1
        StyledMenuItem {
            objectName: "deleteBeatMarker"
            theme: markers.theme; text: "删除节拍标记"
            enabled: markers.enabled && markers.timeline.beats.includes(menu.targetTime)
            onTriggered: markers.remove(menu.targetTime)
        }
    }

    Repeater {
        model: markers.timeline.visibleBeats
        delegate: MouseArea {
            id: flag
            required property int modelData
            required property int index
            readonly property int timeMs: modelData
            property real pressPosition
            property int previewFrame: -1
            readonly property var visibleBeats: markers.timeline.visibleBeats
            readonly property real home: markers.timeline.xAtTime(timeMs, markers.width)
            readonly property real beginHit: index === 0 ? 0
                : (home + markers.timeline.xAtTime(visibleBeats[index - 1], markers.width)) / 2
            readonly property real endHit: index === visibleBeats.length - 1 ? markers.width
                : (home + markers.timeline.xAtTime(visibleBeats[index + 1], markers.width)) / 2
            readonly property real position: previewFrame < 0 ? home : markers.timeline.xAtFrame(previewFrame, markers.width)
            objectName: "timelineBeatMarker"
            width: Math.max(0, Math.min(endHit, home + 10) - x); height: 19
            x: Math.max(beginHit, home - 10)
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            hoverEnabled: true
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.PointingHandCursor
            Accessible.role: Accessible.Button
            Accessible.name: "节拍标记 " + markers.timeline.timeLabel(timeMs)
            ToolTip.visible: containsMouse && !pressed
            ToolTip.text: Accessible.name + " · 拖动调整，右键删除"
            Rectangle {
                x: Math.round(flag.position - flag.x)
                y: 2; width: 1; height: 15; color: markers.theme.beat
                Rectangle {
                    x: flag.position > markers.width - width ? 1 - width : 0
                    width: 9; height: 8; radius: 2
                    color: flag.containsMouse || markers.selectedTime === flag.timeMs ? markers.theme.foreground : markers.theme.beat
                }
            }
            onPressed: mouse => {
                markers.forceActiveFocus()
                markers.selectedTime = timeMs
                pressPosition = mapToItem(markers, mouse.x, mouse.y).x
            }
            onPositionChanged: mouse => {
                if (!(pressedButtons & Qt.LeftButton)) return
                const at = mapToItem(markers, mouse.x, mouse.y).x
                if (Math.abs(at - pressPosition) >= Qt.styleHints.startDragDistance || previewFrame >= 0)
                    previewFrame = markers.timeline.frameAt(at, markers.width)
            }
            onReleased: mouse => {
                if (mouse.button === Qt.RightButton) {
                    menu.targetTime = timeMs
                    menu.popup()
                    return
                }
                const source = timeMs
                const at = mapToItem(markers, mouse.x, mouse.y).x
                const target = previewFrame >= 0 || Math.abs(at - pressPosition) >= Qt.styleHints.startDragDistance
                    ? markers.timeline.frameAt(at, markers.width) : -1
                previewFrame = -1
                if (target >= 0) markers.move(source, target)
                else markers.controller.seekFrame(markers.timeline.frameForTime(source))
            }
            onCanceled: previewFrame = -1
        }
    }
}
