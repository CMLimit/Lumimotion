import QtQuick
import QtQuick.Controls

Item {
    id: track
    required property var timeline
    required property var clip
    required property string label
    required property string propertyName
    readonly property var controller: timeline.controller
    readonly property var theme: timeline.theme
    readonly property var selection: timeline.keyframes
    readonly property int frame: controller.currentFrame
    height: 32

    function collectMarqueeKeys(area, minimum, maximum, hits) {
        const origin = timeArea.mapToItem(area, 0, timeArea.height / 2)
        if (origin.y < minimum.y || origin.y > maximum.y) return
        for (let index = 0; index < markers.count; ++index) {
            const marker = markers.itemAt(index)
            if (!marker) continue
            const x = origin.x + marker.x + marker.width / 2
            if (x >= minimum.x && x <= maximum.x) hits.push(marker.key)
        }
    }

    Text {
        x: 44; anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, keyButton.x - x - 6); elide: Text.ElideRight
        text: track.label; color: track.theme.foreground
    }
    KeyframeButton {
        id: keyButton
        objectName: "trackKeyButton-" + track.propertyName
        x: track.timeline.layerColumnWidth - 45
        anchors.verticalCenter: parent.verticalCenter
        width: 36; height: 29
        theme: track.theme
        controller: track.controller; clip: track.clip
        trackName: track.propertyName; trackLabel: track.label
    }
    Item {
        id: timeArea
        clip: true
        anchors.left: parent.left; anchors.leftMargin: track.timeline.layerColumnWidth
        anchors.right: parent.right; height: parent.height
        Rectangle { anchors.fill: parent; color: track.theme.panelDeep; opacity: 0.36 }
        KeyframeCurve {
            objectName: "keyframeCurve-" + track.propertyName
            anchors.fill: parent
            timeline: track.timeline; clip: track.clip; propertyName: track.propertyName
            opacity: 0.78
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            preventStealing: true
            onPressed: mouse => {
                if (mouse.button !== Qt.LeftButton || !track.selection.enabled) return
                track.selection.forceActiveFocus()
                track.selection.startMarquee(mapToItem(track.selection, mouse.x, mouse.y), !!(mouse.modifiers & Qt.ControlModifier))
            }
            onPositionChanged: mouse => {
                if (pressedButtons & Qt.LeftButton)
                    track.selection.updateMarquee(mapToItem(track.selection, mouse.x, mouse.y))
            }
            onReleased: mouse => {
                if (mouse.button === Qt.LeftButton && track.selection.finishMarquee(mapToItem(track.selection, mouse.x, mouse.y))) return
                if (!contains(Qt.point(mouse.x, mouse.y))) return
                track.controller.selectLayer(track.clip.id)
                const clickedFrame = track.timeline.frameAt(mouse.x, width)
                track.controller.seekFrame(clickedFrame)
                if (mouse.button === Qt.RightButton) keyMenu.openFor(track.clip.id, track.propertyName, clickedFrame)
            }
            onCanceled: track.selection.cancelMarquee()
        }
        Repeater {
            id: markers
            model: (track.clip.propertyKeys[track.propertyName] ?? []).filter(t => t >= track.clip.startMs && t < track.clip.endMs)
            Item {
                id: marker
                required property var modelData
                objectName: "propertyKeyframe-" + track.propertyName
                readonly property int first: track.timeline.frameAtOrAfter(track.clip.startMs)
                readonly property int last: track.timeline.frameAtOrAfter(track.clip.endMs) - 1
                readonly property int originalFrame: track.timeline.keyframeDisplayFrame(modelData, first, last)
                readonly property var key: ({ layerId: track.clip.id, property: track.propertyName, timeMs: modelData })
                readonly property bool selected: track.selection.selectedIds.has(track.selection.keyId(key))
                property int dragFrame: -1
                readonly property int previewFrame: dragFrame >= 0 ? dragFrame : originalFrame + (selected ? track.selection.moveDelta : 0)
                x: track.timeline.xAtFrame(previewFrame, timeArea.width) - width / 2
                y: (timeArea.height - height) / 2; width: 22; height: 26
                Rectangle {
                    anchors.centerIn: parent
                    width: marker.selected ? 15 : 12; height: width; rotation: 45; radius: 1
                    color: marker.selected ? track.theme.foreground
                        : track.frame === marker.originalFrame ? track.theme.playhead : track.theme.accent
                    border.width: marker.selected ? 2 : 0; border.color: track.theme.accent
                    antialiasing: true
                }
                MouseArea {
                    anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    preventStealing: true
                    property point pressPoint
                    property bool toggleMode: false
                    property bool batchDrag: false
                    onPressed: mouse => {
                        if (mouse.button !== Qt.LeftButton || !track.selection.enabled) return
                        track.selection.forceActiveFocus()
                        track.selection.showMessage("")
                        pressPoint = mapToItem(timeArea, mouse.x, mouse.y)
                        toggleMode = !!(mouse.modifiers & Qt.ControlModifier)
                        if (!toggleMode && !marker.selected) track.selection.selectedKeys = [marker.key]
                        batchDrag = !toggleMode && track.selection.selectedKeys.length > 1
                    }
                    onPositionChanged: mouse => {
                        if (!(pressedButtons & Qt.LeftButton) || toggleMode || !marker.selected || track.clip.locked || !track.selection.enabled) return
                        const x = mapToItem(timeArea, mouse.x, mouse.y).x
                        if (marker.dragFrame < 0 && !track.selection.moveDelta && Math.abs(x - pressPoint.x) < 2) return
                        if (batchDrag) {
                            const pixels = x - pressPoint.x
                            const time = marker.originalFrame * 1000 / track.controller.fps
                                + pixels / Math.max(1, timeArea.width) * track.timeline.visibleDurationMs
                            track.selection.moveDelta = track.timeline.keyFrameAt(time, timeArea.width, marker.first, marker.last)
                                - marker.originalFrame
                        } else {
                            const time = track.timeline.timeAt(x, timeArea.width)
                            marker.dragFrame = track.timeline.keyFrameAt(time, timeArea.width, marker.first, marker.last)
                        }
                    }
                    onReleased: mouse => {
                        const key = marker.key
                        const selection = track.selection
                        const original = marker.originalFrame
                        const target = marker.selected ? marker.dragFrame : -1
                        marker.dragFrame = -1
                        const editor = track.controller
                        if (mouse.button === Qt.RightButton) {
                            editor.seekFrame(original)
                            keyMenu.openFor(key.layerId, key.property, original, key.timeMs)
                            return
                        }
                        const delta = selection.moveDelta
                        selection.moveDelta = 0
                        if (toggleMode && selection.enabled) {
                            const point = mapToItem(timeArea, mouse.x, mouse.y)
                            if (Math.max(Math.abs(point.x - pressPoint.x), Math.abs(point.y - pressPoint.y)) < Qt.styleHints.startDragDistance)
                                selection.toggleKey(key)
                            return
                        }
                        let frame = original
                        if (batchDrag && delta && marker.selected && selection.enabled) {
                            if (selection.applyResult(editor.moveKeyframes(selection.selectedKeys, delta))) frame += delta
                        } else if (target >= 0 && selection.enabled && editor.movePropertyKey(key.layerId, key.property, key.timeMs, target)) {
                            selection.selectedKeys = [{ layerId: key.layerId, property: key.property, timeMs: target * 1000 / editor.fps }]
                            frame = target
                        }
                        editor.selectLayer(key.layerId)
                        editor.seekFrame(frame)
                    }
                    onDoubleClicked: mouse => {
                        if (mouse.button === Qt.LeftButton && track.selection.enabled && !track.clip.locked)
                            track.timeline.editKeyValue(marker.key.layerId, marker.key.property, track.label,
                                                        marker.originalFrame, marker.modelData)
                    }
                    onCanceled: {
                        marker.dragFrame = -1
                        track.selection.moveDelta = 0
                    }
                }
            }
        }
    }
    StyledMenu {
        id: keyMenu
        objectName: "propertyKeyMenu"
        theme: track.theme
        property string layerId: ""
        property string trackName: ""
        property int targetFrame: -1
        property real targetTime: -1
        readonly property bool inClip: track.clip.id === layerId && track.propertyName === trackName
            && targetFrame >= Math.ceil(track.clip.startMs * track.controller.fps / 1000)
            && targetFrame < Math.ceil(track.clip.endMs * track.controller.fps / 1000)
        readonly property bool writable: track.selection.enabled && inClip && !track.clip.locked
        readonly property bool hasKey: {
            const revision = track.controller.projectRevision
            return inClip && track.controller.hasPropertyKey(layerId, trackName, targetFrame, targetTime)
        }
        function openFor(id, name, frame, time = -1) {
            layerId = id
            trackName = name
            targetFrame = frame
            targetTime = time
            popup()
        }
        StyledMenuItem {
            theme: track.theme; text: "添加关键帧"
            enabled: keyMenu.writable && !keyMenu.hasKey
            onTriggered: if (enabled) track.controller.togglePropertyKey(keyMenu.layerId, keyMenu.trackName, keyMenu.targetFrame)
        }
        StyledMenuItem {
            objectName: "copyPropertyKey"; theme: track.theme; text: "复制关键帧"
            enabled: track.selection.enabled && keyMenu.hasKey
            onTriggered: if (enabled) track.controller.copyPropertyKey(keyMenu.layerId, keyMenu.trackName, keyMenu.targetFrame, keyMenu.targetTime)
        }
        StyledMenuItem {
            objectName: "pastePropertyKey"; theme: track.theme; text: "粘贴关键帧"
            enabled: keyMenu.writable && (keyMenu.targetTime < 0 || keyMenu.hasKey) && track.controller.copiedKeyProperty === keyMenu.trackName
            onTriggered: if (enabled) track.controller.pastePropertyKey(keyMenu.layerId, keyMenu.trackName, keyMenu.targetFrame, keyMenu.targetTime)
        }
        StyledMenuItem {
            objectName: "deletePropertyKey"; theme: track.theme; text: "删除关键帧"
            enabled: keyMenu.writable && keyMenu.hasKey
            onTriggered: if (enabled) track.controller.removePropertyKey(keyMenu.layerId, keyMenu.trackName, keyMenu.targetFrame, keyMenu.targetTime)
        }
        StyledMenuItem {
            objectName: "editPropertyKeyValue"; theme: track.theme; text: "编辑关键帧数值…"
            enabled: keyMenu.writable && keyMenu.hasKey
            onTriggered: if (enabled)
                track.timeline.editKeyValue(keyMenu.layerId, keyMenu.trackName, track.label, keyMenu.targetFrame, keyMenu.targetTime)
        }
        StyledMenuItem {
            objectName: "editPropertyKeyEasing"; theme: track.theme; text: "编辑缓动曲线"
            enabled: keyMenu.writable && keyMenu.hasKey
            onTriggered: if (enabled) track.timeline.editEasing(keyMenu.layerId, keyMenu.trackName, keyMenu.targetFrame, keyMenu.targetTime)
        }
    }
}
