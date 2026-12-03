import QtQuick

Canvas {
    id: icon
    required property string kind
    property color ink: "#e8edf2"
    implicitWidth: 24; implicitHeight: 24
    onKindChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaint: {
        const c = getContext("2d")
        c.resetTransform(); c.clearRect(0, 0, width, height); c.scale(width / 24, height / 24)
        c.strokeStyle = ink; c.fillStyle = ink; c.lineWidth = 1.5; c.lineCap = "round"; c.lineJoin = "round"; c.setLineDash([])
        c.beginPath()
        if (kind === "move") {
            c.moveTo(5, 3); c.lineTo(17, 14); c.lineTo(11.5, 14); c.lineTo(14, 20); c.lineTo(11.5, 21); c.lineTo(9, 15); c.lineTo(5, 19); c.closePath(); c.stroke()
        } else if (kind === "selectRect") {
            c.setLineDash([2, 2]); c.rect(4, 4, 16, 16); c.stroke()
        } else if (kind === "selectEllipse") {
            c.setLineDash([2, 2]); c.ellipse(4, 4, 16, 16); c.stroke()
        } else if (kind === "lasso" || kind === "polygonLasso") {
            c.moveTo(8, 17); c.lineTo(5, 14); c.lineTo(5, 8); c.lineTo(9, 4); c.lineTo(16, 4); c.lineTo(19, 8); c.lineTo(18, 13); c.lineTo(14, 16); c.lineTo(8, 17); c.lineTo(6, 21); c.stroke()
        } else if (kind === "eyedropper") {
            c.moveTo(5, 18); c.lineTo(14, 9); c.lineTo(17, 12); c.lineTo(8, 21); c.lineTo(4, 21); c.closePath(); c.stroke(); c.beginPath(); c.moveTo(12, 7); c.lineTo(17, 2); c.lineTo(22, 7); c.lineTo(17, 12); c.stroke()
        } else if (kind === "brush") {
            c.moveTo(6, 14); c.lineTo(16, 3); c.quadraticCurveTo(19, 1, 21, 4); c.lineTo(11, 15); c.closePath(); c.stroke(); c.beginPath(); c.moveTo(6, 14); c.quadraticCurveTo(8, 18, 4, 20); c.quadraticCurveTo(10, 21, 11, 15); c.stroke()
        } else if (kind === "eraser") {
            c.moveTo(3, 15); c.lineTo(13, 4); c.lineTo(21, 12); c.lineTo(13, 20); c.lineTo(8, 20); c.closePath(); c.moveTo(8, 10); c.lineTo(16, 18); c.moveTo(13, 20); c.lineTo(22, 20); c.stroke()
        } else if (kind === "pen") {
            c.moveTo(4, 20); c.lineTo(7, 10); c.lineTo(16, 3); c.lineTo(21, 8); c.lineTo(14, 17); c.closePath(); c.moveTo(4, 20); c.lineTo(11, 13); c.stroke(); c.beginPath(); c.arc(12, 12, 1.5, 0, Math.PI * 2); c.stroke()
        } else if (kind === "text") {
            c.moveTo(4, 5); c.lineTo(20, 5); c.moveTo(12, 5); c.lineTo(12, 20); c.moveTo(8, 20); c.lineTo(16, 20); c.stroke()
        } else if (kind === "addAsset") {
            c.moveTo(12, 5); c.lineTo(12, 19); c.moveTo(5, 12); c.lineTo(19, 12); c.stroke()
        } else if (kind === "more") {
            for (const x of [5, 12, 19]) {
                c.moveTo(x + 1.5, 12)
                c.arc(x, 12, 1.5, 0, Math.PI * 2)
            }
            c.fill()
        } else if (kind === "importImage") {
            c.rect(3, 4, 18, 16); c.stroke(); c.beginPath()
            c.moveTo(4, 17); c.lineTo(9, 12); c.lineTo(12, 15); c.lineTo(16, 10); c.lineTo(20, 14); c.stroke()
        } else if (kind === "importSvg") {
            c.moveTo(4, 17); c.bezierCurveTo(8, 4, 16, 4, 20, 17); c.stroke(); c.beginPath()
            c.rect(2, 15, 4, 4); c.rect(10, 5, 4, 4); c.rect(18, 15, 4, 4); c.fill()
        } else if (kind === "addCamera") {
            c.rect(3, 7, 13, 10); c.moveTo(16, 11); c.lineTo(21, 8); c.lineTo(21, 16); c.lineTo(16, 13); c.stroke()
        } else if (kind === "addNullObject") {
            c.rect(5, 5, 14, 14); c.moveTo(8, 12); c.lineTo(16, 12); c.moveTo(12, 8); c.lineTo(12, 16); c.stroke()
        } else if (kind === "ellipse") { c.ellipse(3, 5, 18, 14); c.stroke()
        } else if (kind === "line") { c.moveTo(4, 20); c.lineTo(20, 4); c.stroke()
        } else if (kind === "triangle" || kind === "polygon" || kind === "freePolygon") {
            const count = kind === "triangle" ? 3 : 5
            for (let i = 0; i < count; ++i) { const a = -Math.PI / 2 + i * Math.PI * 2 / count; const x = 12 + 9 * Math.cos(a), y = 12 + 9 * Math.sin(a); if (i === 0) c.moveTo(x, y); else c.lineTo(x, y) }
            c.closePath(); c.stroke()
        } else { c.rect(3, 5, 18, 14); c.stroke() }
    }
}
