import QtQuick

Canvas {
    id: icon
    required property string kind
    property bool active: true
    property color ink: "#e8edf2"
    implicitWidth: 24; implicitHeight: 24
    onKindChanged: requestPaint()
    onActiveChanged: requestPaint()
    onInkChanged: requestPaint()
    onPaint: {
        const c = getContext("2d")
        c.resetTransform(); c.clearRect(0, 0, width, height); c.scale(width / 24, height / 24)
        c.lineWidth = 1.7; c.lineCap = "round"; c.lineJoin = "round"; c.strokeStyle = ink; c.fillStyle = ink
        c.beginPath()
        if (kind === "visibility") {
            c.moveTo(2.5, 12); c.quadraticCurveTo(6.5, 5, 12, 5); c.quadraticCurveTo(17.5, 5, 21.5, 12)
            c.quadraticCurveTo(17.5, 19, 12, 19); c.quadraticCurveTo(6.5, 19, 2.5, 12); c.stroke()
            c.beginPath(); c.arc(12, 12, 3, 0, Math.PI * 2); c.stroke()
            if (!active) { c.beginPath(); c.moveTo(4, 3); c.lineTo(20, 21); c.stroke() }
        } else if (kind === "lock") {
            c.rect(5, 10, 14, 11); c.stroke(); c.beginPath()
            if (active) { c.moveTo(8, 10); c.lineTo(8, 7); c.arc(12, 7, 4, Math.PI, 0); c.lineTo(16, 10) }
            else { c.moveTo(8, 10); c.lineTo(8, 7); c.arc(12, 7, 4, Math.PI, 0); c.lineTo(16, 8) }
            c.stroke(); c.beginPath(); c.arc(12, 15, 1.4, 0, Math.PI * 2); c.fill()
        } else {
            c.rect(3, 4, 18, 16); c.stroke(); c.beginPath(); c.arc(12, 12, 4.5, 0, Math.PI * 2); c.stroke()
        }
    }
}
