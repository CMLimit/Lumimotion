import QtQuick

Item {
    id: reorder
    required property ListView list
    required property var controller
    required property var theme
    required property int headerHeight
    property bool active: false
    property point pointer
    property string targetId: ""
    property bool after: false
    property real lineY: 0
    readonly property bool inBounds: pointer.x >= 0 && pointer.x < width
                                     && pointer.y >= 0 && pointer.y < height
    readonly property int edge: 28
    clip: true

    function begin(index, trackId, alreadySelected, position) {
        if (!alreadySelected) controller.selectTrackRow(trackId, false, false)
        const selected = controller.selectedIds
        if (controller.layers.some(layer => layer.locked && selected.includes(layer.id))) return
        // ListView keeps the current delegate alive while the viewport scrolls.
        list.currentIndex = index
        active = true
        move(position)
    }
    function move(position) {
        pointer = position
        updateTarget()
    }
    function updateTarget() {
        targetId = ""
        if (!active || !inBounds || !list.count) return
        const p = list.contentItem.mapFromItem(reorder, pointer.x, pointer.y)
        let row = list.itemAt(p.x, p.y)
        if (!row) {
            const last = list.itemAtIndex(list.count - 1)
            if (!last || p.y < last.y + last.height) return
            row = last
        }
        if (row.selected || controller.selectedIds.includes(row.modelData.groupId)) return
        after = p.y >= row.y + headerHeight / 2
        lineY = row.mapToItem(reorder, 0, after ? row.height : 0).y
        targetId = row.modelData.id
    }
    function cancel() {
        if (!active) return
        active = false
        targetId = ""
        list.currentIndex = -1
    }
    function finish(position) {
        if (!active) return
        move(position)
        const id = targetId, placeAfter = after
        cancel()
        if (id) controller.reorderSelectedTimelineRows(id, placeAfter)
    }
    Timer {
        interval: 20; repeat: true
        running: reorder.active && reorder.inBounds
                 && (reorder.pointer.y < reorder.edge || reorder.pointer.y > reorder.height - reorder.edge)
        onTriggered: {
            const y = reorder.pointer.y
            const overlap = y < reorder.edge ? y - reorder.edge : y - (reorder.height - reorder.edge)
            const limit = list.originY + Math.max(0, list.contentHeight - list.height)
            list.contentY = Math.max(list.originY, Math.min(limit, list.contentY + overlap * 0.55))
            reorder.updateTarget()
        }
    }
    Connections {
        target: list.model
        function onModelAboutToBeReset() { reorder.cancel() }
    }
    Shortcut { sequence: "Escape"; enabled: reorder.active; onActivated: reorder.cancel() }
    Rectangle {
        objectName: "layerInsertionLine"
        visible: reorder.active && !!reorder.targetId
        x: 5; width: parent.width - 10; height: 3; radius: 1
        y: Math.max(0, Math.min(parent.height - height, reorder.lineY - height / 2))
        color: reorder.theme.accent
    }
}
