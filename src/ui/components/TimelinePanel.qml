import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQml.Models
import LumiMotion.Native 1.0

Rectangle {
    id: panel
    objectName: "timelinePanel"
    required property var theme
    required property var controller
    required property bool keyframeEditingEnabled
    readonly property alias keyframes: keySelection
    readonly property bool keyframeSelectionFocused: keySelection.activeFocus
        && (keySelection.marqueeArmed || keySelection.selectedKeys.length > 0)
    readonly property bool beatMarkerFocused: beatFlags.editingMarker
    readonly property bool canEditBeats: keyframeEditingEnabled && !renameDialog.visible && !easingDialog.visible && !reordering
    property bool snapBeats: true
    signal mediaError()
    signal addBeatRequested()
    signal inspectLayerRequested(var layer, string action)
    signal canvasLayerAction(string layerId, string action)
    property bool hasCanvasSelection: false
    function editEasing(layerId, propertyName, frame, exactTime = -1) { easingDialog.edit(layerId, propertyName, frame, exactTime) }
    EasingDialog { id: easingDialog; objectName: "propertyEasingDialog"; theme: panel.theme; controller: panel.controller }
    KeyframeValueDialog { id: keyValueDialog; theme: panel.theme; controller: panel.controller }
    function editKeyValue(id, name, label, frame, exactTime) {
        keyValueDialog.edit(id, name, label, frame, exactTime)
    }
    readonly property bool renaming: renameDialog.visible
    readonly property bool reordering: reorder.active || clipDrag.active || trimmingClip
    property bool trimmingClip: false
    readonly property bool canGroupSelection: {
        const selected = controller.selectedIds
        if (!selected.length) return false
        return !controller.layers.some(layer => selected.includes(layer.id)
            && (layer.locked || layer.type === "group" || layer.groupId.length))
    }
    function rename(layer, scope = "track") {
        if (!layer || layer.locked) return
        const track = scope === "track"
        if (track && controller.timelineRows().find(row => row.trackId === layer.trackId)?.dropLocked) return
        renameDialog.edit(track ? layer.trackId : layer.id, track ? layer.trackName : layer.name, track)
    }
    StyledDialog {
        id: renameDialog
        theme: panel.theme; title: trackScope ? "重命名图层" : "重命名片段"; modal: true; width: 340
        parent: Overlay.overlay; anchors.centerIn: parent
        property string layerId
        property bool trackScope: true
        function edit(id, name, track) {
            layerId = id
            trackScope = track
            nameInput.text = name
            open()
        }
        onOpened: { nameInput.forceActiveFocus(); nameInput.selectAll() }
        contentItem: ColumnLayout {
            TextField {
                id: nameInput; objectName: "layerRenameInput"
                Layout.fillWidth: true; color: panel.theme.foreground
                selectByMouse: true; Accessible.name: renameDialog.trackScope ? "图层名称" : "片段名称"
                onAccepted: if (text.trim().length) renameDialog.accept()
            }
            RowLayout {
                Layout.alignment: Qt.AlignRight
                ActionButton { theme: panel.theme; text: "取消"; onClicked: renameDialog.reject() }
                ActionButton { theme: panel.theme; primary: true; text: "确定"; enabled: !!nameInput.text.trim(); onClicked: renameDialog.accept() }
            }
        }
        onAccepted: {
            if (trackScope) panel.controller.renameTrack(layerId, nameInput.text)
            else panel.controller.renameLayer(layerId, nameInput.text)
        }
    }
    property var expandedLayers: ({})
    function toggleTracks(id) {
        const expanded = Object.assign({}, expandedLayers)
        if (expanded[id]) delete expanded[id]
        else expanded[id] = true
        expandedLayers = expanded
    }
    function showClipTracks(clip) {
        controller.selectLayer(clip.id)
        if (!expandedLayers[clip.trackId]) toggleTracks(clip.trackId)
    }
    AudioFadeDialog { id: audioFadeDialog; theme: panel.theme; controller: panel.controller }
    function showAudioFades(clip) { if (clip?.mediaHasAudio && !clip.locked) audioFadeDialog.openFor(clip) }
    function clipBoundary(clip, start, trim, frame = controller.currentFrame) {
        const boundary = Math.min(controller.durationMs, frameBoundaryMs(frame + (start ? 0 : 1)))
        if (trim) {
            if (boundary > clip.startMs && boundary < clip.endMs)
                controller.setLayerTiming(clip.id, start ? boundary : clip.startMs, start ? clip.endMs : boundary)
        } else controller.moveLayerInTime(clip.id, start ? boundary : boundary - (clip.endMs - clip.startMs))
    }
    function moveTrackBy(clip, direction) {
        const rows = controller.timelineRows()
        const selected = new Set(controller.selectedIds)
        const selectedTracks = new Set()
        for (const layer of controller.layers) {
            if (selected.has(layer.id)) selectedTracks.add(layer.trackId)
        }
        const index = rows.findIndex(layer => layer.trackId === clip.trackId)
        for (let i = index + direction; index >= 0 && i >= 0 && i < rows.length; i += direction) {
            const neighbor = rows[i]
            if (selectedTracks.has(neighbor.trackId) || selected.has(neighbor.groupId)) continue
            controller.reorderSelectedTimelineRows(neighbor.id, direction > 0)
            break
        }
    }
    function openClipMenu(clip, point = null, scope = "clip") {
        if (!clip || !keyframeEditingEnabled) return
        const row = Array.from(layerList.contentItem.children).find(item => item.timelineDropRow
            && item.modelData.trackId === clip.trackId)
        if (!controller.selectedIds.includes(clip.id)) controller.selectLayer(clip.id)
        clipMenu.openFor(clip, scope, row?.modelData ?? null, point)
    }
    function openCanvasLayerMenu(id, point) {
        openClipMenu(controller.layers.find(layer => layer.id === id), point, "canvas")
    }
    function openTrackMenu(track, point) {
        if (!keyframeEditingEnabled) return
        controller.selectTracksForContext(track.trackId)
        clipMenu.openFor(track, "track", track, point)
    }
    LayerContextMenu { id: clipMenu; theme: panel.theme; timeline: panel }
    function clampedContentY(y) {
        const limit = layerList.originY + Math.max(0, layerList.contentHeight - layerList.height)
        return Math.max(layerList.originY, Math.min(limit, y))
    }
    readonly property int layerColumnWidth: 292
    readonly property int layerRowHeight: 54
    readonly property int clipHeight: 38
    readonly property int layerHitInset: 5
    readonly property int layerHitHeight: layerRowHeight - 2 * layerHitInset
    readonly property int trackRightMargin: 20
    // Store both endpoints together so a drag never exposes a half-updated range.
    property point range: Qt.point(0, 1)
    readonly property real minSpan: Math.min(1, 8 * 1000 / (controller.fps * controller.durationMs))
    readonly property real span: range.y - range.x
    readonly property real visibleStartMs: range.x * controller.durationMs
    readonly property real visibleDurationMs: span * controller.durationMs
    readonly property var beats: controller.beatMarkers
    readonly property var visibleBeats: {
        const end = visibleStartMs + visibleDurationMs
        const spacing = 4 * visibleDurationMs / Math.max(1, timelineDrop.width)
        const result = []
        for (let i = lowerBoundTime(beats, visibleStartMs); i < beats.length && beats[i] <= end;
             i = lowerBoundTime(beats, beats[i] + spacing, i + 1))
            result.push(beats[i])
        return result
    }
    function lowerBoundTime(times, timeMs, first = 0) {
        let last = times.length
        while (first < last) {
            const middle = (first + last) >>> 1
            if (times[middle] < timeMs) first = middle + 1
            else last = middle
        }
        return first
    }
    function setRange(start, size) {
        size = Math.max(minSpan, Math.min(1, size))
        start = Math.max(0, Math.min(1 - size, start))
        const end = start + size
        if (range.x !== start || range.y !== end) range = Qt.point(start, end)
    }
    onMinSpanChanged: if (span < minSpan) setRange(range.x, minSpan)
    function zoomBy(factor, anchor) {
        const next = Math.max(minSpan, Math.min(1, span / factor))
        setRange(range.x + (span - next) * Math.max(0, Math.min(1, anchor)), next)
    }
    function zoomAtPlayhead(factor) {
        const anchor = (controller.currentFrame * 1000 / controller.fps - visibleStartMs) / visibleDurationMs
        zoomBy(factor, anchor >= 0 && anchor <= 1 ? anchor : 0.5)
    }
    function xAtTime(ms, width) { return (ms - visibleStartMs) * width / visibleDurationMs }
    readonly property real frameMs: 1000 / controller.fps
    readonly property real pixelsPerFrame: timelineDrop.width * frameMs / visibleDurationMs
    readonly property bool frameRuler: pixelsPerFrame >= 8
    readonly property int ticksPerLabel: {
        if (!frameRuler) return 5
        for (const step of [1, 2, 5, 10]) if (step * pixelsPerFrame >= 72) return step
        return 10
    }
    readonly property real tickUnitMs: {
        if (frameRuler) return frameMs
        const wanted = visibleDurationMs * 82 / Math.max(1, timelineDrop.width)
        const steps = [1000, 2000, 5000, 10000, 15000, 30000, 60000, 120000, 300000, 600000, 1800000, 3600000]
        for (const step of steps) if (step >= wanted && step / 5 >= frameMs) return step / 5
        return steps[steps.length - 1] / 5
    }
    readonly property int firstTick: Math.ceil(visibleStartMs / tickUnitMs - (frameRuler ? 0.0000001 : 0.5 * frameMs / tickUnitMs))
    readonly property int lastTick: Math.floor((visibleStartMs + visibleDurationMs) / tickUnitMs
        + (frameRuler ? 0.0000001 : 0.5 * frameMs / tickUnitMs))
    readonly property int firstMajorTick: Math.ceil(firstTick / ticksPerLabel) * ticksPerLabel
    // Reserve enough reusable ticks for both edges of a fractional viewport.
    readonly property int minorTickCapacity: Math.ceil(visibleDurationMs / tickUnitMs - 0.000001) + 2
    readonly property int majorTickCapacity: Math.ceil(visibleDurationMs / (tickUnitMs * ticksPerLabel) - 0.000001) + 2
    function pooledTick(slot, first, capacity) {
        return first + (slot + capacity - first % capacity) % capacity
    }
    function tickX(tick, width) {
        return xAtFrame(frameRuler ? tick : Math.round(tick * tickUnitMs / frameMs), width)
    }
    function tickLabel(tick) { return frameRuler ? tick + "f" : timeLabel(tick * tickUnitMs) }
    function timeLabel(timeMs) {
        if (timeMs < 60000) return timeMs / 1000 + "s"
        const seconds = String(Math.floor(timeMs / 1000) % 60).padStart(2, "0")
        const fraction = timeMs % 1000
        return Math.floor(timeMs / 60000) + ":" + seconds + (fraction ? "." + String(fraction).padStart(3, "0").replace(/0+$/, "") : "")
    }
    function frameForTime(timeMs) {
        const frame = Math.round(timeMs * controller.fps / 1000)
        return Math.max(0, Math.min(controller.maxFrame, frame))
    }
    function timeAt(x, width) { return visibleStartMs + x / Math.max(1, width) * visibleDurationMs }
    function frameAt(x, width) { return frameForTime(timeAt(x, width)) }
    function frameAtOrAfter(timeMs) { return Math.ceil(timeMs * controller.fps / 1000) }
    function keyframeDisplayFrame(timeMs, first, last) {
        return Math.max(first, Math.min(last, frameForTime(timeMs)))
    }
    function xAtFrame(frame, width) {
        return xAtTime(frame * 1000 / controller.fps, width)
    }
    function frameBoundaryMs(frame) {
        return Math.floor(frame * 1000 / controller.fps)
    }
    function snapBoundaryMs(timeMs) {
        if (timeMs >= controller.durationMs) return controller.durationMs
        const frame = Math.round(timeMs * controller.fps / 1000)
        return Math.max(0, Math.min(controller.durationMs, frameBoundaryMs(frame)))
    }
    function nearbyBeat(timeMs, width, accepts) {
        if (!snapBeats || width <= 0) return -1
        const tolerance = Math.min(250, 10 * visibleDurationMs / width)
        let match = -1, distance = tolerance + 0.000001
        for (let i = lowerBoundTime(beats, timeMs - tolerance); i < beats.length && beats[i] <= timeMs + tolerance; ++i) {
            const candidate = beats[i]
            const offset = Math.abs(candidate - timeMs)
            if (offset < distance && accepts(candidate)) {
                match = candidate
                distance = offset
            }
        }
        return match
    }
    function clipStartAt(timeMs, length, width) {
        const end = timeMs + length
        const canPlace = start => start >= 0 && start + length <= controller.durationMs
            && Math.ceil(start * controller.fps / 1000) < Math.ceil((start + length) * controller.fps / 1000)
        const left = nearbyBeat(timeMs, width, canPlace)
        const right = nearbyBeat(end, width, beat => canPlace(beat - length))
        if (right >= 0 && (left < 0 || Math.abs(right - end) < Math.abs(left - timeMs))) return right - length
        return left >= 0 ? left : Math.min(controller.durationMs - length, snapBoundaryMs(timeMs))
    }
    function trimAt(timeMs, width, minimum, maximum) {
        const beat = nearbyBeat(timeMs, width, candidate => candidate >= minimum && candidate <= maximum)
        return beat >= 0 ? beat : Math.max(minimum, Math.min(maximum, snapBoundaryMs(timeMs)))
    }
    function keyFrameAt(timeMs, width, first, last) {
        const snapped = nearbyBeat(timeMs, width, candidate => {
            const frame = frameForTime(candidate)
            return frame >= first && frame <= last
        })
        return Math.max(first, Math.min(last, frameForTime(snapped >= 0 ? snapped : timeMs)))
    }
    readonly property var groups: {
        const layers = controller.layers, result = []
        for (let i = 0; i < layers.length; ++i) if (layers[i].type === "group") result.push(layers[i])
        return result
    }
    Layout.fillWidth: true; Layout.preferredHeight: 278; Layout.minimumHeight: 186; color: panel.theme.panelDeep
    Item {
        anchors.fill: timelineDrop
        anchors.topMargin: panel.theme.panelHeaderHeight
        clip: true
        Repeater {
            model: panel.majorTickCapacity
            Rectangle {
                required property int index
                readonly property int tick: panel.pooledTick(index, panel.firstMajorTick / panel.ticksPerLabel,
                                                             panel.majorTickCapacity) * panel.ticksPerLabel
                visible: tick <= panel.lastTick
                x: panel.tickX(tick, parent.width)
                width: 1
                height: parent.height
                color: panel.theme.stroke
                opacity: 0.44
            }
        }
        Repeater {
            model: panel.visibleBeats
            Rectangle {
                required property int modelData
                x: panel.xAtTime(modelData, parent.width)
                width: 1; height: parent.height
                color: panel.theme.beat; opacity: 0.26
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        Rectangle {
            Layout.fillWidth: true; height: panel.theme.panelHeaderHeight; color: panel.theme.panel
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.theme.stroke }
            RowLayout {
                anchors.fill: parent; anchors.rightMargin: panel.trackRightMargin; spacing: 0
                Item {
                    Layout.preferredWidth: panel.layerColumnWidth; Layout.fillHeight: true
                    PanelTitle { anchors.left: parent.left; anchors.leftMargin: panel.theme.panelMargin; anchors.verticalCenter: parent.verticalCenter; text: "图层"; theme: panel.theme }
                    Row {
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        ActionButton {
                            theme: panel.theme; text: "复制关键帧"; height: 32; outlined: true
                            enabled: keySelection.enabled && keySelection.selectedKeys.length > 0
                            onClicked: { keySelection.forceActiveFocus(); keySelection.copySelection() }
                            ToolTip.visible: hovered; ToolTip.text: "复制所选关键帧（Ctrl+C）"
                        }
                        ActionButton {
                            theme: panel.theme; text: "粘贴到播放头"; height: 32; outlined: true
                            enabled: keySelection.enabled && panel.controller.copiedKeyframeCount > 0
                            onClicked: { keySelection.forceActiveFocus(); keySelection.pasteAtPlayhead() }
                            ToolTip.visible: hovered; ToolTip.text: "粘贴关键帧到播放头（Ctrl+V）"
                        }
                    }
                }
                Item {
                    id: ruler
                    objectName: "timelineRuler"; clip: true
                    Layout.fillWidth: true; Layout.fillHeight: true
                    Repeater {
                        model: panel.minorTickCapacity
                        Item {
                            required property int index
                            readonly property int tick: panel.pooledTick(index, panel.firstTick, panel.minorTickCapacity)
                            readonly property bool major: tick % panel.ticksPerLabel === 0
                            visible: tick <= panel.lastTick
                            x: panel.tickX(tick, ruler.width)
                            anchors.bottom: parent.bottom
                            width: 1
                            height: major ? 12 : 6
                            Rectangle { anchors.fill: parent; color: panel.theme.muted; opacity: parent.major ? 0.65 : 0.35 }
                            Text {
                                text: parent.major ? panel.tickLabel(parent.tick) : ""
                                visible: parent.major
                                x: Math.min(5, ruler.width - parent.x - width)
                                y: -height - 5
                                color: panel.theme.muted
                                font.family: panel.theme.displayFont
                                font.pixelSize: 12
                            }
                        }
                    }
                    Rectangle {
                        x: panel.xAtFrame(panel.controller.currentFrame, ruler.width)
                        anchors.bottom: parent.bottom
                        width: 1; height: 15; color: panel.theme.playhead
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top
                            width: 8; height: 8
                            rotation: 45; radius: 1
                            color: panel.theme.playhead
                        }
                    }
                    MouseArea {
                        anchors.fill: parent
                        onPressed: mouse => {
                            if (keySelection.enabled) keySelection.forceActiveFocus()
                            panel.controller.seekFrame(panel.frameAt(mouse.x, width))
                        }
                        onPositionChanged: mouse => { if (pressed) panel.controller.seekFrame(panel.frameAt(mouse.x, width)) }
                    }
                    TimelineBeatMarkers {
                        id: beatFlags
                        anchors.fill: parent
                        timeline: panel
                        enabled: panel.canEditBeats
                    }
                    Rectangle {
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.min(parent.width - 16, batchStatus.implicitWidth + 16)
                        height: 26; radius: panel.theme.controlRadius
                        color: panel.theme.panelDeep
                        visible: batchStatus.text.length > 0
                        Text {
                            id: batchStatus; objectName: "keyframeBatchStatus"
                            anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8
                            verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
                            color: panel.theme.danger; text: keySelection.message
                            textFormat: Text.PlainText
                        }
                    }
                }
            }
        }
        ListView {
            id: layerList
            objectName: "timelineLayerList"
            Layout.fillWidth: true; Layout.fillHeight: true; clip: true
            interactive: false
            ScrollBar.vertical: ScrollBar {
                id: layerScrollBar
                objectName: "timelineVerticalScroll"
                width: panel.trackRightMargin
                policy: layerList.contentHeight > layerList.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                hoverEnabled: true
                Accessible.name: "纵向滚动图层"
                background: Rectangle {
                    color: panel.theme.panelDeep
                    radius: 5
                }
                contentItem: Rectangle {
                    radius: 5
                    color: layerScrollBar.pressed ? panel.theme.accent
                        : layerScrollBar.hovered ? panel.theme.muted : panel.theme.raised
                }
            }
            model: panel.controller.timelineModel
            delegate: Rectangle {
                id: layerRow
                required property var modelData
                required property int index
                objectName: "timelineRow_" + modelData.id
                readonly property bool timelineDropRow: true
                readonly property var clips: modelData.clips ?? []
                readonly property var clipsById: new Map(clips.map(clip => [clip.id, clip]))
                property var clipIds: []
                onClipsChanged: {
                    const ids = clips.map(clip => clip.id)
                    if (ids.length !== clipIds.length || ids.some((id, index) => clipIds[index] !== id))
                        clipIds = ids
                }
                readonly property var activeClip: clips.find(clip => clip.id === panel.controller.selectedId) ?? clips[0] ?? modelData
                readonly property bool selected: panel.controller.selectedIds.includes(modelData.id)
                    || clips.some(clip => panel.controller.selectedIds.includes(clip.id))
                readonly property bool tracksOpen: modelData.type !== "group" && panel.expandedLayers[modelData.trackId] === true
                function collectMarqueeKeys(area, minimum, maximum, hits) {
                    for (let index = 0; index < propertyTracks.count; ++index) {
                        const item = propertyTracks.itemAt(index)
                        if (item) item.collectMarqueeKeys(area, minimum, maximum, hits)
                    }
                }
                width: layerList.width; height: panel.layerRowHeight + tracks.height
                readonly property string trackType: modelData.type === "camera" || modelData.type === "group" ? modelData.type
                    : clips.length > 0 && clips.every(clip => clip.type === "audio") ? "audio" : "media"
                color: Qt.alpha(panel.theme.trackColor(trackType, selected), 0.78)
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.theme.stroke; opacity: 0.52 }
                RowLayout {
                    anchors.top: parent.top; anchors.left: parent.left; anchors.right: parent.right
                    anchors.rightMargin: panel.trackRightMargin; height: panel.layerRowHeight; spacing: 0
                    Item {
                    objectName: "timelineLayerColumn"
                    Layout.preferredWidth: panel.layerColumnWidth; Layout.fillHeight: true
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        anchors.topMargin: panel.layerHitInset
                        anchors.bottomMargin: panel.layerHitInset
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        preventStealing: true
                        property point start
                        property bool dragged: false
                        property bool doubleClick: false
                        onPressed: mouse => {
                            start = mapToItem(reorder, mouse.x, mouse.y)
                            dragged = false
                            doubleClick = false
                            forceActiveFocus()
                        }
                        onPositionChanged: mouse => {
                            if (!(pressedButtons & Qt.LeftButton) || mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) return
                            const p = mapToItem(reorder, mouse.x, mouse.y)
                            if (!dragged && Math.abs(p.y - start.y) >= Qt.styleHints.startDragDistance) {
                                dragged = true
                                reorder.begin(layerRow.index, layerRow.modelData.trackId, layerRow.selected, p)
                            } else if (dragged && reorder.active) reorder.move(p)
                        }
                        onDoubleClicked: mouse => {
                            if (mouse.button === Qt.LeftButton && !mouse.modifiers) {
                                doubleClick = true
                                panel.controller.selectTrackRow(layerRow.modelData.trackId, false, false)
                                panel.rename(layerRow.modelData)
                            }
                        }
                        onReleased: mouse => {
                            if (dragged) { reorder.finish(mapToItem(reorder, mouse.x, mouse.y)); return }
                            if (doubleClick || !contains(Qt.point(mouse.x, mouse.y))) return
                            if (mouse.button === Qt.RightButton)
                                panel.openTrackMenu(layerRow.modelData, mapToItem(Overlay.overlay, mouse.x, mouse.y))
                            else panel.controller.selectTrackRow(layerRow.modelData.trackId, !!(mouse.modifiers & Qt.ControlModifier), !!(mouse.modifiers & Qt.ShiftModifier))
                        }
                        onCanceled: if (dragged) reorder.cancel()
                    }
                    RowLayout {
                    anchors.fill: parent; anchors.leftMargin: 8; anchors.rightMargin: 8; spacing: 4
                    ActionButton {
                        readonly property bool isGroup: layerRow.modelData.type === "group"
                        objectName: isGroup ? "toggleGroupCollapsed" : "toggleAnimationTracks"; theme: panel.theme
                        visible: isGroup || layerRow.clips.some(clip => clip.type !== "audio" || clip.mediaHasAudio)
                        text: (isGroup ? !layerRow.modelData.collapsed : layerRow.tracksOpen) ? "▾" : "▸"
                        Accessible.name: isGroup ? (layerRow.modelData.collapsed ? "展开组" : "折叠组")
                            : (layerRow.tracksOpen ? "收起片段关键帧" : "展开片段关键帧")
                        Layout.preferredWidth: 34; Layout.preferredHeight: panel.layerHitHeight
                        onClicked: {
                            if (isGroup) panel.controller.setGroupCollapsed(layerRow.modelData.id, !layerRow.modelData.collapsed)
                            else panel.toggleTracks(layerRow.modelData.trackId)
                        }
                        ToolTip.visible: hovered; ToolTip.text: Accessible.name
                    }
                    ActionButton {
                        id: visibilityButton; objectName: "layerVisibility"; theme: panel.theme; text: layerRow.modelData.visible ? "隐藏" : "显示"; Layout.preferredWidth: 42; Layout.preferredHeight: panel.layerHitHeight; padding: 8; topPadding: 9; bottomPadding: 9
                        contentItem: LayerControlIcon { kind: "visibility"; active: layerRow.modelData.visible; ink: visibilityButton.enabled ? panel.theme.foreground : panel.theme.muted }
                        onClicked: panel.controller.toggleTrackVisibility(layerRow.modelData.trackId); ToolTip.visible: hovered; ToolTip.text: layerRow.modelData.visible ? "隐藏轨道" : "显示轨道"
                    }
                    ActionButton {
                        id: lockButton; objectName: "layerLock"; theme: panel.theme; text: layerRow.modelData.locked ? "解锁" : "锁定"; enabled: !layerRow.modelData.locked || layerRow.modelData.ownLocked; Layout.preferredWidth: 42; Layout.preferredHeight: panel.layerHitHeight; padding: 8; topPadding: 9; bottomPadding: 9
                        contentItem: LayerControlIcon { kind: "lock"; active: layerRow.modelData.locked; ink: lockButton.enabled ? panel.theme.foreground : panel.theme.muted }
                        onClicked: panel.controller.toggleTrackLock(layerRow.modelData.trackId); ToolTip.visible: hovered; ToolTip.text: layerRow.modelData.locked ? "解锁轨道" : "锁定轨道"
                    }
                    Text {
                        objectName: "timelineLayerName"
                        textFormat: Text.PlainText; text: (layerRow.modelData.groupId.length ? "  ↳ " : "") + layerRow.modelData.name
                        color: ["camera", "audio"].includes(layerRow.trackType) ? panel.theme.clipInk(layerRow.trackType) : panel.theme.foreground
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                    }
                    }
                    Item {
                        id: clipTrack
                        Layout.fillWidth: true; Layout.fillHeight: true; clip: true
                        Loader {
                            anchors.fill: parent
                            active: layerRow.trackType === "group"
                            sourceComponent: GroupTrackCoverage {
                                spans: layerRow.modelData.groupSummary?.spans ?? []
                                viewStart: panel.visibleStartMs
                                viewDuration: panel.visibleDurationMs
                                accent: panel.theme.accent
                            }
                        }
                        Repeater {
                            model: layerRow.clipIds
                            delegate: Item {
                                required property string modelData
                                objectName: "timelineClipItem_" + modelData
                                anchors.fill: parent
                                TimelineClip {
                                    clipData: layerRow.clipsById.get(parent.modelData) ?? layerRow.activeClip
                                    timeline: panel; gesture: clipDrag; list: layerList
                                    rowIndex: layerRow.index; rowY: layerRow.y
                                }
                            }
                        }
                    }
                }
                Column {
                    id: tracks
                    y: panel.layerRowHeight
                    width: parent.width - panel.trackRightMargin
                    Text {
                        objectName: "clipKeyframeOwner"
                        visible: layerRow.tracksOpen && layerRow.clips.length > 1
                        width: panel.layerColumnWidth
                        height: 25; leftPadding: 16
                        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight; textFormat: Text.PlainText
                        text: "片段 · " + layerRow.activeClip.name
                        color: panel.theme.muted
                    }
                    Repeater {
                        id: propertyTracks
                        model: {
                            if (!layerRow.tracksOpen) return []
                            const clip = layerRow.activeClip
                            if (clip.type === "null")
                                return [["position", "位置"], ["depth", "深度 Z"], ["rotation", "旋转"], ["uniformScale", "等比缩放"]]
                            if (clip.type === "camera")
                                return [["position", "位置"], ["depth", "深度 Z"], ["rotation", "旋转"], ["fov", "视场角"],
                                    ["focusDistance", "对焦距离"], ["focusRange", "清晰范围"], ["blur", "失焦模糊"],
                                    ["fogStart", "雾起始距离"], ["fogRange", "雾过渡范围"], ["fog", "雾强度"], ["fogColor", "雾颜色"]]
                            const rows = clip.type === "audio" ? [] : [["position", "位置"], ["rotation", "旋转"],
                                ["scale", "缩放（宽高）"], ["opacity", "不透明度"], ["depth", "深度 Z"]]
                            if (clip.type === "text") {
                                if (clip.autoTextBounds && !clip.propertyKeys.scale?.length) rows.splice(2, 1)
                                rows.push(["fontSize", "字号"])
                            }
                            if (clip.mediaHasAudio) rows.push(["volume", "音量"])
                            if (clip.hasEditableFill) rows.push(["fillColor", "填充颜色"])
                            if (clip.hasEditableStroke) rows.push(["strokeColor", "描边颜色"], ["strokeWidth", "描边粗细"])
                            if (clip.pathGuideId || clip.propertyKeys.pathProgress?.length)
                                rows.push(["pathProgress", "路径进度"])
                            if (clip.type === "path") rows.push(["drawProgress", "描线进度"])
                            for (const [index, effect] of clip.layerEffects.entries())
                                for (const field of effect.parameters)
                                    rows.push([field.property, (index + 1) + " " + effect.label + " · " + field.label])
                            return rows
                        }
                        KeyframeTrack {
                            required property var modelData
                            width: tracks.width
                            timeline: panel; clip: layerRow.activeClip
                            propertyName: modelData[0]; label: modelData[1]
                        }
                    }
                }
            }
            Text { anchors.centerIn: parent; visible: layerList.count === 0; text: "把素材拖到时间线"; color: panel.theme.muted }
        }
        TimelineNavigation {
            id: navigation
            timeline: panel
            Layout.fillWidth: true
            Layout.preferredHeight: 36
        }
    }
    LayerReorder {
        id: reorder
        x: layerList.x; y: layerList.y; width: panel.layerColumnWidth; height: layerList.height; z: 15
        list: layerList; controller: panel.controller; theme: panel.theme; headerHeight: panel.layerRowHeight
    }
    TimelineClipDrag {
        id: clipDrag
        x: panel.layerColumnWidth; y: layerList.y
        width: timelineDrop.width; height: layerList.height; z: 25
        list: layerList; timeline: panel
    }
    KeyframeSelection {
        id: keySelection
        x: panel.layerColumnWidth; y: layerList.y
        width: timelineDrop.width; height: layerList.height; z: 16
        list: layerList; timeline: panel
        enabled: panel.keyframeEditingEnabled && !renameDialog.visible && !easingDialog.visible && !keyValueDialog.visibleDialog
    }
    Rectangle {
        x: panel.layerColumnWidth + panel.xAtFrame(panel.controller.currentFrame, timelineDrop.width)
        y: panel.theme.panelHeaderHeight
        width: 1
        height: layerList.height
        z: 10
        visible: x >= panel.layerColumnWidth && x <= panel.width - panel.trackRightMargin
        color: panel.theme.playhead
    }
    DropArea {
        id: timelineDrop
        objectName: "timelineAssetDrop"
        anchors.fill: parent
        anchors.leftMargin: panel.layerColumnWidth
        anchors.rightMargin: panel.trackRightMargin
        anchors.bottomMargin: navigation.height
        clip: true
        z: 20
        keys: ["lumimotion-library-asset"]
        function frameForDrop(x) { return panel.keyFrameAt(panel.timeAt(x, width), width, 0, panel.controller.maxFrame) }
        onDropped: drop => {
            const point = mapToItem(clipDrag, drop.x, drop.y)
            const row = point.y >= 0 && point.y < clipDrag.height ? clipDrag.nearbyRows(point.y, false)[0] : undefined
            const frame = frameForDrop(drop.x)
            if ((row && panel.controller.addAssetToTrack(drop.source.assetId, frame, row.trackId))
                || panel.controller.addAssetToTimeline(drop.source.assetId, frame))
                drop.acceptProposedAction()
            else
                Qt.callLater(panel.mediaError)
        }
        Rectangle {
            x: panel.xAtFrame(timelineDrop.frameForDrop(timelineDrop.drag.x), timelineDrop.width)
            width: 2; height: parent.height
            color: panel.theme.accent
            visible: timelineDrop.containsDrag
        }
    }
    MouseArea {
        anchors.fill: parent
        z: 30
        acceptedButtons: Qt.NoButton
        onWheel: wheel => {
            const pixel = wheel.pixelDelta
            const precise = pixel.x !== 0 || pixel.y !== 0
            const delta = precise ? pixel : wheel.angleDelta
            const vertical = delta.y || delta.x
            if (wheel.modifiers & Qt.ControlModifier) {
                const anchor = (wheel.x - panel.layerColumnWidth) / Math.max(1, timelineDrop.width)
                panel.zoomBy(Math.pow(1.25, vertical / (precise ? 80 : 120)), anchor)
            } else if ((wheel.modifiers & Qt.ShiftModifier) || Math.abs(delta.x) > Math.abs(delta.y)) {
                const pixels = (delta.x || delta.y) * (precise ? 1 : 72 / 120)
                panel.setRange(panel.range.x - pixels / Math.max(1, timelineDrop.width) * panel.span, panel.span)
            } else if (!panel.trimmingClip) {
                layerList.contentY = panel.clampedContentY(layerList.contentY - vertical * (precise ? 1 : panel.layerRowHeight / 120))
            }
            if (clipDrag.active) clipDrag.updateTarget()
            wheel.accepted = true
        }
    }
}
