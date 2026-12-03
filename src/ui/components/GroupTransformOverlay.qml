import QtQuick
import QtQuick.Controls

Item {
    id: overlay
    required property var controller
    required property var group
    required property var canvasItem
    required property real viewZoom
    signal contextRequested(point position)
    anchors.fill: parent
    z: 9
    readonly property real unit: canvasItem.scaleFactor
    readonly property var bounds: {
        const revision = controller.projectRevision, time = controller.previewTimeMs
        return visible && group ? controller.groupGizmo(group.id) : ({})
    }
    property point startPointer
    property point startPivot
    property point startWorld
    property real startScale
    property real startAngle
    property real projectionScale
    property string editingId: ""
    function begin(point) {
        if (!group || group.locked || !bounds.width) return
        editingId = group.id
        startPointer = point
        startPivot = Qt.point(bounds.pivotX * unit, bounds.pivotY * unit)
        startWorld = Qt.point(bounds.worldX, bounds.worldY)
        startScale = bounds.groupScale
        startAngle = bounds.groupAngle
        projectionScale = bounds.projectionScale
        controller.beginContinuousEdit()
    }
    function update(point, mode) {
        if (!editingId || !group || group.id !== editingId) return
        let x = startWorld.x, y = startWorld.y, scale = startScale, angle = startAngle
        if (mode === "move") {
            const d = controller.worldDeltaFromCanvas((point.x - startPointer.x) / unit,
                                                       (point.y - startPointer.y) / unit, projectionScale)
            x += d.x; y += d.y
        } else {
            const dx = point.x - startPivot.x, dy = point.y - startPivot.y
            const ox = startPointer.x - startPivot.x, oy = startPointer.y - startPivot.y
            if (mode === "scale")
                scale = Math.max(0.001, Math.min(1000, scale * Math.hypot(dx, dy) / Math.max(1, Math.hypot(ox, oy))))
            else
                angle += (Math.atan2(dy, dx) - Math.atan2(oy, ox)) * 180 / Math.PI
        }
        controller.setGroupTransform(editingId, x, y, scale, angle)
    }
    function finish() {
        if (editingId.length) controller.endContinuousEdit()
        editingId = ""
    }
    onVisibleChanged: if (!visible) finish()
    component Gesture: MouseArea {
        required property string mode
        preventStealing: true
        enabled: !!overlay.group && !overlay.group.locked
        onPressed: mouse => overlay.begin(mapToItem(overlay.canvasItem, mouse.x, mouse.y))
        onPositionChanged: mouse => {
            if (pressed) overlay.update(mapToItem(overlay.canvasItem, mouse.x, mouse.y), mode)
        }
        onReleased: overlay.finish()
        onCanceled: overlay.finish()
    }
    Rectangle {
        id: outline
        visible: overlay.bounds.width !== undefined
        x: (overlay.bounds.left ?? 0) * overlay.unit
        y: (overlay.bounds.top ?? 0) * overlay.unit
        width: (overlay.bounds.width ?? 0) * overlay.unit
        height: (overlay.bounds.height ?? 0) * overlay.unit
        color: "transparent"; border.color: "#56bfa8"
        Gesture { objectName: "groupMove"; anchors.fill: parent; mode: "move"; cursorShape: Qt.SizeAllCursor }
        MouseArea {
            anchors.fill: parent; acceptedButtons: Qt.RightButton
            onClicked: mouse => overlay.contextRequested(mapToItem(Overlay.overlay, mouse.x, mouse.y))
        }
        Repeater {
            model: 4
            Rectangle {
                required property int index
                scale: 1 / overlay.viewZoom
                x: (index % 2 ? outline.width : 0) - width / 2
                y: (index > 1 ? outline.height : 0) - height / 2
                width: 14; height: 14; radius: 2; color: "#eafff8"; border.color: "#26786a"
                Gesture {
                    objectName: "groupScaleCorner"
                    anchors.fill: parent; anchors.margins: -3; mode: "scale"
                    cursorShape: parent.index === 0 || parent.index === 3 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                }
            }
        }
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter; y: -height; width: 1 / overlay.viewZoom; height: 24 / overlay.viewZoom; color: "#56bfa8" }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: -25 / overlay.viewZoom - height / 2
            scale: 1 / overlay.viewZoom
            width: 18; height: 18; radius: 9; color: "#eafff8"; border.color: "#26786a"
            Gesture { objectName: "groupRotate"; anchors.fill: parent; anchors.margins: -3; mode: "rotate"; cursorShape: Qt.CrossCursor }
        }
    }
}
