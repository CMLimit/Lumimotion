import QtQuick
import QtQuick.Controls
import LumiMotion.Native 1.0

Item {
    id: viewport
    objectName: "canvasViewport"
    required property size projectSize
    required property bool exporting
    required property real captureScale
    required property var theme
    property bool spaceShortcutEnabled: true
    signal playbackToggleRequested()
    default property alias composition: scene.data

    readonly property real fitScale: Math.max(0.001, Math.min(
        (view.width - 72) / projectSize.width, (view.height - 72) / projectSize.height))
    readonly property real minZoom: 0.125
    readonly property real maxZoom: 16
    readonly property real scrollbarWidth: 14
    readonly property point panLimit: Qt.point(
        travel(view.width, projectSize.width), travel(view.height, projectSize.height))
    property real zoom: 1
    property point offset: Qt.point(0, 0)
    clip: true

    function travel(viewExtent, projectExtent) {
        const overflow = Math.max(0, projectExtent * fitScale * zoom - viewExtent)
        // Leave room to pan even when the whole canvas fits, and to reach beyond its edges.
        return overflow / 2 + Math.min(72, viewExtent / 4)
    }
    function panTo(x, y) {
        offset = Qt.point(Math.max(-panLimit.x, Math.min(panLimit.x, x)),
                          Math.max(-panLimit.y, Math.min(panLimit.y, y)))
    }
    onPanLimitChanged: panTo(offset.x, offset.y)

    function fit() {
        zoom = 1
        offset = Qt.point(0, 0)
    }
    function zoomBy(steps, point) {
        const next = Math.max(minZoom, Math.min(maxZoom, zoom * Math.pow(1.25, steps)))
        if (next === zoom) return
        const anchor = point || Qt.point(view.width / 2, view.height / 2)
        const ratio = next / zoom
        const x = offset.x + (anchor.x - view.width / 2 - offset.x) * (1 - ratio)
        const y = offset.y + (anchor.y - view.height / 2 - offset.y) * (1 - ratio)
        zoom = next
        panTo(x, y)
    }

    component ViewScrollBar: ScrollBar {
        id: bar
        readonly property real range: horizontal ? viewport.panLimit.x : viewport.panLimit.y
        readonly property real viewportExtent: Math.max(1, horizontal ? view.width : view.height)
        readonly property real totalExtent: viewportExtent + 2 * range
        visible: !viewport.exporting
        size: viewportExtent / totalExtent
        minimumSize: Math.min(1, 24 / Math.max(1, horizontal ? availableWidth : availableHeight))
        padding: 3
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        policy: ScrollBar.AlwaysOn
        Binding on position {
            when: !bar.pressed
            restoreMode: Binding.RestoreNone
            value: (bar.range - (bar.horizontal ? viewport.offset.x : viewport.offset.y)) / bar.totalExtent
        }
        onPositionChanged: {
            if (!pressed) return
            const shift = range - position * totalExtent
            if (horizontal) viewport.panTo(shift, viewport.offset.y)
            else viewport.panTo(viewport.offset.x, shift)
        }
        background: Rectangle { color: viewport.theme.panelDeep }
        contentItem: Rectangle {
            radius: 4
            color: bar.pressed ? viewport.theme.accent
                : bar.hovered ? viewport.theme.muted : viewport.theme.disabled
        }
    }

    data: [
        Item {
            id: view
            anchors.fill: viewport
            anchors.rightMargin: viewport.scrollbarWidth
            anchors.bottomMargin: viewport.scrollbarWidth
            clip: true
            Item {
                id: scene
                x: viewport.offset.x
                y: viewport.offset.y
                width: view.width
                height: view.height
                // Export grabs the inner canvas at its own resolution.
                scale: viewport.zoom * (viewport.exporting ? viewport.fitScale / viewport.captureScale : 1)
            }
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
                onPanBy: delta => viewport.panTo(viewport.offset.x + delta.x, viewport.offset.y + delta.y)
                onZoomAt: (position, steps) => viewport.zoomBy(steps, position)
            }
        },
        ViewScrollBar {
            objectName: "canvasHorizontalScroll"
            Accessible.name: "横向滚动预览"
            orientation: Qt.Horizontal
            anchors.left: viewport.left; anchors.right: view.right; anchors.bottom: viewport.bottom
            height: viewport.scrollbarWidth
        },
        ViewScrollBar {
            objectName: "canvasVerticalScroll"
            Accessible.name: "纵向滚动预览"
            orientation: Qt.Vertical
            anchors.top: viewport.top; anchors.bottom: view.bottom; anchors.right: viewport.right
            width: viewport.scrollbarWidth
        },
        Rectangle {
            anchors.right: viewport.right; anchors.bottom: viewport.bottom
            width: viewport.scrollbarWidth; height: width
            visible: !viewport.exporting
            color: viewport.theme.panelDeep
        }
    ]
}
