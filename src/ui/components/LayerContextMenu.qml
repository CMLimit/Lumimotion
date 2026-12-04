import QtQuick
import QtQuick.Controls
import QtQml.Models

StyledMenu {
    id: menu
    required property var timeline
    readonly property var controller: timeline.controller
    property string targetId: ""
    property string scope: "clip"
    property var track: null
    property int frame: 0
    readonly property var layer: targetId ? controller.layers.find(item => item.id === targetId) : null
    readonly property bool trackScope: scope === "track"
    readonly property bool clipScope: !trackScope && !isGroup
    readonly property bool editable: !!layer && timeline.keyframeEditingEnabled
        && (trackScope ? !track?.dropLocked && !track?.locked : !layer.locked)
    readonly property bool canDelete: editable && controller.selectedIds.length > 0
        && !controller.layers.some(item => item.locked && controller.selectedIds.includes(item.id))
    readonly property bool isGroup: layer?.type === "group"
    readonly property bool isCamera: layer?.type === "camera"
    readonly property bool hasArtwork: !!layer?.hasArtwork
    readonly property bool ownLocked: trackScope ? track?.ownLocked ?? false : layer?.ownLocked ?? false
    readonly property bool displayed: trackScope ? track?.visible ?? false : layer?.visible ?? false
    readonly property bool hasKeyTracks: isGroup || (trackScope
        ? !!track?.clips?.some(clip => clip.type !== "audio" || clip.mediaHasAudio)
        : !!layer && (layer.type !== "audio" || layer.mediaHasAudio))
    readonly property real frameTime: frame * 1000 / controller.fps
    readonly property bool clipVisibleAtFrame: !!layer?.effectiveVisible && frameTime >= layer.startMs && frameTime < layer.endMs
    objectName: trackScope ? "timelineLayerMenu" : scope === "canvas" ? "canvasLayerMenu" : "timelineClipMenu"

    function openFor(target, where, row, point) {
        if (!target) return
        if (controller.playing) controller.togglePlayback()
        targetId = target.id
        track = row
        scope = where
        frame = controller.currentFrame
        if (point) popup(Overlay.overlay, point.x, point.y)
        else popup()
    }
    function inspect(action) { timeline.inspectLayerRequested(layer, action) }

    component ChoicesMenu: StyledMenu {
        id: choicesMenu
        theme: menu.theme
        property var choices: []
        property string selectedValue: ""
        signal chosen(var item)
        Instantiator {
            active: menu.visible && choicesMenu.enabled
            model: choicesMenu.choices
            delegate: StyledMenuItem {
                required property var modelData
                theme: choicesMenu.theme
                text: modelData.name
                enabled: !modelData.locked && modelData.id !== choicesMenu.selectedValue
                onTriggered: choicesMenu.chosen(modelData)
            }
            onObjectAdded: (index, object) => choicesMenu.insertItem(index, object)
            onObjectRemoved: (index, object) => choicesMenu.removeItem(object)
        }
    }

    StyledMenuItem {
        objectName: "layerContextProperties"; theme: menu.theme; text: "查看属性"
        shown: !menu.trackScope || menu.isGroup; enabled: !!menu.layer
        onTriggered: menu.inspect("inspect")
    }
    StyledMenuItem {
        theme: menu.theme
        text: menu.isGroup ? "重命名组" : menu.trackScope ? "重命名图层　F2" : "重命名片段"
        enabled: menu.editable
        onTriggered: menu.timeline.rename(menu.layer, menu.clipScope ? "clip" : "track")
    }
    StyledMenuItem {
        theme: menu.theme; text: menu.clipScope ? "复制所选片段　Ctrl+J" : "复制所选图层　Ctrl+J"
        enabled: !!menu.layer; onTriggered: menu.controller.duplicateSelectedLayers()
    }
    StyledMenuItem { objectName: "createGroup"; theme: menu.theme; text: "为所选图层创建组　Ctrl+G"
        shown: menu.trackScope && !menu.isGroup
        enabled: menu.timeline.canGroupSelection; onTriggered: menu.controller.createGroupForSelected() }
    StyledMenuItem {
        objectName: "layerContextVisibility"; theme: menu.theme; text: menu.displayed ? "隐藏" : "显示"; enabled: !!menu.layer
        onTriggered: menu.trackScope ? menu.controller.toggleTrackVisibility(menu.layer.trackId) : menu.controller.toggleVisibility(menu.targetId)
    }
    StyledMenuItem {
        objectName: "layerContextLock"; theme: menu.theme; text: menu.ownLocked ? "解锁" : "锁定"
        enabled: !!menu.layer && (!(menu.trackScope ? menu.track?.locked : menu.layer.locked) || menu.ownLocked)
        onTriggered: menu.trackScope ? menu.controller.toggleTrackLock(menu.layer.trackId) : menu.controller.toggleLock(menu.targetId)
    }
    StyledMenuItem {
        theme: menu.theme
        text: menu.isGroup ? (menu.layer.collapsed ? "展开组" : "折叠组")
            : menu.trackScope && menu.timeline.expandedLayers[menu.layer?.trackId] ? "收起片段关键帧" : "显示片段关键帧"
        enabled: menu.hasKeyTracks
        onTriggered: menu.isGroup ? menu.controller.setGroupCollapsed(menu.targetId, !menu.layer.collapsed)
            : menu.trackScope ? menu.timeline.toggleTracks(menu.layer.trackId) : menu.timeline.showClipTracks(menu.layer)
    }

    StyledMenuItem { theme: menu.theme; text: "图层上移"; shown: menu.trackScope || menu.isGroup
        enabled: menu.editable; onTriggered: menu.timeline.moveTrackBy(menu.layer, -1) }
    StyledMenuItem { theme: menu.theme; text: "图层下移"; shown: menu.trackScope || menu.isGroup
        enabled: menu.editable; onTriggered: menu.timeline.moveTrackBy(menu.layer, 1) }
    StyledMenu {
        objectName: "clipTimingMenu"
        theme: menu.theme; title: "片段时间"; included: menu.clipScope; enabled: menu.editable
        StyledMenuItem { theme: menu.theme; text: "跳到片段开头"
            onTriggered: menu.controller.seekFrame(Math.ceil(menu.layer.startMs * menu.controller.fps / 1000)) }
        StyledMenuItem { theme: menu.theme; text: "跳到片段末帧"
            onTriggered: menu.controller.seekFrame(Math.ceil(menu.layer.endMs * menu.controller.fps / 1000) - 1) }
        StyledMenuItem {
            objectName: "layerContextSplit"; theme: menu.theme; text: "在播放头处拆分"
            enabled: menu.controller.canSplitLayer(menu.targetId, menu.frame)
            onTriggered: menu.controller.splitLayer(menu.targetId, menu.frame)
        }
        StyledMenuItem { theme: menu.theme; text: "将起点对齐播放头"; onTriggered: menu.timeline.clipBoundary(menu.layer, true, false, menu.frame) }
        StyledMenuItem { theme: menu.theme; text: "将末帧对齐播放头"; onTriggered: menu.timeline.clipBoundary(menu.layer, false, false, menu.frame) }
        StyledMenuItem { theme: menu.theme; text: "将起点裁到播放头"; onTriggered: menu.timeline.clipBoundary(menu.layer, true, true, menu.frame) }
        StyledMenuItem { theme: menu.theme; text: "将末帧裁到播放头"; onTriggered: menu.timeline.clipBoundary(menu.layer, false, true, menu.frame) }
    }
    StyledMenuItem {
        objectName: "separateClipTrack"; theme: menu.theme; text: "移到独立轨道"
        shown: menu.clipScope && (menu.track?.clips?.length ?? 0) > 1; enabled: menu.editable
        onTriggered: menu.controller.separateClipTrack(menu.targetId)
    }

    StyledMenu {
        theme: menu.theme; title: "分组"; included: menu.trackScope && !menu.isGroup; enabled: menu.editable
        ChoicesMenu {
            title: "移入组"; choices: menu.timeline.groups; selectedValue: menu.track?.groupId ?? ""
            enabled: choices.length > 0; onChosen: item => menu.controller.setTrackGroup(menu.track.trackId, item.id)
        }
        StyledMenuItem {
            theme: menu.theme; text: "移出组"; enabled: !!menu.track?.groupId
            onTriggered: menu.controller.setTrackGroup(menu.track.trackId, "")
        }
    }
    StyledMenuItem { theme: menu.theme; text: "解散组"; shown: menu.isGroup; enabled: menu.editable
        onTriggered: menu.controller.ungroup(menu.targetId) }
    ChoicesMenu {
        title: "父级"; included: menu.clipScope && menu.layer?.type !== "audio"
        choices: included && menu.layer ? menu.controller.layerParentOptions(menu.targetId) : []
        selectedValue: menu.layer?.parentId ?? ""; enabled: menu.editable && choices.length > 1
        onChosen: item => menu.controller.setLayerParent(menu.targetId, item.id)
    }

    StyledMenuItem {
        objectName: "detachVideoAudioMenuItem"; theme: menu.theme; text: "分离音频"
        shown: menu.clipScope && menu.layer?.type === "video" && !!menu.layer.mediaHasAudio
        enabled: menu.editable && !menu.layer?.missing
        onTriggered: if (!menu.controller.detachVideoAudio(menu.targetId)) menu.timeline.mediaError()
    }
    StyledMenuItem {
        objectName: "muteClipMenuItem"; theme: menu.theme; shown: menu.clipScope && !!menu.layer?.mediaHasAudio
        text: menu.layer?.audioMuted ? "取消静音" : "静音此片段"; enabled: menu.editable
        onTriggered: menu.controller.setAudioMuted(menu.targetId, !menu.layer.audioMuted)
    }
    StyledMenuItem {
        objectName: "audioFadesMenuItem"; theme: menu.theme; text: "渐入渐出…"
        shown: menu.clipScope && !!menu.layer?.mediaHasAudio; enabled: menu.editable
        onTriggered: menu.timeline.showAudioFades(menu.layer)
    }
    StyledMenuItem {
        theme: menu.theme; text: "从播放头启用摄像机"; shown: menu.clipScope && menu.isCamera
        enabled: menu.editable && !!menu.layer?.effectiveVisible; onTriggered: menu.controller.startCameraHere(menu.targetId)
    }
    StyledMenuItem {
        theme: menu.theme; text: menu.controller.defaultCameraId === menu.targetId ? "取消默认镜头" : "设为默认镜头"
        shown: menu.clipScope && menu.isCamera; enabled: menu.editable
        onTriggered: menu.controller.setDefaultCamera(menu.controller.defaultCameraId === menu.targetId ? "" : menu.targetId)
    }

    StyledMenu {
        theme: menu.theme; title: "外观与路径"; included: menu.clipScope && menu.hasArtwork; enabled: menu.editable
        StyledMenuItem { theme: menu.theme; text: "填充颜色…"; enabled: !!menu.layer?.hasEditableFill && !menu.layer.locked; onTriggered: menu.inspect("fill") }
        StyledMenuItem { theme: menu.theme; text: "描边颜色…"; enabled: !!menu.layer?.hasEditableStroke && !menu.layer.locked; onTriggered: menu.inspect("stroke") }
        StyledMenuItem { theme: menu.theme; text: "编辑路径锚点"; enabled: menu.layer?.type === "path"; onTriggered: menu.timeline.canvasLayerAction(menu.targetId, "anchors") }
        StyledMenuItem { theme: menu.theme; text: "转换为可编辑路径"; enabled: menu.layer?.type === "svg" && !menu.layer.missing
            onTriggered: if (!menu.controller.convertSvgToPath(menu.targetId)) menu.timeline.mediaError() }
        ChoicesMenu { title: "运动路径"; choices: menu.layer ? menu.controller.layerPathGuideOptions(menu.targetId) : []
            enabled: choices.length > 1; selectedValue: menu.layer?.pathGuideId ?? ""
            onChosen: item => menu.controller.setLayerPathGuide(menu.targetId, item.id, menu.layer.orientToPath) }
        StyledMenuItem { theme: menu.theme; text: "沿切线旋转"; enabled: !!menu.layer?.pathGuideId
            checkable: true; checked: !!menu.layer?.orientToPath
            onTriggered: menu.controller.setLayerPathGuide(menu.targetId, menu.layer.pathGuideId, checked) }
    }
    StyledMenuItem {
        objectName: "rasterizeImageMenuItem"; theme: menu.theme; text: "栅格化图片"
        shown: menu.clipScope && menu.layer?.type === "image"; enabled: menu.editable && !menu.layer?.missing
        onTriggered: if (!menu.controller.rasterizeImage(menu.targetId)) menu.timeline.mediaError()
    }
    StyledMenu {
        objectName: "clipCompositingMenu"
        theme: menu.theme; title: "蒙版、混合与效果"; included: menu.clipScope && menu.hasArtwork; enabled: menu.editable
        StyledMenuItem { theme: menu.theme; text: "应用选区蒙版"; enabled: menu.timeline.hasCanvasSelection && menu.clipVisibleAtFrame
            onTriggered: menu.timeline.canvasLayerAction(menu.targetId, "mask") }
        StyledMenuItem { objectName: "clipContextRemoveMask"; theme: menu.theme; text: "移除选区蒙版"; enabled: (menu.layer?.maskPoints?.length ?? 0) > 0
            onTriggered: menu.controller.clearLayerMask(menu.targetId) }
        ChoicesMenu {
            title: "蒙版源"; choices: menu.layer ? menu.controller.layerMatteOptions(menu.targetId) : []
            enabled: choices.length > 1; selectedValue: menu.layer?.matteId ?? ""
            onChosen: item => menu.controller.setLayerMatte(menu.targetId, item.id, menu.layer.matteInverted, menu.layer.matteFeather)
        }
        StyledMenuItem { theme: menu.theme; text: "反相蒙版"; enabled: !!menu.layer?.matteId; checkable: true; checked: !!menu.layer?.matteInverted
            onTriggered: menu.controller.setLayerMatte(menu.targetId, menu.layer.matteId, checked, menu.layer.matteFeather) }
        ChoicesMenu { title: "混合模式"; choices: ["正常", "正片叠底", "滤色", "叠加"].map((name, id) => ({name, id: String(id)}))
            selectedValue: String(menu.layer?.blendMode ?? 0); onChosen: item => menu.controller.setLayerBlendMode(menu.targetId, Number(item.id)) }
        ChoicesMenu { title: "添加效果"; choices: menu.clipScope && menu.hasArtwork ? menu.controller.layerEffectCatalog().map(effect => ({name: effect.label, id: effect.type})) : []
            enabled: (menu.layer?.layerEffects?.length ?? 0) < menu.controller.maxLayerEffects
            onChosen: item => menu.controller.addLayerEffect(menu.targetId, item.id) }
        StyledMenuItem { theme: menu.theme; text: "复制全部效果"; enabled: (menu.layer?.layerEffects?.length ?? 0) > 0
            onTriggered: menu.controller.copyLayerEffects(menu.targetId, "") }
        StyledMenuItem { theme: menu.theme; text: "粘贴效果"; enabled: menu.controller.hasCopiedLayerEffects
            && (menu.layer?.layerEffects?.length ?? 0) < menu.controller.maxLayerEffects
            onTriggered: menu.controller.pasteLayerEffects(menu.targetId) }
    }
    StyledMenuItem { theme: menu.theme; text: "重新关联素材…"; shown: menu.clipScope && (!!menu.layer?.isMedia || ["image", "svg"].includes(menu.layer?.type))
        enabled: menu.editable; onTriggered: menu.inspect("relink") }
    StyledMenuItem { objectName: "layerContextDelete"; theme: menu.theme; text: menu.clipScope ? "删除所选片段" : "删除所选图层"; destructive: true
        enabled: menu.canDelete; onTriggered: menu.controller.removeSelected() }
}
