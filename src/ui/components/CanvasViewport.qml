import QtQuick
import QtQuick.Controls
import LumiMotion.Native 1.0

Item {
    id: viewport
    objectName: "canvasViewport"
    required property size projectSize
    required property bool exporting
    required property real captureScale
    property bool spaceShortcutEnabled: true
    signal playbackToggleRequested()
    default property alias composition: scene.data

    readonly property real fitScale: Math.max(0.001, Math.min(
        (width - 72) / projectSize.width, (height - 72) / projectSize.height))
    readonly property real minZoom: 0.125
    readonly property real maxZoom: 16
    property real zoom: 1
    property point offset: Qt.point(0, 0)
    clip: true

    function fit() {
        zoom = 1
        offset = Qt.point(0, 0)
    }
    function zoomBy(steps, point) {
        const next = Math.max(minZoom, Math.min(maxZoom, zoom * Math.pow(1.25, steps)))
        if (next === zoom) return
        const anchor = point || Qt.point(width / 2, height / 2)
        const ratio = next / zoom
        offset = Qt.point(offset.x + (anchor.x - width / 2 - offset.x) * (1 - ratio),
                          offset.y + (anchor.y - height / 2 - offset.y) * (1 - ratio))
        zoom = next
    }

    data: [
        Item {
            id: scene
            x: viewport.offset.x
            y: viewport.offset.y
            width: viewport.width
            height: viewport.height
            // Export grabs the inner canvas at its own resolution.
            scale: viewport.zoom * (viewport.exporting ? viewport.fitScale / viewport.captureScale : 1)
        },
        CanvasNavigationInput {
            anchors.fill: parent
            enabled: !viewport.exporting
            spaceEnabled: {
                if (!viewport.spaceShortcutEnabled) return false
                const focus = viewport.Window.window?.activeFocusItem
                if (focus instanceof TextInput || focus instanceof TextEdit) return false
                for (let item = focus; item; item = item.parent)
                    if (item === viewport.Overlay.overlay) return false
                return true
            }
            onSpaceTapped: viewport.playbackToggleRequested()
            onPanBy: delta => viewport.offset = Qt.point(viewport.offset.x + delta.x, viewport.offset.y + delta.y)
            onZoomAt: (position, steps) => viewport.zoomBy(steps, position)
        }
    ]
}
