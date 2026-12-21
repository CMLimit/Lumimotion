import QtQuick
import QtQuick.Window

Item {
    id: drag
    required property ListView list
    required property var timeline
    readonly property var controller: timeline.controller
    readonly property var theme: timeline.theme
    property var sourceClip: null
    property point pointer
    property real grabTime: 0
    property real grabY: 0
    property real pressTime: 0
    property bool active: sourceClip !== null
    property bool committing: false
    property string targetTrack: ""
    property int targetStart: -1
    property real targetCenter: 0
    readonly property bool inBounds: pointer.x >= 0 && pointer.x < width && pointer.y >= 0 && pointer.y < height
    readonly property bool camera: sourceClip?.type === "camera"
    readonly property int duration: sourceClip ? sourceClip.endMs - sourceClip.startMs : 0
    function xAtStart(start) { return timeline.xAtFrame(timeline.frameAtOrAfter(start), width) }
    function widthAtStart(start) {
        if (!sourceClip || start < 0) return 0
        const frames = timeline.frameAtOrAfter(sourceClip.endMs) - timeline.frameAtOrAfter(sourceClip.startMs)
        return timeline.xAtFrame(frames, width) - timeline.xAtFrame(0, width)
    }
    clip: true

    function begin(index, data, press, originalCenterY) {
        if (committing) return
        // Keep the source delegate alive when the target viewport scrolls.
        list.currentIndex = index
        sourceClip = data
        pointer = press
        pressTime = timeline.timeAt(press.x, width)
        grabTime = pressTime - timeline.frameAtOrAfter(data.startMs) * 1000 / controller.fps
        grabY = press.y - originalCenterY
        sourceCenter = originalCenterY
    }

    function nearbyRows(y, wantsCamera, verticalDirection = 0) {
        const rows = []
        for (const row of list.contentItem.children) {
            if (!row.timelineDropRow) continue
            const data = row.modelData
            if (data.type === "group" || (data.type === "camera") !== wantsCamera || data.dropLocked) continue
            const center = row.mapToItem(drag, 0, timeline.layerRowHeight / 2).y
            const half = timeline.layerRowHeight / 2
            if (center + half <= 0 || center - half >= height) continue
            rows.push({trackId: data.trackId, center: center})
        }
        rows.sort((a, b) => Math.abs(a.center - y) - Math.abs(b.center - y)
            || (verticalDirection < 0 ? a.center - b.center : b.center - a.center))
        return rows
    }

    function updateTarget() {
        if (committing) return
        targetTrack = ""
        targetStart = -1
        if (!active || !inBounds || width <= 0) return
        const y = pointer.y - grabY
        const rows = nearbyRows(y, camera, Math.sign(y - sourceCenter))
        if (!rows.length) return
        const delta = timeline.timeAt(pointer.x, width) - pressTime
        const horizontal = Math.abs(delta) > 0.001
        const desired = horizontal
            ? Math.min(controller.durationMs - duration, timeline.snapBoundaryMs(sourceClip.startMs + delta))
            : sourceClip.startMs
        const approach = horizontal ? Math.sign(delta) : 0
        let row = rows[0]
        let start = controller.timelineDropStart(sourceClip.id, row.trackId, desired, approach)
        if (start < 0) {
            row = rows.slice(1).find(candidate => controller.canPlaceClipOnTrack(sourceClip.id, candidate.trackId, desired))
            if (!row) return
            start = desired
        }
        if (horizontal && start === desired) {
            const beatStart = timeline.clipStartAt(sourceClip.startMs + delta, duration, width)
            if (controller.canPlaceClipOnTrack(sourceClip.id, row.trackId, beatStart)) start = beatStart
        }
        targetTrack = row.trackId
        targetStart = start
        targetCenter = row.center
    }

    property real sourceCenter: 0
    function move(position) {
        if (!active || committing) return
        pointer = position
        updateTarget()
    }

    function clearGesture() {
        sourceClip = null
        targetTrack = ""
        targetStart = -1
        list.currentIndex = -1
        committing = false
    }

    function cancel() {
        if (active && !committing) clearGesture()
    }

    function finish(position) {
        if (!active || committing) return
        move(position)
        if (!targetTrack || targetStart < 0) {
            cancel()
            return
        }
        const id = sourceClip.id
        const trackId = targetTrack
        const start = targetStart
        committing = true
        // A cross-track move can rebuild the delegate handling the mouse release.
        // Keep the clip at its landing point until the model and view have updated.
        Qt.callLater(() => {
            try {
                if (controller.moveClipToTrack(id, trackId, start)) list.forceLayout()
            } finally {
                clearGesture()
            }
        })
    }

    function scrollStep(position, extent) {
        const edge = Math.min(28, extent / 3)
        if (position < edge) return (position - edge) * 0.55
        if (position > extent - edge) return (position - (extent - edge)) * 0.55
        return 0
    }

    Timer {
        interval: 20; repeat: true
        running: drag.active && !drag.committing && drag.inBounds
            && (drag.scrollStep(drag.pointer.x, drag.width) !== 0 || drag.scrollStep(drag.pointer.y, drag.height) !== 0)
        onTriggered: {
            const dx = drag.scrollStep(drag.pointer.x, drag.width)
            if (dx) timeline.setRange(timeline.range.x + dx * timeline.span / drag.width, timeline.span)
            list.contentY = timeline.clampedContentY(list.contentY + drag.scrollStep(drag.pointer.y, drag.height))
            drag.updateTarget()
        }
    }
    Connections {
        target: list.model
        function onModelAboutToBeReset() { drag.cancel() }
    }
    Connections {
        target: drag.Window.window
        function onActiveChanged() { if (!drag.Window.window.active) drag.cancel() }
    }
    Shortcut { sequence: "Escape"; enabled: drag.active && !drag.committing; onActivated: drag.cancel() }

    Rectangle {
        objectName: "timelineClipDropPreview"
        readonly property int startMs: drag.targetStart
        readonly property string trackId: drag.targetTrack
        visible: drag.active && startMs >= 0
        x: drag.xAtStart(startMs)
        y: drag.targetCenter - height / 2
        width: drag.widthAtStart(startMs); height: timeline.clipHeight; radius: 5
        color: Qt.alpha(theme.clipInk(drag.sourceClip?.type), 0.32)
        border.color: Qt.alpha(theme.clipInk(drag.sourceClip?.type), 0.72)
    }
    Item {
        id: proxy
        objectName: "timelineDraggedClip"
        visible: drag.active
        x: drag.committing ? drag.xAtStart(drag.targetStart)
            : drag.pointer.x - timeline.xAtTime(drag.grabTime + timeline.visibleStartMs, drag.width)
        y: (drag.committing ? drag.targetCenter : drag.pointer.y - drag.grabY) - height / 2
        width: drag.widthAtStart(drag.committing ? drag.targetStart : drag.sourceClip?.startMs ?? 0)
        height: timeline.clipHeight
        Rectangle {
            x: -3; y: 2; width: parent.width + 6; height: parent.height + 5
            radius: 8; color: Qt.rgba(0, 0, 0, 0.22)
        }
        Rectangle {
            x: -1; y: 2; width: parent.width + 2; height: parent.height + 3
            radius: 7; color: Qt.rgba(0, 0, 0, 0.36)
        }
        Rectangle {
            anchors.fill: parent; radius: 5
            color: theme.clipColor(drag.sourceClip?.type)
            border.color: theme.clipInk(drag.sourceClip?.type)
            Text {
                anchors.fill: parent; anchors.leftMargin: 10; anchors.rightMargin: 10
                verticalAlignment: Text.AlignVCenter; textFormat: Text.PlainText; elide: Text.ElideRight
                text: drag.sourceClip?.name ?? ""; color: theme.foreground; font.pixelSize: 13
            }
        }
    }
}
