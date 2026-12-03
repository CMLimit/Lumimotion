import QtQuick

Item {
    id: compositor
    required property var layerData
    required property var layerItems
    required property bool accelerated
    property int layerItemsRevision: 0
    property int stageRevision: 0
    property var stageIds: []
    readonly property bool active: routing.stages.length > 0 || routing.matteIds.size > 0
    readonly property var routing: {
        const indices = new Map(), matteIds = new Set(), stages = [], destinations = []
        if (accelerated) {
            for (const layer of layerData)
                if (layer.matteId) matteIds.add(layer.matteId)
        }
        for (let index = 0; index < layerData.length; ++index) {
            const layer = layerData[index]
            indices.set(layer.id, index)
            if (accelerated && layer.blendMode && !matteIds.has(layer.id))
                stages.push(layer.id)
            destinations.push(stages.length)
        }
        return {indices, matteIds, stages, destinations}
    }
    onRoutingChanged: {
        const next = routing.stages
        if (next.length !== stageIds.length || next.some((id, i) => id !== stageIds[i]))
            stageIds = next
    }
    function itemForLayer(id) {
        const revision = layerItemsRevision
        const index = routing.indices.get(id)
        return index === undefined ? null : layerItems.itemAt(index)
    }
    function stage(index) {
        const revision = stageRevision
        return stageRepeater.itemAt(index)
    }
    function destination(index) {
        return stage(routing.destinations[index] ?? 0)?.artwork ?? null
    }

    Repeater {
        id: stageRepeater
        // Normal layers draw directly into a segment. Only a following blend stage needs its texture.
        model: [""].concat(compositor.stageIds)
        onItemAdded: ++compositor.stageRevision
        onItemRemoved: ++compositor.stageRevision
        delegate: Item {
            id: stage
            required property int index
            required property string modelData
            anchors.fill: parent
            readonly property alias artwork: artwork
            readonly property alias texture: texture
            readonly property var inputLayer: modelData ? compositor.itemForLayer(modelData) : null
            readonly property var previous: index > 0 ? compositor.stage(index - 1) : null
            Item {
                id: pixels
                anchors.fill: parent
                LayerCompositeEffect {
                    anchors.fill: parent
                    visible: !!stage.previous
                    foreground: stage.inputLayer?.sourceTexture ?? null
                    backdrop: stage.previous?.texture ?? null
                    matte: stage.inputLayer?.matteTextureItem ?? null
                    blendMode: stage.inputLayer?.modelData.blendMode ?? 0
                    matteMode: stage.inputLayer?.matteMode ?? 0
                    featherStep: stage.inputLayer?.featherStep ?? Qt.vector2d(0, 0)
                }
                Item { id: artwork; anchors.fill: parent }
            }
            ShaderEffectSource {
                id: texture
                visible: false
                hideSource: true
                sourceItem: stage.index < compositor.stageIds.length ? pixels : null
            }
        }
    }
}
