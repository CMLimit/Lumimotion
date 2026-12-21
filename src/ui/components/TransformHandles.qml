import QtQuick
import QtQuick.Controls

Item {
    id: handles
    required property var targetShape
    required property var canvasItem
    required property var controller
    required property real sceneScale
    required property real viewZoom
    x: targetShape.editBounds.x; y: targetShape.editBounds.y
    width: targetShape.editBounds.width; height: targetShape.editBounds.height
    z: 8
    Repeater {
        model: [{x: 0, y: 0}, {x: 1, y: 0}, {x: 1, y: 1}, {x: 0, y: 1}]
        delegate: Rectangle {
            required property var modelData
            objectName: "transformCorner"
            scale: 1 / handles.viewZoom
            width: 14; height: 14; x: modelData.x * handles.width - width / 2; y: modelData.y * handles.height - height / 2
            color: "#eafff8"; border.color: "#26786a"; radius: 1
            MouseArea {
                anchors.fill: parent; anchors.margins: -5
                cursorShape: modelData.x === modelData.y ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
                property point start
                property point originalPosition
                property real originalWidth
                property real originalHeight
                property real originalFontSize
                property point fontScaleAxis
                onPressed: mouse => {
                    start = mapToItem(handles.canvasItem, mouse.x, mouse.y)
                    originalPosition = handles.targetShape.localPosition
                    originalWidth = handles.targetShape.worldWidth; originalHeight = handles.targetShape.worldHeight
                    if (handles.targetShape.modelData.type === "text") {
                        if (handles.controller.playing) handles.controller.togglePlayback()
                        const shape = handles.targetShape
                        originalFontSize = shape.displayedFontSize
                        const pivot = shape.mapToItem(handles.canvasItem, shape.width * shape.modelData.anchorRelativeX,
                                                     shape.height * shape.modelData.anchorRelativeY)
                        const corner = handles.mapToItem(handles.canvasItem, modelData.x * handles.width, modelData.y * handles.height)
                        fontScaleAxis = Qt.point(corner.x - pivot.x, corner.y - pivot.y)
                    }
                }
                onPositionChanged: mouse => {
                    if (!pressed || handles.sceneScale <= 0) return
                    const p = mapToItem(handles.canvasItem, mouse.x, mouse.y)
                    if (handles.targetShape.modelData.type === "text") {
                        const axis = fontScaleAxis
                        const lengthSquared = axis.x * axis.x + axis.y * axis.y
                        if (lengthSquared > 0.01) {
                            const ratio = 1 + ((p.x - start.x) * axis.x + (p.y - start.y) * axis.y) / lengthSquared
                            handles.targetShape.previewFontSize = Math.max(1, Math.min(10000, originalFontSize * ratio))
                        }
                        return
                    }
                    const angle = (handles.targetShape.animatedRotation - handles.targetShape.cameraRoll) * Math.PI / 180
                    const cos = Math.cos(angle), sin = Math.sin(angle)
                    const dx = (p.x - start.x) / handles.sceneScale, dy = (p.y - start.y) / handles.sceneScale
                    const localX = cos * dx + sin * dy, localY = -sin * dx + cos * dy
                    const w = Math.max(0.1, Math.min(1000000, originalWidth + (modelData.x ? localX : -localX)))
                    const h = Math.max(0.1, Math.min(1000000, originalHeight + (modelData.y ? localY : -localY)))
                    const ax = handles.targetShape.modelData.anchorRelativeX, ay = handles.targetShape.modelData.anchorRelativeY
                    const oldX = (modelData.x ? 0 : originalWidth) - ax * originalWidth
                    const oldY = (modelData.y ? 0 : originalHeight) - ay * originalHeight
                    const newX = (modelData.x ? 0 : w) - ax * w
                    const newY = (modelData.y ? 0 : h) - ay * h
                    const shiftX = oldX - newX, shiftY = oldY - newY
                    handles.targetShape.previewWidth = w; handles.targetShape.previewHeight = h
                    handles.targetShape.previewDeltaX = cos * shiftX - sin * shiftY
                    handles.targetShape.previewDeltaY = sin * shiftX + cos * shiftY
                }
                onReleased: {
                    if (handles.targetShape.modelData.type === "text") {
                        const shape = handles.targetShape
                        if (shape.previewFontSize > 0)
                            handles.controller.editAnimatedProperty(shape.modelData.id, "fontSize", shape.previewFontSize)
                        shape.resetTransformPreview()
                        return
                    }
                    if (handles.targetShape.previewWidth <= 0) return
                    const id = handles.targetShape.modelData.id, w = handles.targetShape.previewWidth, h = handles.targetShape.previewHeight
                    const shift = handles.controller.layerDeltaFromCanvas(id, handles.targetShape.previewDeltaX, handles.targetShape.previewDeltaY, 1)
                    const x = originalPosition.x + shift.x, y = originalPosition.y + shift.y
                    handles.targetShape.resetTransformPreview()
                    handles.controller.setLayerGeometry(id, x, y, w, h)
                }
                onCanceled: handles.targetShape.resetTransformPreview()
            }
        }
    }
    Rectangle { x: parent.width / 2; y: -height; width: 1 / handles.viewZoom; height: 27 / handles.viewZoom; color: "#59b8a6" }
    Rectangle {
        id: rotateHandle; objectName: "rotationHandle"
        scale: 1 / handles.viewZoom
        x: parent.width / 2 - width / 2; y: -28 / handles.viewZoom - height / 2
        width: 20; height: 20; radius: 10; color: "#eafff8"; border.color: "#26786a"
        MouseArea {
            anchors.fill: parent; anchors.margins: -5; cursorShape: Qt.CrossCursor; hoverEnabled: true
            property point center
            property real startAngle
            property real originalRotation
            onPressed: mouse => {
                center = handles.targetShape.mapToItem(handles.canvasItem, handles.targetShape.width * handles.targetShape.modelData.anchorRelativeX, handles.targetShape.height * handles.targetShape.modelData.anchorRelativeY)
                const p = mapToItem(handles.canvasItem, mouse.x, mouse.y)
                startAngle = Math.atan2(p.y - center.y, p.x - center.x)
                originalRotation = handles.targetShape.animatedRotation
            }
            onPositionChanged: mouse => {
                if (!pressed) return
                const p = mapToItem(handles.canvasItem, mouse.x, mouse.y)
                let delta = Math.atan2(p.y - center.y, p.x - center.x) - startAngle
                if (delta > Math.PI) delta -= 2 * Math.PI
                if (delta < -Math.PI) delta += 2 * Math.PI
                handles.targetShape.previewRotation = originalRotation + delta * 180 / Math.PI
            }
            onReleased: {
                const id = handles.targetShape.modelData.id, value = handles.targetShape.previewRotation
                handles.targetShape.resetTransformPreview()
                if (Number.isFinite(value)) handles.controller.setLayerRotation(id, value)
            }
            onCanceled: handles.targetShape.resetTransformPreview()
            ToolTip.visible: containsMouse && !pressed; ToolTip.text: "拖动旋转"
        }
    }
}
