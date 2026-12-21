import QtQuick
import QtQuick.Effects

Item {
    id: effect
    default property alias artworkContent: picture.data
    required property bool accelerated
    required property bool exporting
    required property bool renderable
    required property bool shaderMask
    required property var maskSource
    required property real blurRadius
    required property real fogAmount
    required property color fogColor
    property rect contentRect: Qt.rect(0, 0, width, height)

    readonly property bool needsEffect: renderable && (shaderMask || blurRadius > 0 || fogAmount > 0)
    // MultiEffect sizes its blur passes from the actual item geometry. Scale the effect's
    // geometry down before capture, then restore the projected size in the scene.
    readonly property real previewEdgeLimit: 1536 / Math.max(1, Screen.devicePixelRatio)
    readonly property real edgeLimit: exporting ? 4096 / Math.max(1, Screen.devicePixelRatio) : previewEdgeLimit
    readonly property real samplingScale: Math.min(1, edgeLimit / Math.max(1, contentRect.width, contentRect.height))
    readonly property size samplingSize: Qt.size(Math.max(1, Math.ceil(buffer.width)),
                                                Math.max(1, Math.ceil(buffer.height)))

    function bufferExtent(projected) {
        // Width, height, and samplingScale can notify independently during a camera move.
        return Math.min(projected * samplingScale, edgeLimit)
    }

    data: Item {
        id: buffer
        objectName: "cameraEffectBuffer"
        x: effect.contentRect.x
        y: effect.contentRect.y
        width: effect.bufferExtent(effect.contentRect.width)
        height: effect.bufferExtent(effect.contentRect.height)
        transform: Scale {
            xScale: 1 / effect.samplingScale
            yScale: xScale
        }
        layer.enabled: effect.accelerated && effect.needsEffect && width > 0 && height > 0
            && width <= effect.edgeLimit && height <= effect.edgeLimit
        layer.smooth: true
        layer.effect: MultiEffect {
            maskEnabled: effect.shaderMask
            maskSource: effect.maskSource
            blurEnabled: effect.blurRadius > 0
            blurMax: 50
            blurMultiplier: 1
            blur: effect.blurRadius * effect.samplingScale / 100
            colorization: effect.fogAmount
            colorizationColor: effect.fogColor
            brightness: effect.fogAmount * 0.25
        }

        Item {
            id: picture
            x: -effect.contentRect.x * effect.samplingScale
            y: -effect.contentRect.y * effect.samplingScale
            width: effect.width; height: effect.height
            transform: Scale { xScale: effect.samplingScale; yScale: xScale }
        }
    }
}
