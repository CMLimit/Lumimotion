import QtQuick

Item {
    id: overlay
    required property string tool
    required property real viewZoom
    required property var controller
    property var selection: null
    property var pending: []
    property point pointer: Qt.point(0, 0)
    property bool dragging: false
    property var bitmapDraft: null
    property var armedBitmap: null
    property point dragOrigin
    property point canvasDelta: Qt.point(0, 0)
    readonly property bool active: ["selectRect", "selectEllipse", "lasso", "polygonLasso"].indexOf(tool) >= 0
    readonly property string bitmapTarget: {
        const revision = controller.projectRevision, frame = controller.currentFrame, selected = controller.selectedId
        return selection && (active || tool === "move") && !controller.playing
            ? controller.bitmapSelectionTarget(projectPoints()) : ""
    }
    readonly property bool canEditPixels: bitmapTarget !== "" && !pending.length && !dragging && !armedBitmap
    visible: active || selection !== null
    z: 90
    objectName: "selectionOverlay"
    onToolChanged: { pending = []; dragging = false; cancelPixelDrag(); preview.requestPaint() }
    function normalize(x, y) { return {x: Math.max(0, Math.min(1, x / width)), y: Math.max(0, Math.min(1, y / height))} }
    onViewZoomChanged: if (preview) preview.requestPaint()
    function nearStart(p) { return pending.length >= 3 && Math.hypot((p.x - pending[0].x) * width, (p.y - pending[0].y) * height) * viewZoom <= 11 }
    function finishPolygon() {
        if (pending.length >= 3) selection = {type: "polygon", points: pending.slice()}
        pending = []; preview.requestPaint()
    }
    function cancelPixelDrag() {
        if (armedBitmap) controller.clearBitmapSelectionPreview()
        armedBitmap = null
        bitmapDraft = null
        canvasDelta = Qt.point(0, 0)
    }
    Connections {
        target: overlay.controller
        function onPlaybackChanged() { if (overlay.armedBitmap) { overlay.cancelPixelDrag(); preview.requestPaint() } }
    }
    function clearSelection() { dragging = false; selection = null; pending = []; cancelPixelDrag(); preview.requestPaint() }
    function projectPoints() { return canvasPoints(controller.projectWidth, controller.projectHeight) }
    function deletePixels() {
        if (canEditPixels) controller.deleteBitmapSelection(bitmapTarget, projectPoints())
    }
    function containsPoint(position) {
        if (!selection) return false
        const points = selection.points
        if (selection.type !== "polygon") {
            const a = points[0], b = points[1]
            const dx = Math.abs(position.x - (a.x + b.x) / 2) / (Math.abs(a.x - b.x) / 2)
            const dy = Math.abs(position.y - (a.y + b.y) / 2) / (Math.abs(a.y - b.y) / 2)
            return selection.type === "ellipse" ? dx * dx + dy * dy <= 1 : dx <= 1 && dy <= 1
        }
        let inside = false
        for (let i = 0, j = points.length - 1; i < points.length; j = i++) {
            const a = points[i], b = points[j]
            if ((a.y > position.y) !== (b.y > position.y)
                    && position.x < (b.x - a.x) * (position.y - a.y) / (b.y - a.y) + a.x)
                inside = !inside
        }
        return inside
    }
    function pixelDragTo(x, y) {
        if (!armedBitmap) return
        const position = normalize(x, y)
        const dx = position.x - dragOrigin.x, dy = position.y - dragOrigin.y
        if (!bitmapDraft && Math.hypot(dx * width, dy * height) * viewZoom < Qt.styleHints.startDragDistance) return
        canvasDelta = Qt.point(dx * controller.projectWidth, dy * controller.projectHeight)
        bitmapDraft = armedBitmap
        preview.requestPaint()
    }
    function selectCanvas() {
        clearSelection()
        selection = {type: "rectangle", points: [{x: 0, y: 0}, {x: 1, y: 1}]}
        preview.requestPaint()
    }
    function canvasPoints(projectWidth, projectHeight) {
        if (!selection) return []
        const points = selection.points
        if (selection.type === "polygon") return points.map(p => ({x: p.x * projectWidth, y: p.y * projectHeight}))
        const a = points[0], b = points[1], left = Math.min(a.x, b.x), right = Math.max(a.x, b.x), top = Math.min(a.y, b.y), bottom = Math.max(a.y, b.y)
        if (selection.type === "rectangle") return [{x: left * projectWidth, y: top * projectHeight}, {x: right * projectWidth, y: top * projectHeight}, {x: right * projectWidth, y: bottom * projectHeight}, {x: left * projectWidth, y: bottom * projectHeight}]
        const result = []
        for (let i = 0; i < 128; ++i) { const angle = 2 * Math.PI * i / 128; result.push({x: ((left + right) / 2 + (right - left) * Math.cos(angle) / 2) * projectWidth, y: ((top + bottom) / 2 + (bottom - top) * Math.sin(angle) / 2) * projectHeight}) }
        return result
    }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape) { clearSelection(); event.accepted = true }
        else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && tool === "polygonLasso") { finishPolygon(); event.accepted = true }
        else if ((event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) && pending.length) { const p = pending.slice(); p.pop(); pending = p; preview.requestPaint(); event.accepted = true }
    }
    Canvas {
        id: preview; anchors.fill: parent
        onPaint: {
            const c = getContext("2d"); c.clearRect(0, 0, width, height)
            c.strokeStyle = "#17232b"; c.lineWidth = 1.5 / overlay.viewZoom; c.setLineDash([4 / overlay.viewZoom, 3 / overlay.viewZoom])
            function draw(area, close) {
                if (!area || !area.points.length) return
                const p = area.points; c.beginPath()
                if ((area.type === "rectangle" || area.type === "ellipse") && p.length >= 2) {
                    const x = Math.min(p[0].x, p[1].x) * width, y = Math.min(p[0].y, p[1].y) * height
                    const w = Math.abs(p[0].x - p[1].x) * width, h = Math.abs(p[0].y - p[1].y) * height
                    if (area.type === "ellipse") c.ellipse(x, y, w, h); else c.rect(x, y, w, h)
                } else {
                    c.moveTo(p[0].x * width, p[0].y * height)
                    for (let i = 1; i < p.length; ++i) c.lineTo(p[i].x * width, p[i].y * height)
                    if (close) c.closePath(); else c.lineTo(overlay.pointer.x * width, overlay.pointer.y * height)
                }
                c.stroke()
            }
            c.save()
            if (overlay.bitmapDraft)
                c.translate(overlay.canvasDelta.x * width / overlay.controller.projectWidth,
                            overlay.canvasDelta.y * height / overlay.controller.projectHeight)
            draw(overlay.selection, true)
            c.restore()
            if (overlay.pending.length) {
                const kind = overlay.tool === "selectRect" ? "rectangle" : overlay.tool === "selectEllipse" ? "ellipse" : "polygon"
                const points = (overlay.tool === "selectRect" || overlay.tool === "selectEllipse") && overlay.pending.length === 1 ? [overlay.pending[0], overlay.pointer] : overlay.pending
                draw({type: kind, points: points}, false)
            }
        }
    }
    MouseArea {
        anchors.fill: parent
        enabled: overlay.active || (overlay.tool === "move" && overlay.bitmapTarget !== "")
        hoverEnabled: true
        cursorShape: overlay.armedBitmap || (overlay.bitmapTarget && overlay.containsPoint(overlay.pointer)) ? Qt.SizeAllCursor
            : overlay.active ? Qt.CrossCursor : Qt.ArrowCursor
        onPressed: mouse => {
            overlay.forceActiveFocus()
            overlay.pointer = overlay.normalize(mouse.x, mouse.y)
            const position = {x: overlay.pointer.x, y: overlay.pointer.y}
            if (overlay.canEditPixels && overlay.containsPoint(position)) {
                const draft = overlay.controller.bitmapSelectionPreview(overlay.bitmapTarget, overlay.projectPoints())
                if (draft.id) {
                    overlay.dragOrigin = overlay.pointer
                    overlay.armedBitmap = draft
                    return
                }
            }
            if (!overlay.active) { mouse.accepted = false; return }
            if (!overlay.pending.length) overlay.selection = null
            if (overlay.tool === "polygonLasso") {
                if (overlay.nearStart(position)) overlay.finishPolygon()
                else { const points = overlay.pending.slice(); points.push(position); overlay.pending = points }
            } else { overlay.pending = [position]; overlay.dragging = true }
            preview.requestPaint()
        }
        onPositionChanged: mouse => {
            if (overlay.armedBitmap) { overlay.pixelDragTo(mouse.x, mouse.y); return }
            const position = overlay.normalize(mouse.x, mouse.y)
            overlay.pointer = !pressed && overlay.tool === "polygonLasso" && overlay.nearStart(position) ? Qt.point(overlay.pending[0].x, overlay.pending[0].y) : Qt.point(position.x, position.y)
            if (pressed && overlay.dragging && overlay.tool === "lasso") {
                const points = overlay.pending.slice(), last = points[points.length - 1]
                if (points.length < 2048 && Math.hypot((overlay.pointer.x - last.x) * width, (overlay.pointer.y - last.y) * height) * overlay.viewZoom >= 3) { points.push({x: overlay.pointer.x, y: overlay.pointer.y}); overlay.pending = points }
            }
            preview.requestPaint()
        }
        onReleased: mouse => {
            if (overlay.armedBitmap) {
                overlay.pixelDragTo(mouse.x, mouse.y)
                const draft = overlay.bitmapDraft, delta = overlay.canvasDelta
                if (draft && overlay.controller.moveBitmapSelection(draft.id, overlay.projectPoints(), delta.x, delta.y)) {
                    overlay.selection = {type: overlay.selection.type, points: overlay.selection.points.map(p => ({
                        x: p.x + delta.x / overlay.controller.projectWidth, y: p.y + delta.y / overlay.controller.projectHeight
                    }))}
                }
                overlay.cancelPixelDrag()
                preview.requestPaint()
                return
            }
            if (!overlay.dragging) return
            const end = overlay.normalize(mouse.x, mouse.y)
            if (overlay.tool === "selectRect" || overlay.tool === "selectEllipse") {
                const start = overlay.pending[0]
                if (Math.abs(end.x - start.x) * width * overlay.viewZoom >= 2 && Math.abs(end.y - start.y) * height * overlay.viewZoom >= 2)
                    overlay.selection = {type: overlay.tool === "selectRect" ? "rectangle" : "ellipse", points: [start, end]}
                overlay.pending = []
            } else overlay.finishPolygon()
            overlay.dragging = false; preview.requestPaint()
        }
        onCanceled: { overlay.pending = []; overlay.dragging = false; overlay.cancelPixelDrag(); preview.requestPaint() }
    }
}
