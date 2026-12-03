import QtQuick

Item {
    id: overlay
    required property string tool
    required property real viewZoom
    property var selection: null
    property var pending: []
    property point pointer: Qt.point(0, 0)
    property bool dragging: false
    readonly property bool active: ["selectRect", "selectEllipse", "lasso", "polygonLasso"].indexOf(tool) >= 0
    visible: active || selection !== null
    z: 90
    objectName: "selectionOverlay"
    onToolChanged: { pending = []; dragging = false; preview.requestPaint() }
    function normalize(x, y) { return {x: Math.max(0, Math.min(1, x / width)), y: Math.max(0, Math.min(1, y / height))} }
    onViewZoomChanged: if (preview) preview.requestPaint()
    function nearStart(p) { return pending.length >= 3 && Math.hypot((p.x - pending[0].x) * width, (p.y - pending[0].y) * height) * viewZoom <= 11 }
    function finishPolygon() {
        if (pending.length >= 3) selection = {type: "polygon", points: pending.slice()}
        pending = []; preview.requestPaint()
    }
    function clearSelection() { dragging = false; selection = null; pending = []; preview.requestPaint() }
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
            draw(overlay.selection, true)
            if (overlay.pending.length) {
                const kind = overlay.tool === "selectRect" ? "rectangle" : overlay.tool === "selectEllipse" ? "ellipse" : "polygon"
                const points = (overlay.tool === "selectRect" || overlay.tool === "selectEllipse") && overlay.pending.length === 1 ? [overlay.pending[0], overlay.pointer] : overlay.pending
                draw({type: kind, points: points}, false)
            }
        }
    }
    MouseArea {
        anchors.fill: parent; enabled: overlay.active; hoverEnabled: true; cursorShape: Qt.CrossCursor
        onPressed: mouse => {
            overlay.forceActiveFocus()
            overlay.pointer = overlay.normalize(mouse.x, mouse.y)
            const position = {x: overlay.pointer.x, y: overlay.pointer.y}
            if (overlay.tool === "polygonLasso") {
                if (overlay.nearStart(position)) overlay.finishPolygon()
                else { const points = overlay.pending.slice(); points.push(position); overlay.pending = points }
            } else { overlay.pending = [position]; overlay.dragging = true }
            preview.requestPaint()
        }
        onPositionChanged: mouse => {
            const position = overlay.normalize(mouse.x, mouse.y)
            overlay.pointer = !pressed && overlay.tool === "polygonLasso" && overlay.nearStart(position) ? Qt.point(overlay.pending[0].x, overlay.pending[0].y) : Qt.point(position.x, position.y)
            if (pressed && overlay.dragging && overlay.tool === "lasso") {
                const points = overlay.pending.slice(), last = points[points.length - 1]
                if (points.length < 2048 && Math.hypot((overlay.pointer.x - last.x) * width, (overlay.pointer.y - last.y) * height) * overlay.viewZoom >= 3) { points.push({x: overlay.pointer.x, y: overlay.pointer.y}); overlay.pending = points }
            }
            preview.requestPaint()
        }
        onReleased: mouse => {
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
        onCanceled: { overlay.pending = []; overlay.dragging = false; preview.requestPaint() }
    }
}
