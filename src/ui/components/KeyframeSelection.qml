import QtQuick

Item {
    id: selection
    required property ListView list
    required property var timeline
    readonly property var controller: timeline.controller
    readonly property var theme: timeline.theme

    property var selectedKeys: []
    readonly property var selectedIds: new Set(selectedKeys.map(key => keyId(key)))
    property int moveDelta: 0
    property string message: ""

    property bool marqueeArmed: false
    property bool marqueeActive: false
    property bool marqueeAdditive: false
    property point marqueeStart
    property point marqueeEnd

    clip: true

    function keyId(key) { return key.layerId + "/" + key.property + "/" + key.timeMs }

    function toggleKey(key) {
        const id = keyId(key)
        selectedKeys = selectedIds.has(id)
            ? selectedKeys.filter(old => keyId(old) !== id)
            : selectedKeys.concat([key])
    }

    function pruneSelection() {
        if (!selectedKeys.length) return
        const layers = controller.layers
        const byId = new Map(layers.map(layer => [layer.id, layer]))
        const displayed = new Map()
        for (const clip of layers) {
            if (!displayed.has(clip.trackId) || clip.id === controller.selectedId)
                displayed.set(clip.trackId, clip.id)
        }
        const trackTimes = new Map()
        const remaining = selectedKeys.filter(key => {
            const clip = byId.get(key.layerId)
            if (!clip || clip.hiddenInTimeline || timeline.expandedLayers[clip.trackId] !== true
                || displayed.get(clip.trackId) !== clip.id
                || key.timeMs < clip.startMs || key.timeMs >= clip.endMs) return false
            const trackId = key.layerId + "/" + key.property
            if (!trackTimes.has(trackId)) trackTimes.set(trackId, new Set(clip.propertyKeys[key.property] ?? []))
            return trackTimes.get(trackId).has(key.timeMs)
        })
        if (remaining.length !== selectedKeys.length) selectedKeys = remaining
    }

    function showMessage(text) {
        message = text || ""
        if (message) dismissMessage.restart()
    }

    function copySelection() {
        if (selectedKeys.length && !controller.copyKeyframes(selectedKeys)) {
            showMessage("选中的关键帧已变化，请重新选择。")
        } else {
            showMessage("")
        }
    }

    function applyResult(result) {
        showMessage(result.message)
        if (!result.keys || !result.keys.length) return false
        selectedKeys = Array.from(result.keys)
        pruneSelection()
        return true
    }

    function pasteAtPlayhead() {
        applyResult(controller.pasteKeyframes(controller.currentFrame))
    }

    function startMarquee(point, additive) {
        showMessage("")
        marqueeArmed = true
        marqueeAdditive = additive
        marqueeStart = point
        marqueeEnd = point
    }

    function updateMarquee(point) {
        if (!marqueeArmed) return
        if (Math.max(Math.abs(point.x - marqueeStart.x), Math.abs(point.y - marqueeStart.y)) >= Qt.styleHints.startDragDistance)
            marqueeActive = true
        marqueeEnd = Qt.point(Math.max(0, Math.min(width, point.x)), Math.max(0, Math.min(height, point.y)))
    }

    function finishMarquee(point) {
        if (!marqueeArmed) return false
        if (!marqueeActive) {
            cancelMarquee()
            if (!marqueeAdditive) selectedKeys = []
            return false
        }
        updateMarquee(point)
        const hits = []
        const seen = marqueeAdditive ? new Set(selectedIds) : new Set()
        const minimum = Qt.point(marquee.x, marquee.y)
        const maximum = Qt.point(marquee.x + marquee.width, marquee.y + marquee.height)
        for (let index = 0; index < list.count; ++index) {
            const row = list.itemAtIndex(index)
            if (row && row.tracksOpen) row.collectMarqueeKeys(selection, minimum, maximum, hits)
        }
        const combined = marqueeAdditive ? selectedKeys.slice() : []
        for (const key of hits) {
            const id = keyId(key)
            if (!seen.has(id)) {
                combined.push(key)
                seen.add(id)
            }
        }
        selectedKeys = combined
        cancelMarquee()
        return true
    }

    function cancelMarquee() {
        marqueeArmed = false
        marqueeActive = false
    }

    Keys.onPressed: event => {
        if (event.matches(StandardKey.Copy) && selectedKeys.length) {
            if (!event.isAutoRepeat) copySelection()
            event.accepted = true
        } else if (event.matches(StandardKey.Paste) && controller.copiedKeyframeCount > 0) {
            if (!event.isAutoRepeat) pasteAtPlayhead()
            event.accepted = true
        } else if (event.key === Qt.Key_Escape && (marqueeArmed || selectedKeys.length)) {
            cancelMarquee()
            selectedKeys = []
            moveDelta = 0
            event.accepted = true
        }
    }
    Connections {
        target: selection.controller
        function onSelectionChanged() { selection.pruneSelection() }
        function onFrameSceneChanged() {
            selection.cancelMarquee()
            selection.moveDelta = 0
            selection.pruneSelection()
        }
        function onProjectReplaced() {
            selection.cancelMarquee()
            selection.selectedKeys = []
            selection.moveDelta = 0
            selection.showMessage("")
        }
    }
    Connections {
        target: selection.timeline
        function onExpandedLayersChanged() {
            selection.cancelMarquee()
            selection.pruneSelection()
        }
    }
    Timer {
        id: dismissMessage
        interval: 6000
        onTriggered: selection.message = ""
    }
    Rectangle {
        id: marquee
        visible: selection.marqueeActive
        x: Math.min(selection.marqueeStart.x, selection.marqueeEnd.x)
        y: Math.min(selection.marqueeStart.y, selection.marqueeEnd.y)
        width: Math.abs(selection.marqueeEnd.x - selection.marqueeStart.x)
        height: Math.abs(selection.marqueeEnd.y - selection.marqueeStart.y)
        color: Qt.alpha(selection.theme.accent, 0.15)
        border.color: selection.theme.accent
    }
}
