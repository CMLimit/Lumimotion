import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

StyledDialog {
    id: dialog
    required property var controller
    property string layerId: ""
    property string propertyName: ""
    property int frame: 0
    property real exactTime: -1
    property string curve: "linear"
    property int selectedNode: -1
    readonly property bool custom: curve.startsWith("bezier:") || curve.startsWith("bezier-chain:")
    readonly property var segments: controller.easingBezierSegments(curve)
    readonly property bool hasInternalSelection: selectedNode > 0 && selectedNode < segments.length
    readonly property var presets: [{ id: "custom", label: "自定义贝塞尔" }].concat(controller.easingPresets())
    title: "编辑缓动曲线"
    modal: true; focus: true
    width: Math.min(760, Math.max(320, parent.width - 40))
    parent: Overlay.overlay; anchors.centerIn: parent

    function edit(layer, property, targetFrame, time = -1) {
        const easing = controller.propertyKeyEasing(layer, property, targetFrame, time)
        if (!easing) return
        layerId = layer
        propertyName = property
        frame = targetFrame
        exactTime = time
        selectCurve(easing)
        progress.value = 0.5
        open()
    }

    function selectCurve(easing) {
        if (!easing) return
        selectedNode = -1
        curve = easing
    }

    function anchor(index) {
        const previous = index > 0 ? segments[index - 1] : null
        return previous ? Qt.point(previous[4], previous[5]) : Qt.point(0, 0)
    }

    function updateSegments(values) {
        const easing = controller.encodeBezierEasing(values)
        if (easing) curve = easing
    }

    function addNode(time) {
        const easing = controller.editableBezierEasing(curve, time)
        if (easing) curve = easing
        const index = segments.findIndex(segment => Math.abs(segment[4] - time) < 0.003)
        if (index >= 0) selectedNode = index + 1
    }

    function removeNode() {
        if (!hasInternalSelection) return
        const values = segments.slice()
        const left = values[selectedNode - 1], right = values[selectedNode]
        values.splice(selectedNode - 1, 2, [left[0], left[1], right[2], right[3], right[4], right[5]])
        selectedNode = -1
        updateSegments(values)
    }

    function limit(value, low, high) { return Math.max(low, Math.min(high, value)) }
    function clampHandles(segment, startX) {
        segment[0] = limit(segment[0], startX, segment[4])
        segment[2] = limit(segment[2], startX, segment[4])
    }

    function moveNode(index, point) {
        if (index <= 0 || index >= segments.length) return
        const start = anchor(index - 1).x
        const left = segments[index - 1].slice(), right = segments[index].slice()
        const gap = Math.min(0.003, (right[4] - start) / 3)
        const x = limit(point.x, start + gap, right[4] - gap)
        const dx = x - left[4], dy = point.y - left[5]
        left[2] += dx
        left[3] = limit(left[3] + dy, -1, 2)
        right[0] += dx
        right[1] = limit(right[1] + dy, -1, 2)
        left[4] = x
        left[5] = point.y
        clampHandles(left, start)
        clampHandles(right, x)
        const values = segments.slice()
        values.splice(index - 1, 2, left, right)
        updateSegments(values)
    }

    function moveHandle(index, field, point) {
        const edited = segments[index].slice()
        edited[field] = point.x
        edited[field + 1] = point.y
        clampHandles(edited, anchor(index).x)
        const values = segments.slice()
        values[index] = edited
        updateSegments(values)
    }

    contentItem: ColumnLayout {
        spacing: 10
        Text {
            text: "曲线作用于上一关键帧到此关键帧的区间"
            color: dialog.theme.foreground
        }
        ComboBox {
            objectName: "easingPreset"
            Layout.fillWidth: true
            model: dialog.presets; textRole: "label"; valueRole: "id"
            currentIndex: dialog.presets.findIndex(preset => preset.id === (dialog.custom ? "custom" : dialog.curve))
            Accessible.name: "缓动曲线预设"
            onActivated: index => {
                const preset = dialog.presets[index].id
                if (preset === "custom" && !dialog.custom) dialog.selectCurve(dialog.controller.editableBezierEasing(dialog.curve, -1))
                else if (preset !== "custom") dialog.selectCurve(preset)
            }
        }
        Rectangle {
            id: graph
            objectName: "easingGraph"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(dialog.custom ? 510 : 390, Math.max(150, dialog.parent.height - 215))
            clip: true
            radius: 5; color: dialog.theme.panelDeep
            property int inset: 20
            readonly property real extra: {
                if (!dialog.segments.length) return /^(elastic|back)-/.test(dialog.curve) ? 0.5 : 0
                let margin = 0.5
                for (const row of dialog.segments) {
                    for (const y of [row[1], row[3], row[5]])
                        margin = Math.max(margin, -y, y - 1)
                }
                return margin
            }
            function px(x) { return inset + x * (width - 2 * inset) }
            function py(y) { return height - inset - (y + extra) / (1 + 2 * extra) * (height - 2 * inset) }
            function normalized(p) {
                const x = (p.x - inset) / (width - 2 * inset)
                const y = ((height - inset - p.y) / (height - 2 * inset)) * (1 + 2 * extra) - extra
                return Qt.point(dialog.limit(x, 0, 1), dialog.limit(y, -extra, 1 + extra))
            }
            function handlesFor(node) { return dialog.selectedNode < 0 ? dialog.segments.length === 1 : dialog.selectedNode === node }
            Canvas {
                id: plot
                anchors.fill: parent
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.strokeStyle = dialog.theme.stroke
                    for (let i = 0; i <= 4; ++i) {
                        const f = i / 4
                        ctx.beginPath()
                        ctx.moveTo(graph.px(f), graph.py(0)); ctx.lineTo(graph.px(f), graph.py(1))
                        ctx.moveTo(graph.px(0), graph.py(f)); ctx.lineTo(graph.px(1), graph.py(f))
                        ctx.stroke()
                    }
                    ctx.beginPath()
                    for (let i = 0; i < dialog.segments.length; ++i) {
                        const row = dialog.segments[i]
                        if (graph.handlesFor(i)) {
                            const start = dialog.anchor(i)
                            ctx.moveTo(graph.px(start.x), graph.py(start.y)); ctx.lineTo(graph.px(row[0]), graph.py(row[1]))
                        }
                        if (graph.handlesFor(i + 1)) {
                            ctx.moveTo(graph.px(row[4]), graph.py(row[5])); ctx.lineTo(graph.px(row[2]), graph.py(row[3]))
                        }
                    }
                    ctx.stroke()
                    ctx.strokeStyle = dialog.theme.accent
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    ctx.moveTo(graph.px(0), graph.py(0))
                    if (dialog.segments.length) {
                        for (const row of dialog.segments)
                            ctx.bezierCurveTo(graph.px(row[0]), graph.py(row[1]), graph.px(row[2]), graph.py(row[3]), graph.px(row[4]), graph.py(row[5]))
                    } else {
                        for (let i = 1; i <= 100; ++i)
                            ctx.lineTo(graph.px(i / 100), graph.py(dialog.controller.easingProgress(dialog.curve, i / 100)))
                    }
                    ctx.stroke()
                    ctx.lineWidth = 1
                }
                Connections {
                    target: dialog
                    function onCurveChanged() { plot.requestPaint() }
                    function onSelectedNodeChanged() { plot.requestPaint() }
                }
            }
            Rectangle {
                width: 10; height: 10; radius: 5
                x: graph.px(progress.value) - width / 2
                y: graph.py(dialog.controller.easingProgress(dialog.curve, progress.value)) - height / 2
                color: dialog.theme.playhead
            }
            MouseArea {
                anchors.fill: parent
                onDoubleClicked: mouse => dialog.addNode(graph.normalized(Qt.point(mouse.x, mouse.y)).x)
            }
            Repeater {
                model: dialog.segments.length * 2
                Rectangle {
                    id: handle
                    required property int index
                    readonly property int segmentIndex: Math.floor(index / 2)
                    readonly property int field: (index % 2) * 2
                    readonly property var segment: dialog.segments[segmentIndex] ?? [0, 0, 1, 1, 1, 1]
                    objectName: "easingHandle" + index
                    visible: graph.handlesFor(segmentIndex + index % 2)
                    x: graph.px(segment[field]) - width / 2
                    y: graph.py(segment[field + 1]) - height / 2
                    width: 12; height: 12; radius: 6
                    color: dialog.theme.panelDeep; border.color: dialog.theme.accent; border.width: 2
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.SizeAllCursor
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            dialog.moveHandle(handle.segmentIndex, handle.field, graph.normalized(mapToItem(graph, mouse.x, mouse.y)))
                        }
                    }
                }
            }
            Repeater {
                model: dialog.segments.length ? dialog.segments.length + 1 : 0
                Rectangle {
                    id: node
                    required property int index
                    readonly property bool endpoint: index === 0 || index === dialog.segments.length
                    readonly property point anchorPoint: dialog.anchor(index)
                    objectName: "easingNode" + index
                    x: graph.px(anchorPoint.x) - width / 2
                    y: graph.py(anchorPoint.y) - height / 2
                    width: 13; height: 13; radius: 2; rotation: 45
                    color: dialog.selectedNode === index ? dialog.theme.playhead : dialog.theme.accent
                    border.color: dialog.theme.panelDeep; antialiasing: true
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -2
                        cursorShape: node.endpoint ? Qt.PointingHandCursor : Qt.SizeAllCursor
                        onPressed: dialog.selectedNode = node.index
                        onPositionChanged: mouse => {
                            if (pressed && !node.endpoint)
                                dialog.moveNode(node.index, graph.normalized(mapToItem(graph, mouse.x, mouse.y)))
                        }
                    }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Slider { id: progress; from: 0; to: 1; value: 0.5; Layout.fillWidth: true; Accessible.name: "预览曲线进度" }
            ActionButton {
                objectName: "addEasingNode"
                theme: dialog.theme; text: "添加节点"
                enabled: progress.value > 0.003 && progress.value < 0.997 && dialog.segments.length < 32
                onClicked: dialog.addNode(progress.value)
                ToolTip.visible: hovered; ToolTip.text: "在预览进度处添加节点，也可双击图表选取时间"
            }
            ActionButton {
                objectName: "removeEasingNode"
                theme: dialog.theme; text: "删除节点"; enabled: dialog.hasInternalSelection
                onClicked: dialog.removeNode()
            }
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton { theme: dialog.theme; text: "取消"; onClicked: dialog.close() }
            ActionButton {
                objectName: "applyEasingCurve"
                theme: dialog.theme; text: "应用"; primary: true
                onClicked: {
                    if (dialog.controller.setPropertyKeyEasing(dialog.layerId, dialog.propertyName, dialog.frame, dialog.curve, dialog.exactTime))
                        dialog.close()
                }
            }
        }
    }
}
