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
    property var points: [0.25, 0.25, 0.75, 0.75]
    property bool edited: false
    property string incoming: "linear"
    readonly property string curve: edited ? "bezier:" + points.map(value => value.toFixed(4)).join(",") : incoming
    title: "编辑缓动曲线"
    modal: true; width: 410
    parent: Overlay.overlay; anchors.centerIn: parent

    function edit(layer, property, targetFrame, time) {
        const easing = controller.propertyKeyEasing(layer, property, targetFrame, time)
        if (!easing) return
        layerId = layer
        propertyName = property
        frame = targetFrame
        exactTime = time
        incoming = easing
        edited = false
        if (easing.startsWith("bezier:")) points = easing.slice(7).split(",").map(Number)
        else if (easing === "ease-in") points = [1 / 3, 0, 2 / 3, 1 / 3]
        else if (easing === "ease-out") points = [1 / 3, 2 / 3, 2 / 3, 1]
        else if (easing === "ease-in-out") points = [0.42, 0, 0.58, 1]
        else points = [0.25, 0.25, 0.75, 0.75]
        open()
    }

    contentItem: ColumnLayout {
        spacing: 10
        Text {
            text: "拖动手柄调整到该关键帧的速度"
            color: dialog.theme.foreground
        }
        Rectangle {
            id: graph
            Layout.fillWidth: true; Layout.preferredHeight: 230
            radius: 5; color: dialog.theme.panelDeep
            property int inset: 20
            function px(x) { return inset + x * (width - 2 * inset) }
            function py(y) { return height - inset - y * (height - 2 * inset) }
            Canvas {
                id: plot
                anchors.fill: parent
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
                    const p = dialog.points
                    ctx.beginPath()
                    ctx.moveTo(graph.px(0), graph.py(0)); ctx.lineTo(graph.px(p[0]), graph.py(p[1]))
                    ctx.moveTo(graph.px(1), graph.py(1)); ctx.lineTo(graph.px(p[2]), graph.py(p[3]))
                    ctx.stroke()
                    ctx.strokeStyle = dialog.theme.accent
                    ctx.lineWidth = 2
                    ctx.beginPath()
                    ctx.moveTo(graph.px(0), graph.py(0))
                    for (let i = 1; i <= 80; ++i)
                        ctx.lineTo(graph.px(i / 80), graph.py(dialog.controller.easingProgress(dialog.curve, i / 80)))
                    ctx.stroke()
                    ctx.lineWidth = 1
                }
                Connections {
                    target: dialog
                    function onCurveChanged() { plot.requestPaint() }
                    function onPointsChanged() { plot.requestPaint() }
                }
            }
            Rectangle {
                width: 10; height: 10; radius: 5
                x: graph.px(progress.value) - width / 2
                y: graph.py(dialog.controller.easingProgress(dialog.curve, progress.value)) - height / 2
                color: dialog.theme.playhead
            }
            Repeater {
                model: 2
                Rectangle {
                    id: handle
                    required property int index
                    objectName: "easingHandle" + index
                    x: graph.px(dialog.points[index * 2]) - width / 2
                    y: graph.py(dialog.points[index * 2 + 1]) - height / 2
                    width: 18; height: 18; radius: 9
                    color: dialog.theme.accent; border.color: dialog.theme.panelDeep
                    MouseArea {
                        anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.SizeAllCursor
                        onPositionChanged: mouse => {
                            if (!pressed) return
                            const p = mapToItem(graph, mouse.x, mouse.y)
                            const values = dialog.points.slice()
                            values[handle.index * 2] = Math.max(0, Math.min(1, (p.x - graph.inset) / (graph.width - 2 * graph.inset)))
                            values[handle.index * 2 + 1] = Math.max(0, Math.min(1, (graph.height - graph.inset - p.y) / (graph.height - 2 * graph.inset)))
                            dialog.points = values
                            dialog.edited = true
                        }
                    }
                }
            }
        }
        Slider { id: progress; from: 0; to: 1; value: 0.5; Layout.fillWidth: true; Accessible.name: "预览曲线进度" }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton { theme: dialog.theme; text: "取消"; onClicked: dialog.close() }
            ActionButton {
                theme: dialog.theme; text: "应用"; primary: true
                onClicked: {
                    if (dialog.controller.setPropertyKeyEasing(dialog.layerId, dialog.propertyName, dialog.frame, dialog.curve, dialog.exactTime))
                        dialog.close()
                }
            }
        }
    }
}
