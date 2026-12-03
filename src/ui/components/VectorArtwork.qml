import QtQuick
import QtQuick.Shapes

Shape {
    id: artwork
    required property string type
    required property color fill
    required property bool selected
    property bool closed: true
    property color stroke: "transparent"
    property real strokeWidth: 0
    property int sides: 5
    property var points: []
    property bool useClippedOutline: false
    property string clippedOutline: ""
    property real drawProgress: 100
    property string partialOutline: ""
    readonly property bool revealing: type === "path" && drawProgress < 100 && !useClippedOutline
    function outline() {
        let path = ""
        if (type === "polygon") {
            for (let i = 0; i < sides; ++i) {
                const angle = -Math.PI / 2 + 2 * Math.PI * i / sides
                const x = width * (0.5 + 0.5 * Math.cos(angle))
                const y = height * (0.5 + 0.5 * Math.sin(angle))
                path += (i === 0 ? "M " : " L ") + x + " " + y
            }
        } else if (points.length > 0) {
            path = "M " + (points[0].x * width) + " " + (points[0].y * height)
            for (let i = 0; i < points.length - (closed ? 0 : 1); ++i) {
                const a = points[i], b = points[(i + 1) % points.length]
                path += " C " + ((a.x + a.outX) * width) + " " + ((a.y + a.outY) * height)
                      + " " + ((b.x + b.inX) * width) + " " + ((b.y + b.inY) * height)
                      + " " + (b.x * width) + " " + (b.y * height)
            }
        }
        return path.length ? path + (type === "polygon" || closed ? " Z" : "") : ""
    }
    ShapePath {
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        fillRule: artwork.useClippedOutline ? ShapePath.OddEvenFill : ShapePath.WindingFill
        fillColor: artwork.useClippedOutline ? artwork.stroke : artwork.type === "path" && !artwork.closed ? "transparent" : artwork.fill
        strokeColor: artwork.stroke
        strokeWidth: !artwork.useClippedOutline && !artwork.revealing && artwork.strokeWidth > 0 ? artwork.strokeWidth : -1
        PathSvg { path: artwork.useClippedOutline ? artwork.clippedOutline : artwork.outline() }
    }
    ShapePath {
        capStyle: ShapePath.RoundCap
        joinStyle: ShapePath.RoundJoin
        fillColor: "transparent"
        strokeColor: artwork.stroke
        strokeWidth: artwork.revealing && artwork.drawProgress > 0 && artwork.strokeWidth > 0 ? artwork.strokeWidth : -1
        PathSvg { path: artwork.partialOutline }
    }
}
