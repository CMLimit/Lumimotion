import QtQuick

Item {
    id: stack
    required property Item sourceItem
    required property var effects
    required property real pixelScale
    required property real canvasScale
    required property point anchor
    property rect contentRect: Qt.rect(0, 0, width, height)
    property var effectIds: []
    property int passRevision: 0
    readonly property real padding: Math.ceil(effects.reduce((total, effect) => total + effectPadding(effect), 0) / 8) * 8 + 2
    readonly property real areaX: contentRect.x - padding
    readonly property real areaY: contentRect.y - padding
    readonly property real areaWidth: Math.max(1, contentRect.width + 2 * padding)
    readonly property real areaHeight: Math.max(1, contentRect.height + 2 * padding)
    // Keep scene-graph texture dimensions within the application's 4K output budget.
    readonly property size textureSize: Qt.size(
        Math.min(4096, Math.ceil(areaWidth * Screen.devicePixelRatio)),
        Math.min(4096, Math.ceil(areaHeight * Screen.devicePixelRatio)))

    function effectPadding(effect) {
        if (effect.mode === 2) return 0
        if (effect.mode === 4) return (effect.extent ?? 0) * canvasScale
        if (effect.mode === 5) return Math.max(effect.a, effect.b) * pixelScale
        return effect.a * pixelScale
    }

    function syncIds() {
        const updated = effects.map(effect => effect.id)
        if (updated.length !== effectIds.length || updated.some((id, index) => id !== effectIds[index]))
            effectIds = updated
    }
    onEffectsChanged: syncIds()
    Component.onCompleted: syncIds()
    function previousTexture(index) {
        const revision = passRevision
        return index === 0 ? inputTexture : passes.itemAt(index - 1)?.resultTexture ?? null
    }

    ShaderEffectSource {
        id: inputTexture
        visible: false; hideSource: true
        sourceItem: stack.effectIds.length ? stack.sourceItem : null
        sourceRect: Qt.rect(stack.areaX, stack.areaY, stack.areaWidth, stack.areaHeight)
        textureSize: stack.textureSize
    }
    Repeater {
        id: passes
        model: stack.effectIds
        onItemAdded: ++stack.passRevision
        onItemRemoved: ++stack.passRevision
        delegate: Item {
            id: pass
            required property int index
            required property string modelData
            readonly property var effect: stack.effects.find(item => item.id === modelData)
            readonly property bool finalPass: index === stack.effectIds.length - 1
            readonly property bool spatial: !!effect && (effect.mode === 1 || effect.mode === 3) && effect.a > 0
            readonly property bool motion: effect?.mode === 4 && (effect?.extent ?? 0) > 0
            readonly property bool shake: effect?.mode === 5 && (effect.a > 0 || effect.b > 0)
            readonly property bool wave: effect?.mode === 6 && effect.a > 0
            readonly property real radius: spatial ? effect.a * stack.pixelScale : 0
            readonly property var input: stack.previousTexture(index)
            readonly property alias resultTexture: outputTexture
            x: stack.areaX; y: stack.areaY
            width: stack.areaWidth; height: stack.areaHeight
            LayerEffectShader {
                id: horizontal
                anchors.fill: parent
                visible: pass.spatial
                inputImage: pass.input
                operation: 1
                sampleStep: Qt.vector2d(pass.radius / (4 * width), 0)
            }
            ShaderEffectSource {
                id: horizontalTexture
                visible: false; hideSource: true
                sourceItem: pass.spatial ? horizontal : null
                textureSize: stack.textureSize
            }
            LayerEffectShader {
                id: output
                anchors.fill: parent
                inputImage: pass.spatial ? horizontalTexture : pass.input
                originalImage: pass.input
                operation: pass.motion || pass.shake || pass.wave || pass.spatial || pass.effect?.mode === 2 ? pass.effect.mode : 0
                brightness: pass.effect?.mode === 2 ? pass.effect.a / 100 : 0
                contrast: pass.effect?.mode === 2 ? pass.effect.b / 100 : 0
                strength: (pass.effect?.b ?? 0) / 100
                glowColor: pass.effect?.color ?? "white"
                sampleStep: Qt.vector2d(0, pass.radius / (4 * height))
                motionBefore: pass.motion ? Qt.vector4d(pass.effect.before.x * stack.canvasScale,
                    pass.effect.before.y * stack.canvasScale, pass.effect.angleBefore, pass.effect.scaleBefore.x) : Qt.vector4d(0, 0, 0, 1)
                motionAfter: pass.motion ? Qt.vector4d(pass.effect.after.x * stack.canvasScale,
                    pass.effect.after.y * stack.canvasScale, pass.effect.angleAfter, pass.effect.scaleAfter.x) : Qt.vector4d(0, 0, 0, 1)
                motionFactors: pass.motion ? Qt.vector4d(pass.effect.scaleBefore.y, pass.effect.scaleAfter.y,
                    pass.effect.centerMix, Math.round(pass.effect.b)) : Qt.vector4d(1, 1, 0.5, 12)
                motionArea: Qt.vector4d(width, height, -stack.areaX + stack.width * stack.anchor.x,
                    -stack.areaY + stack.height * stack.anchor.y)
                shakeOffset: pass.shake ? Qt.vector2d(pass.effect.offset.x * stack.pixelScale,
                    pass.effect.offset.y * stack.pixelScale) : Qt.vector2d(0, 0)
                waveGeometry: pass.wave ? Qt.vector4d(Math.cos(pass.effect.direction), Math.sin(pass.effect.direction),
                    pass.effect.a * stack.pixelScale, 2 * Math.PI / Math.max(0.001, pass.effect.b * stack.pixelScale))
                    : Qt.vector4d(1, 0, 0, 0)
                wavePhase: pass.wave ? pass.effect.cycles * (2 * Math.PI) : 0
            }
            ShaderEffectSource {
                id: outputTexture
                visible: false; hideSource: true
                sourceItem: pass.finalPass ? null : output
                textureSize: stack.textureSize
            }
        }
    }
}
