import QtQuick

Item {
    id: overlay
    required property var controller
    required property string tool
    required property real canvasScale
    required property var selection
    property real viewZoom: 1
    readonly property real screenScale: canvasScale * viewZoom
    signal sampleRequested(real x, real y)
    signal textRequested(real x, real y)
    property var nodes: []
    property point pointer: Qt.point(0, 0)
    property point dragStart: Qt.point(0, 0)
    property bool shapeDragging: false
    property bool nodeDragging: false
    property bool closedOnPress: false
    property bool erasing: false
    property string erasingLayer: ""
    property point lastErasePoint
    readonly property bool polygonMode: tool === "freePolygon"
    readonly property bool penMode: tool === "pen"
    readonly property bool shapeMode: ["rectangle", "ellipse", "polygon", "triangle", "line"].indexOf(tool) >= 0
    readonly property bool brushMode: tool === "brush"
    readonly property bool textMode: tool === "text"
    readonly property bool eyedropperMode: tool === "eyedropper"
    readonly property bool eraserMode: tool === "eraser"
    readonly property bool localEraserMode: tool === "localEraser"
    visible: polygonMode || penMode || shapeMode || brushMode || textMode || eyedropperMode || eraserMode || localEraserMode
    z: 100
    objectName: "drawingOverlay"
    function endEraser() {
        if (erasing) controller.endContinuousEdit()
        erasing = false
        erasingLayer = ""
    }
    function eraseTo(position) {
        if (localEraserMode)
            controller.eraseBrushSegment(erasingLayer, lastErasePoint, position, controller.brushWidth / 2, selection)
        else
            controller.eraseBrushAt(position.x, position.y, controller.brushWidth / 2)
        lastErasePoint = position
    }
    function clearDraft() {
        endEraser()
        nodes = []; shapeDragging = false; nodeDragging = false; closedOnPress = false
        preview.requestPaint()
    }
    onToolChanged: clearDraft()
    Component.onDestruction: endEraser()
    Connections {
        target: overlay.controller
        function onProjectReplaced() { overlay.clearDraft() }
    }
    // Keep the draft in composition coordinates while the view changes size.
    function canvasPoint(x, y) { return Qt.point(x / canvasScale, y / canvasScale) }
    function constrainedPoint(origin, point, square) {
        const dx = point.x - origin.x, dy = point.y - origin.y
        if (square) {
            const side = Math.max(Math.abs(dx), Math.abs(dy))
            return Qt.point(origin.x + (dx < 0 ? -side : side), origin.y + (dy < 0 ? -side : side))
        }
        const step = Math.PI / 4, angle = Math.round(Math.atan2(dy, dx) / step) * step
        const length = dx * Math.cos(angle) + dy * Math.sin(angle)
        return Qt.point(origin.x + length * Math.cos(angle), origin.y + length * Math.sin(angle))
    }
    function shapePoint(point, modifiers) {
        return (modifiers & Qt.ShiftModifier) ? constrainedPoint(dragStart, point, tool !== "line") : point
    }
    function nextNode(point, modifiers) {
        return nodes.length && (modifiers & Qt.ShiftModifier) && (penMode || polygonMode)
            ? constrainedPoint(nodes[nodes.length - 1], point, false) : point
    }
    function world(p) { return controller.worldFromCanvas(p.x, p.y) }
    function nearStart(p) { return nodes.length >= 3 && Math.hypot(p.x - nodes[0].x, p.y - nodes[0].y) * screenScale <= 11 }
    function finish(closed) {
        if (nodes.length < (closed ? 3 : 2)) return false
        const result = []
        for (let i = 0; i < nodes.length; ++i) {
            const node = nodes[i], p = world(node), a = world({x: node.x + node.inX, y: node.y + node.inY}), b = world({x: node.x + node.outX, y: node.y + node.outY})
            if (p.x === undefined || a.x === undefined || b.x === undefined) return false
            result.push({x: p.x, y: p.y, inX: a.x - p.x, inY: a.y - p.y, outX: b.x - p.x, outY: b.y - p.y})
        }
        const created = brushMode ? controller.createClippedBrushStroke(result, selection) : controller.createPath(result, closed)
        if (created) { nodes = []; preview.requestPaint(); return true }
        return false
    }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) { clearDraft(); event.accepted = true }
        else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) { if (polygonMode) finish(true); else if (penMode) finish(false); event.accepted = true }
        else if ((event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) && nodes.length) { const p = nodes.slice(); p.pop(); nodes = p; preview.requestPaint(); event.accepted = true }
    }
    VectorArtwork {
        visible: overlay.shapeDragging && (overlay.tool === "triangle" || overlay.tool === "polygon")
        x: Math.min(overlay.dragStart.x, overlay.pointer.x) * overlay.canvasScale
        y: Math.min(overlay.dragStart.y, overlay.pointer.y) * overlay.canvasScale
        width: visible ? Math.abs(overlay.pointer.x - overlay.dragStart.x) * overlay.canvasScale : 0
        height: visible ? Math.abs(overlay.pointer.y - overlay.dragStart.y) * overlay.canvasScale : 0
        type: "polygon"; sides: overlay.tool === "triangle" ? 3 : 5
        fill: "transparent"; selected: false; stroke: "#237f70"; strokeWidth: 1.5 / overlay.viewZoom
    }
    Rectangle {
        visible: overlay.localEraserMode && pointerArea.containsMouse
        width: overlay.controller.brushWidth * overlay.canvasScale; height: width; radius: width / 2
        x: overlay.pointer.x * overlay.canvasScale - radius; y: overlay.pointer.y * overlay.canvasScale - radius
        color: "transparent"; border.color: "#237f70"
    }
    Canvas {
        id: preview; anchors.fill: parent
        Connections {
            target: overlay
            function onScreenScaleChanged() { preview.requestPaint() }
        }
        onPaint: {
            const c = getContext("2d")
            c.resetTransform(); c.clearRect(0, 0, width, height); c.scale(overlay.canvasScale, overlay.canvasScale)
            c.strokeStyle = overlay.brushMode ? overlay.controller.drawingColor : "#237f70"
            c.lineWidth = overlay.brushMode ? Math.max(1 / overlay.screenScale, overlay.controller.brushWidth) : 1.5 / overlay.screenScale
            c.lineCap = "round"; c.lineJoin = "round"
            if (overlay.shapeDragging && overlay.tool !== "triangle" && overlay.tool !== "polygon") {
                const x = Math.min(overlay.dragStart.x, overlay.pointer.x), y = Math.min(overlay.dragStart.y, overlay.pointer.y)
                const w = Math.abs(overlay.pointer.x - overlay.dragStart.x), h = Math.abs(overlay.pointer.y - overlay.dragStart.y)
                c.beginPath()
                if (overlay.tool === "ellipse") c.ellipse(x, y, w, h)
                else if (overlay.tool === "line") { c.moveTo(overlay.dragStart.x, overlay.dragStart.y); c.lineTo(overlay.pointer.x, overlay.pointer.y) }
                else c.rect(x, y, w, h)
                c.stroke()
            }
            if (!overlay.nodes.length) return
            c.save()
            if (overlay.brushMode && overlay.selection.length >= 3) {
                c.beginPath()
                c.moveTo(overlay.selection[0].x, overlay.selection[0].y)
                for (let i = 1; i < overlay.selection.length; ++i)
                    c.lineTo(overlay.selection[i].x, overlay.selection[i].y)
                c.closePath()
                c.clip()
            }
            c.beginPath(); c.moveTo(overlay.nodes[0].x, overlay.nodes[0].y)
            for (let i = 1; i < overlay.nodes.length; ++i) {
                const a = overlay.nodes[i - 1], b = overlay.nodes[i]
                c.bezierCurveTo(a.x + a.outX, a.y + a.outY, b.x + b.inX, b.y + b.inY, b.x, b.y)
            }
            c.lineTo(overlay.pointer.x, overlay.pointer.y); c.stroke()
            c.restore()
            if (overlay.brushMode) return
            c.fillStyle = "#e8fff8"; c.lineWidth = 1.5 / overlay.screenScale
            for (let i = 0; i < overlay.nodes.length; ++i) {
                const p = overlay.nodes[i]
                if (overlay.penMode && (Math.abs(p.outX) + Math.abs(p.outY)) * overlay.screenScale > 0.5) {
                    c.beginPath(); c.moveTo(p.x + p.inX, p.y + p.inY); c.lineTo(p.x + p.outX, p.y + p.outY); c.stroke()
                    c.beginPath(); c.arc(p.x + p.inX, p.y + p.inY, 3 / overlay.screenScale, 0, Math.PI * 2); c.fill(); c.stroke()
                    c.beginPath(); c.arc(p.x + p.outX, p.y + p.outY, 3 / overlay.screenScale, 0, Math.PI * 2); c.fill(); c.stroke()
                }
                c.beginPath(); c.arc(p.x, p.y, (i === 0 && overlay.nearStart(overlay.pointer) ? 6 : 4) / overlay.screenScale, 0, Math.PI * 2); c.fill(); c.stroke()
            }
        }
    }
    MouseArea {
        id: pointerArea
        anchors.fill: parent; hoverEnabled: true; cursorShape: overlay.textMode ? Qt.IBeamCursor : Qt.CrossCursor
        onClicked: mouse => { if (overlay.textMode) overlay.textRequested(mouse.x, mouse.y) }
        onPressed: mouse => {
            overlay.forceActiveFocus()
            if (overlay.textMode) return
            const raw = overlay.canvasPoint(mouse.x, mouse.y)
            const position = overlay.nearStart(raw) ? raw : overlay.nextNode(raw, mouse.modifiers)
            overlay.pointer = position; overlay.dragStart = position; overlay.closedOnPress = false
            if (overlay.shapeMode) overlay.shapeDragging = true
            else if (overlay.eyedropperMode) overlay.sampleRequested(mouse.x / width, mouse.y / height)
            else if (overlay.eraserMode || overlay.localEraserMode) {
                if (overlay.localEraserMode && overlay.controller.playing) overlay.controller.togglePlayback()
                overlay.controller.beginContinuousEdit()
                overlay.erasing = true
                overlay.erasingLayer = overlay.controller.selectedId
                overlay.lastErasePoint = position
                overlay.eraseTo(position)
            }
            else if (overlay.brushMode) { overlay.nodes = [{x: position.x, y: position.y, inX: 0, inY: 0, outX: 0, outY: 0}]; overlay.nodeDragging = true }
            else if (overlay.nearStart(overlay.pointer)) { overlay.closedOnPress = true; overlay.nodeDragging = overlay.penMode }
            else {
                const points = overlay.nodes.slice()
                points.push({x: position.x, y: position.y, inX: 0, inY: 0, outX: 0, outY: 0})
                overlay.nodes = points; overlay.nodeDragging = overlay.penMode
            }
            preview.requestPaint()
        }
        onPositionChanged: mouse => {
            const position = overlay.canvasPoint(mouse.x, mouse.y)
            overlay.pointer = overlay.shapeDragging ? overlay.shapePoint(position, mouse.modifiers)
                : !pressed && overlay.nearStart(position) ? Qt.point(overlay.nodes[0].x, overlay.nodes[0].y)
                : !pressed ? overlay.nextNode(position, mouse.modifiers) : position
            if (pressed && overlay.erasing) overlay.eraseTo(position)
            if (pressed && overlay.brushMode && overlay.nodeDragging && overlay.nodes.length) {
                const points = overlay.nodes.slice(), last = points[points.length - 1]
                if (points.length < 512 && Math.hypot(position.x - last.x, position.y - last.y) * overlay.screenScale >= 2) { points.push({x: position.x, y: position.y, inX: 0, inY: 0, outX: 0, outY: 0}); overlay.nodes = points }
            } else if (pressed && overlay.nodeDragging && overlay.nodes.length) {
                const points = overlay.nodes.slice(), index = overlay.closedOnPress ? 0 : points.length - 1, last = Object.assign({}, points[index])
                const handle = (mouse.modifiers & Qt.ShiftModifier) ? overlay.constrainedPoint(overlay.dragStart, position, false) : position
                last.outX = handle.x - overlay.dragStart.x; last.outY = handle.y - overlay.dragStart.y
                last.inX = -last.outX; last.inY = -last.outY; points[index] = last; overlay.nodes = points
            }
            preview.requestPaint()
        }
        onReleased: mouse => {
            if (overlay.closedOnPress) { overlay.finish(true); overlay.closedOnPress = false }
            if (overlay.brushMode && overlay.nodes.length === 1) {
                const p = overlay.nodes[0]
                const end = overlay.canvasPoint(mouse.x, mouse.y)
                const dab = Math.hypot(end.x - p.x, end.y - p.y) * overlay.screenScale < 1
                overlay.nodes = [p, {x: dab ? p.x + 0.1 / overlay.screenScale : end.x, y: dab ? p.y : end.y,
                                     inX: 0, inY: 0, outX: 0, outY: 0}]
            }
            if (overlay.brushMode && overlay.nodes.length >= 2) {
                overlay.finish(false)
            }
            if (overlay.erasing && overlay.localEraserMode) overlay.eraseTo(overlay.canvasPoint(mouse.x, mouse.y))
            overlay.endEraser()
            if (overlay.shapeDragging) {
                overlay.shapeDragging = false
                const end = overlay.shapePoint(overlay.canvasPoint(mouse.x, mouse.y), mouse.modifiers)
                overlay.controller.createShapeAtCanvasPosition(overlay.tool,
                    overlay.dragStart.x, overlay.dragStart.y, end.x, end.y)
            }
            if (overlay.brushMode) overlay.nodes = []
            overlay.nodeDragging = false; preview.requestPaint()
        }
        onCanceled: {
            if (overlay.brushMode) overlay.nodes = []
            overlay.endEraser()
            overlay.shapeDragging = false
            overlay.nodeDragging = false
            preview.requestPaint()
        }
    }
}
