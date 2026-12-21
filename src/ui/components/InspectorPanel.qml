import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: panel
    required property var theme
    required property var controller
    required property var mediaTools
    required property var selectedLayer
    required property bool hasCanvasSelection
    required property bool canApplySelectionMask
    signal mediaError()
    signal audioFadesRequested(var layer)
    signal applySelectionMaskRequested(string clipId)
    readonly property bool hasSelectionMask: (selectedLayer?.maskPoints?.length ?? 0) > 0
    function openLayerAction(layer, action) {
        if (!layer) return
        controller.selectLayer(layer.id)
        if (action === "relink") {
            relinkDialog.targetId = layer.id
            relinkDialog.media = layer.isMedia
            relinkDialog.open()
        } else if (action === "fill" || action === "stroke") {
            colorDialog.targetId = layer.id
            colorDialog.targetProperty = action
            colorDialog.openColor(controller.appearanceColorAtFrame(layer.id, action + "Color", controller.currentFrame),
                                  action === "fill" ? "选择填充颜色" : "选择描边颜色")
        } else {
            inspectorScroll.contentItem.contentY = 0
            inspectorScroll.forceActiveFocus()
        }
    }
    readonly property bool groupSelected: !!selectedLayer && selectedLayer.type === "group"
    readonly property var groupSummary: {
        const revision = controller.projectRevision
        return groupSelected ? controller.groupSummary(selectedLayer.id) : ({})
    }
    readonly property bool nullSelected: selectedLayer?.type === "null"
    readonly property point displayedPosition: {
        const revision = controller.projectRevision
        return displayPoint(selectedLayer ? controller.positionAtFrame(selectedLayer.id, controller.currentFrame) : null)
    }
    readonly property point displayedSize: displayPoint(selectedLayer ? controller.propertyAtFrame(selectedLayer.id, "scale", controller.currentFrame) : null)
    readonly property real textScale: selectedLayer?.type === "text" ? animatedValue("fontSize", 72) / selectedLayer.textLayoutSize : 1
    readonly property bool showSizeFields: selectedLayer?.type === "text"
        ? !!selectedLayer.propertyKeys.scale?.length : !!selectedLayer && !groupSelected && !nullSelected && selectedLayer.type !== "camera"
    function displayPoint(value) { return Qt.point(value?.x ?? 0, value?.y ?? 0) }
    function animatedValue(property, fallback) {
        const revision = controller.projectRevision
        return selectedLayer ? (controller.propertyAtFrame(selectedLayer.id, property, controller.currentFrame).x ?? fallback) : fallback
    }
    function updateValue(key, value) {
        if (!selectedLayer) return
        const layer = selectedLayer
        if (key === "x" || key === "y")
            controller.editAnimatedProperty(layer.id, "position", key === "x" ? value : displayedPosition.x, key === "y" ? value : displayedPosition.y)
        else
            controller.editAnimatedProperty(layer.id, "scale", key === "width" ? value : displayedSize.x, key === "height" ? value : displayedSize.y)
    }
    Layout.preferredWidth: 238; Layout.fillHeight: true; color: panel.theme.panel
    component AnimatedField: PropertyField {
        id: animated
        required property string trackName
        property string trackLabel: label
        theme: panel.theme; controller: panel.controller
        targetId: panel.selectedLayer?.id ?? ""
        numberWidth: 84
        KeyframeButton {
            objectName: "inspectorKey-" + animated.fieldObjectName
            theme: animated.theme; controller: animated.controller
            clip: panel.selectedLayer
            visible: !!clip && (animated.trackName === "volume" || clip.type !== "audio")
            trackName: animated.trackName; trackLabel: animated.trackLabel
            Layout.preferredWidth: 40; Layout.minimumWidth: 40; Layout.minimumHeight: 40
        }
    }
    component AppearanceColorField: RowLayout {
        id: field
        required property string label
        required property string action
        required property string buttonName
        readonly property string trackName: action + "Color"
        readonly property color sampledColor: {
            const revision = panel.controller.projectRevision
            return panel.selectedLayer
                ? panel.controller.appearanceColorAtFrame(panel.selectedLayer.id, trackName, panel.controller.currentFrame)
                : "#26313c"
        }
        Layout.fillWidth: true
        Text { text: field.label; color: panel.theme.muted; Layout.fillWidth: true }
        Button {
            objectName: field.buttonName
            implicitWidth: 84; implicitHeight: 32
            enabled: !!panel.selectedLayer && !panel.selectedLayer.locked
            Accessible.name: "选择" + field.label
            background: Rectangle {
                radius: 4; color: panel.theme.panelDeep
                Rectangle { anchors.fill: parent; radius: parent.radius; color: field.sampledColor; border.color: panel.theme.stroke }
            }
            onClicked: panel.openLayerAction(panel.selectedLayer, field.action)
        }
        KeyframeButton {
            objectName: "inspectorKey-" + field.trackName
            theme: panel.theme; controller: panel.controller; clip: panel.selectedLayer
            trackName: field.trackName; trackLabel: field.label
            Layout.preferredWidth: 40; Layout.minimumWidth: 40; Layout.minimumHeight: 40
        }
    }
    Item {
        id: inspectorHeader
        anchors.top: parent.top
        width: parent.width
        height: panel.theme.panelHeaderHeight + 1
        PanelTitle {
            anchors.left: parent.left; anchors.leftMargin: panel.theme.panelMargin
            anchors.verticalCenter: parent.verticalCenter
            theme: panel.theme
            text: "属性"
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.theme.stroke }
    }
    ScrollView {
        id: inspectorScroll
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: inspectorHeader.bottom; anchors.bottom: parent.bottom
        anchors.margins: panel.theme.panelMargin; clip: true
        contentWidth: availableWidth
        ColumnLayout {
        width: parent.width; spacing: 10
        enabled: !panel.selectedLayer || !panel.selectedLayer.locked
        SectionLabel { theme: panel.theme; text: panel.groupSelected ? "组" : panel.selectedLayer ? "片段" : "项目" }
        Text { textFormat: Text.PlainText; text: panel.selectedLayer ? panel.selectedLayer.name : panel.controller.projectName; color: panel.theme.foreground; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !!panel.selectedLayer?.hasArtwork
            spacing: 4
            RowLayout {
                Layout.fillWidth: true
                Text { text: "选区蒙版"; color: panel.theme.muted; Layout.fillWidth: true }
                Text {
                    objectName: "clipMaskStatus"
                    text: panel.hasSelectionMask ? "已应用" : "未应用"
                    color: panel.hasSelectionMask ? panel.theme.accent : panel.theme.muted
                }
            }
            ActionButton {
                objectName: "applySelectionMask"; theme: panel.theme
                text: panel.hasSelectionMask ? "替换选区蒙版" : "应用选区蒙版"
                visible: panel.hasCanvasSelection; enabled: panel.canApplySelectionMask
                Layout.fillWidth: true; outlined: true
                onClicked: panel.applySelectionMaskRequested(panel.selectedLayer.id)
            }
            ActionButton {
                objectName: "clearClipMask"; theme: panel.theme; text: "移除选区蒙版"
                visible: panel.hasSelectionMask; Layout.fillWidth: true; outlined: true
                onClicked: panel.controller.clearLayerMask(panel.selectedLayer.id)
            }
        }
        ActionButton {
            objectName: "clipMuteButton"; theme: panel.theme; Layout.fillWidth: true
            visible: !!panel.selectedLayer?.mediaHasAudio
            text: panel.selectedLayer?.audioMuted ? "取消静音" : "静音此片段"
            outlined: true
            onClicked: panel.controller.setAudioMuted(panel.selectedLayer.id, !panel.selectedLayer.audioMuted)
        }
        ActionButton {
            objectName: "detachVideoAudio"; theme: panel.theme; Layout.fillWidth: true
            visible: panel.selectedLayer?.type === "video" && panel.selectedLayer.mediaHasAudio
            enabled: !panel.selectedLayer?.missing
            text: "分离音频"; outlined: true
            onClicked: if (!panel.controller.detachVideoAudio(panel.selectedLayer.id)) panel.mediaError()
        }
        ActionButton {
            objectName: "openAudioFades"; theme: panel.theme; Layout.fillWidth: true; outlined: true
            visible: !!panel.selectedLayer?.mediaHasAudio
            text: panel.selectedLayer?.fadeInMs || panel.selectedLayer?.fadeOutMs
                ? "渐入 " + panel.selectedLayer.fadeInMs / 1000 + " 秒 · 渐出 " + panel.selectedLayer.fadeOutMs / 1000 + " 秒"
                : "渐入渐出…"
            onClicked: panel.audioFadesRequested(panel.selectedLayer)
        }
        AnimatedField {
            trackName: "volume"; trackLabel: "音量"; label: "音量 %"; fieldObjectName: "audioVolume"
            minimum: 0; maximum: 100
            visible: !!panel.selectedLayer?.mediaHasAudio
            value: panel.animatedValue("volume", 100)
            onEdited: value => panel.controller.editAnimatedProperty(panel.selectedLayer.id, "volume", value, 0)
        }
        RowLayout {
            visible: parentPicker.count > 1
            Layout.fillWidth: true
            Text { text: "父级"; color: panel.theme.muted }
            ComboBox {
                id: parentPicker
                objectName: "layerParentPicker"
                Layout.fillWidth: true; Layout.minimumWidth: 0
                textRole: "name"; valueRole: "id"
                model: {
                    const revision = panel.controller.projectRevision
                    return panel.selectedLayer && !panel.groupSelected ? panel.controller.layerParentOptions(panel.selectedLayer.id) : []
                }
                currentIndex: model.length ? Math.max(0, indexOfValue(panel.selectedLayer?.parentId ?? "")) : -1
                onActivated: index => panel.controller.setLayerParent(panel.selectedLayer.id, valueAt(index))
                Accessible.name: "父级图层"
                contentItem: Text {
                    text: parentPicker.displayText; textFormat: Text.PlainText; color: panel.theme.foreground
                    leftPadding: 8; rightPadding: parentPicker.indicator?.width ?? 16
                    elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
                }
                delegate: ItemDelegate {
                    required property var modelData
                    required property int index
                    width: parentPicker.width
                    highlighted: parentPicker.highlightedIndex === index
                    contentItem: Text {
                        text: modelData.name; textFormat: Text.PlainText; color: panel.theme.foreground
                        elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
                    }
                }
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: panel.theme.stroke }
        RowLayout { visible: !panel.groupSelected; Layout.fillWidth: true; Text { text: "画布"; color: panel.theme.muted } Item { Layout.fillWidth: true } Text { text: panel.controller.projectWidth + " × " + panel.controller.projectHeight; color: panel.theme.foreground } }
        Text {
            Layout.fillWidth: true
            Layout.topMargin: 10
            visible: !panel.selectedLayer
            text: "选中画布或时间线中的图层以编辑属性。"
            color: panel.theme.muted
            wrapMode: Text.Wrap
        }
        TextArea {
            textFormat: TextEdit.PlainText
            id: textContent; objectName: "layerText"; readonly property bool isPropertyInput: true
            property string editingId: ""
            property string acceptedText: ""
            property bool limitExceeded: false
            readonly property string targetId: panel.selectedLayer?.id ?? ""
            onTargetIdChanged: {
                limitExceeded = false
                if (editingId && editingId !== targetId) {
                    editingId = ""
                    focus = false
                }
            }
            Layout.fillWidth: true; Layout.preferredHeight: 75; visible: !!panel.selectedLayer && panel.selectedLayer.type === "text"
            color: panel.theme.foreground; wrapMode: TextEdit.Wrap; selectByMouse: true
            background: Rectangle { color: panel.theme.panelDeep; radius: 4; border.color: textContent.activeFocus ? panel.theme.accent : panel.theme.stroke }
            Binding { target: textContent; property: "text"; value: panel.selectedLayer && panel.selectedLayer.type === "text" ? panel.selectedLayer.text : ""; when: !textContent.editingId; restoreMode: Binding.RestoreNone }
            onTextChanged: {
                if (!editingId || text === acceptedText) return
                if (length > panel.controller.maximumLayerTextLength) {
                    const caret = Math.min(cursorPosition, acceptedText.length)
                    text = acceptedText
                    cursorPosition = caret
                    limitExceeded = true
                } else {
                    acceptedText = text
                    limitExceeded = false
                }
            }
            function commitValue() {
                const layer = panel.selectedLayer
                if (layer && layer.id === editingId && layer.type === "text")
                    panel.controller.setLayerTextContent(editingId, text)
            }
            onActiveFocusChanged: {
                if (activeFocus) { acceptedText = text; editingId = targetId }
                else {
                    commitValue()
                    editingId = ""
                }
            }
        }
        Text {
            objectName: "layerTextLimitNotice"
            visible: textContent.visible && textContent.limitExceeded
            text: "文字超出单个图层的长度限制，本次输入未添加。请缩短文字或分到其他图层。"
            Layout.fillWidth: true; wrapMode: Text.Wrap; color: panel.theme.danger
        }
        AnimatedField {
            trackName: "fontSize"; label: "字号"; fieldObjectName: "fontSize"
            minimum: 1; maximum: 10000; visible: panel.selectedLayer?.type === "text"
            value: panel.animatedValue("fontSize", 72)
            onEdited: value => { if (panel.selectedLayer) panel.controller.editAnimatedProperty(panel.selectedLayer.id, "fontSize", value) }
        }
        RowLayout {
            visible: panel.selectedLayer?.type === "text"
            Layout.fillWidth: true
            Text { text: "字体"; color: panel.theme.muted }
            FontPicker {
                theme: panel.theme
                targetId: panel.selectedLayer?.id ?? ""
                family: panel.selectedLayer?.fontFamily ?? ""
                layerText: panel.selectedLayer?.text ?? ""
                Layout.fillWidth: true; Layout.minimumWidth: 0
                onFamilyChosen: family => {
                    const layer = panel.selectedLayer
                    if (layer && layer.id === targetId)
                        panel.controller.setLayerTypography(layer.id, family, layer.letterSpacing, layer.lineSpacing)
                }
            }
        }
        PropertyField {
            theme: panel.theme; controller: panel.controller; label: "字距"; fieldObjectName: "letterSpacing"
            targetId: panel.selectedLayer?.id ?? ""; visible: panel.selectedLayer?.type === "text"
            minimum: -1000; maximum: 1000; value: panel.selectedLayer?.letterSpacing ?? 0
            onEdited: value => {
                const layer = panel.selectedLayer
                panel.controller.setLayerTypography(layer.id, layer.fontFamily, value, layer.lineSpacing)
            }
        }
        PropertyField {
            theme: panel.theme; controller: panel.controller; label: "附加行距"; fieldObjectName: "lineSpacing"
            targetId: panel.selectedLayer?.id ?? ""; visible: panel.selectedLayer?.type === "text"
            minimum: -1000; maximum: 1000; value: panel.selectedLayer?.lineSpacing ?? 0
            onEdited: value => {
                const layer = panel.selectedLayer
                panel.controller.setLayerTypography(layer.id, layer.fontFamily, layer.letterSpacing, value)
            }
        }
        Repeater {
            model: panel.groupSelected ? [
                ["groupTrackCount", "图层数", String(panel.groupSummary.tracks ?? 0)],
                ["groupClipCount", "片段数", String(panel.groupSummary.clips ?? 0)],
                ["groupCoveredDuration", "出现时长", Number(((panel.groupSummary.coveredMs ?? 0) / 1000).toFixed(3)) + " 秒"]
            ] : []
            RowLayout {
                required property var modelData
                Layout.fillWidth: true; Layout.preferredHeight: 30
                Text { text: parent.modelData[1]; color: panel.theme.muted; Layout.fillWidth: true }
                Text {
                    objectName: parent.modelData[0]
                    text: parent.modelData[2]
                    color: panel.theme.foreground
                    font.family: panel.theme.displayFont
                }
            }
        }
        AnimatedField { trackName: "position"; trackLabel: "位置（X、Y）"; label: "位置 X"; fieldObjectName: "geometryX"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.displayedPosition.x; onEdited: value => panel.updateValue("x", value) }
        AnimatedField { trackName: "position"; trackLabel: "位置（X、Y）"; label: "位置 Y"; fieldObjectName: "geometryY"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.displayedPosition.y; onEdited: value => panel.updateValue("y", value) }
        ColumnLayout {
            Layout.fillWidth: true
            readonly property string easing: {
                const revision = panel.controller.projectRevision
                return !panel.groupSelected && panel.selectedLayer
                    ? panel.controller.positionKeyEasing(panel.selectedLayer.id, panel.controller.currentFrame) : ""
            }
            id: positionEasing
            visible: easing.length > 0
            Text { text: "到此位置关键帧的缓动"; color: panel.theme.muted; font.pixelSize: 12 }
            ComboBox {
                objectName: "keyframeEasing"
                Layout.fillWidth: true
                readonly property var presets: panel.controller.easingPresets()
                model: presets; textRole: "label"; valueRole: "id"
                enabled: !!panel.selectedLayer && !panel.selectedLayer.locked
                currentIndex: presets.findIndex(preset => preset.id === positionEasing.easing)
                displayText: positionEasing.easing.startsWith("bezier:") || positionEasing.easing.startsWith("bezier-chain:")
                    ? "自定义贝塞尔" : currentText
                onActivated: index => panel.controller.setPositionKeyEasing(panel.selectedLayer.id, panel.controller.currentFrame, presets[index].id)
            }
            ActionButton {
                theme: panel.theme; text: "编辑缓动曲线"; Layout.fillWidth: true
                enabled: !!panel.selectedLayer && !panel.selectedLayer.locked
                onClicked: positionCurve.edit(panel.selectedLayer.id, "position", panel.controller.currentFrame)
            }
        }
        AnimatedField { trackName: "depth"; label: "深度 Z"; fieldObjectName: "geometryDepth"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.animatedValue("depth", 0); onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerDepth(panel.selectedLayer.id, value) } }
        AnimatedField {
            trackName: "uniformScale"; label: "等比缩放 %"; fieldObjectName: "nullScale"; minimum: 0.1; maximum: 100000
            visible: panel.nullSelected
            value: panel.animatedValue("uniformScale", 1) * 100
            onEdited: value => panel.controller.editAnimatedProperty(panel.selectedLayer.id, "uniformScale", value / 100, 0)
        }
        AnimatedField { trackName: "rotation"; label: "旋转（°）"; fieldObjectName: "rotation"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.animatedValue("rotation", 0); onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerRotation(panel.selectedLayer.id, value) } }
        AnimatedField { trackName: "opacity"; trackLabel: "不透明度"; label: "不透明度 %"; fieldObjectName: "opacity"; minimum: 0; maximum: 100; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.animatedValue("opacity", 100); onEdited: value => { if (panel.selectedLayer) panel.controller.editAnimatedProperty(panel.selectedLayer.id, "opacity", value, 0) } }
        AnimatedField { trackName: "scale"; trackLabel: "缩放（宽高）"; label: "宽度"; fieldObjectName: "geometryWidth"; minimum: 0.1; maximum: 1000000; visible: panel.showSizeFields; value: panel.displayedSize.x; onEdited: value => panel.updateValue("width", value) }
        AnimatedField { trackName: "scale"; trackLabel: "缩放（宽高）"; label: "高度"; fieldObjectName: "geometryHeight"; minimum: 0.1; maximum: 1000000; visible: panel.showSizeFields; value: panel.displayedSize.y; onEdited: value => panel.updateValue("height", value) }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "锚点 X"; fieldObjectName: "anchorX"; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.selectedLayer ? panel.selectedLayer.anchorRelativeX * panel.displayedSize.x * panel.textScale : 0; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerAnchor(panel.selectedLayer.id, value, panel.selectedLayer.anchorRelativeY * panel.displayedSize.y * panel.textScale) } }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "锚点 Y"; fieldObjectName: "anchorY"; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.selectedLayer ? panel.selectedLayer.anchorRelativeY * panel.displayedSize.y * panel.textScale : 0; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerAnchor(panel.selectedLayer.id, panel.selectedLayer.anchorRelativeX * panel.displayedSize.x * panel.textScale, value) } }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "边数"; fieldObjectName: "polygonSides"; minimum: 3; maximum: 64; visible: !panel.groupSelected && !!panel.selectedLayer && panel.selectedLayer.type === "polygon"; value: panel.selectedLayer ? panel.selectedLayer.polygonSides : 5; onEdited: value => { if (panel.selectedLayer) panel.controller.setPolygonSides(panel.selectedLayer.id, Math.round(value)) } }
        AnimatedField { trackName: "fov"; label: "视场角"; fieldObjectName: "cameraFov"; minimum: 1; maximum: 179; visible: panel.selectedLayer && panel.selectedLayer.type === "camera"; value: panel.animatedValue("fov", 60); onEdited: value => { if (panel.selectedLayer) panel.controller.setCameraFov(panel.selectedLayer.id, value) } }
        RowLayout {
            Layout.fillWidth: true; visible: panel.selectedLayer && panel.selectedLayer.type === "camera"
            Text { text: "投影"; color: panel.theme.muted; Layout.fillWidth: true }
            ComboBox {
                model: ["透视", "正交"]; currentIndex: panel.selectedLayer && !panel.selectedLayer.perspective ? 1 : 0
                onActivated: index => { if (panel.selectedLayer) panel.controller.setCameraPerspective(panel.selectedLayer.id, index === 0) }
            }
        }
        ActionButton {
            objectName: "defaultCameraButton"; theme: panel.theme; Layout.fillWidth: true; outlined: true
            visible: panel.selectedLayer?.type === "camera"
            readonly property bool assigned: visible && panel.controller.defaultCameraId === panel.selectedLayer.id
            text: assigned ? "取消默认镜头" : "设为默认镜头"
            onClicked: panel.controller.setDefaultCamera(assigned ? "" : panel.selectedLayer.id)
        }
        Repeater {
            model: panel.selectedLayer && panel.selectedLayer.type === "camera" ? [
                ["focusDistance", "对焦距离", 0, 1000000], ["focusRange", "清晰范围", 0, 1000000], ["blur", "失焦模糊", 0, 100],
                ["fogStart", "雾起始距离", 0, 1000000], ["fogRange", "雾过渡范围", 1, 1000000], ["fog", "雾强度 %", 0, 100]
            ] : []
            AnimatedField {
                required property var modelData
                trackName: modelData[0]
                label: modelData[1]; fieldObjectName: "camera-" + modelData[0]; minimum: modelData[2]; maximum: modelData[3]
                value: panel.animatedValue(trackName, 0)
                onEdited: value => { if (panel.selectedLayer) panel.controller.setCameraEffect(panel.selectedLayer.id, modelData[0], value) }
            }
        }
        RowLayout {
            Layout.fillWidth: true; visible: !panel.groupSelected && !!panel.selectedLayer && panel.selectedLayer.type === "camera"
            readonly property color displayedFog: {
                const revision = panel.controller.projectRevision
                return visible ? panel.controller.fogColorAtFrame(panel.selectedLayer.id, panel.controller.currentFrame) : "white"
            }
            id: fogColorRow
            Text { text: "雾颜色"; color: panel.theme.muted; Layout.fillWidth: true }
            Button {
                implicitWidth: 84; implicitHeight: 32
                background: Rectangle { radius: 4; color: fogColorRow.displayedFog; border.color: "#53616a" }
                onClicked: { colorDialog.targetId = panel.selectedLayer.id; colorDialog.targetProperty = "fog"; colorDialog.openColor(fogColorRow.displayedFog, "选择雾颜色") }
            }
            KeyframeButton {
                objectName: "inspectorKey-camera-fogColor"
                theme: panel.theme; controller: panel.controller; clip: panel.selectedLayer
                trackName: "fogColor"; trackLabel: "雾颜色"
                Layout.preferredWidth: 40; Layout.minimumWidth: 40; Layout.minimumHeight: 40
            }
        }
        AppearanceColorField {
            label: "填充颜色"; action: "fill"; buttonName: "openFillColor"
            visible: !!panel.selectedLayer?.hasEditableFill
        }
        AppearanceColorField {
            label: "描边颜色"; action: "stroke"; buttonName: "openStrokeColor"
            visible: !!panel.selectedLayer?.hasEditableStroke
        }
        AnimatedField {
            trackName: "strokeWidth"; label: "描边粗细"; fieldObjectName: "strokeWidth"
            minimum: 0; maximum: 10000; visible: !!panel.selectedLayer?.hasEditableStroke
            value: panel.animatedValue("strokeWidth", 0)
            onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerStrokeWidth(panel.selectedLayer.id, value) }
        }
        Text { text: "原始素材未找到，请重新关联"; color: "#eac894"; wrapMode: Text.Wrap; Layout.fillWidth: true; visible: !!panel.selectedLayer?.missing }
        ActionButton {
            objectName: panel.selectedLayer?.isMedia ? "relinkMedia" : "relinkImage"
            theme: panel.theme; text: panel.selectedLayer?.isMedia ? "重新关联音视频" : "重新关联图片"; Layout.fillWidth: true
            visible: !!panel.selectedLayer && (panel.selectedLayer.isMedia || panel.selectedLayer.type === "image" || panel.selectedLayer.type === "svg")
            onClicked: panel.openLayerAction(panel.selectedLayer, "relink")
        }
        ActionButton {
            objectName: "convertSvg"; theme: panel.theme; text: "转换为可编辑路径"; Layout.fillWidth: true
            visible: !panel.groupSelected && !!panel.selectedLayer && panel.selectedLayer.type === "svg" && !panel.selectedLayer.missing
            ToolTip.visible: hovered; ToolTip.text: "仅支持单个简单路径；复杂 SVG 将保持原样"
            onClicked: if (!panel.controller.convertSvgToPath(panel.selectedLayer.id)) panel.mediaError()
        }
        SectionLabel { theme: panel.theme; text: "路径动画"; visible: !!panel.selectedLayer?.hasArtwork }
        PathGuideControls {
            theme: panel.theme; controller: panel.controller; clip: panel.selectedLayer
            visible: !!clip?.hasArtwork
        }
        AnimatedField {
            trackName: "pathProgress"; label: "路径进度 %"; fieldObjectName: "pathProgress"
            minimum: 0; maximum: 100
            visible: !!panel.selectedLayer?.pathGuideId
            value: panel.animatedValue(trackName, 0)
            onEdited: value => panel.controller.editAnimatedProperty(panel.selectedLayer.id, trackName, value)
        }
        AnimatedField {
            trackName: "drawProgress"; label: "描线进度 %"; fieldObjectName: "drawProgress"
            minimum: 0; maximum: 100
            visible: panel.selectedLayer?.type === "path"
            value: panel.animatedValue(trackName, 100)
            onEdited: value => panel.controller.editAnimatedProperty(panel.selectedLayer.id, trackName, value)
        }
        LayerCompositingControls {
            theme: panel.theme; controller: panel.controller; clip: panel.selectedLayer
            visible: !!clip?.hasArtwork
        }
        LayerEffectsPanel {
            theme: panel.theme; controller: panel.controller; clip: panel.selectedLayer
            visible: !!clip?.hasArtwork
        }
        Item { Layout.fillHeight: true }
        }
    }
    EasingDialog { id: positionCurve; theme: panel.theme; controller: panel.controller }
    ColorPickerDialog {
        id: colorDialog; theme: panel.theme; parent: Overlay.overlay; anchors.centerIn: parent
        property string targetId: ""
        property string targetProperty: ""
        showAlpha: targetProperty === "fill" || targetProperty === "stroke"
        onColorChosen: color => {
            if (targetProperty === "fill") panel.controller.setLayerColor(targetId, color)
            else if (targetProperty === "fog") panel.controller.setFogColor(targetId, color)
            else if (targetProperty === "stroke") panel.controller.setLayerStrokeColor(targetId, color)
        }
    }
    FileDialog {
        id: relinkDialog; property string targetId: ""; property bool media: false
        title: "选择要关联的素材"; fileMode: FileDialog.OpenFile
        nameFilters: [media ? "音视频 (*.mp4 *.mov *.m4a *.mp3 *.wav)" : "图片及 SVG (*.png *.jpg *.jpeg *.bmp *.webp *.svg)", "所有文件 (*)"]
        onAccepted: {
            const id = targetId, file = selectedFile
            if (media) panel.mediaTools.requireTools(() => { if (!panel.controller.relinkMedia(id, file, false)) panel.mediaError() })
            else if (!panel.controller.relinkImage(id, file)) panel.mediaError()
        }
    }
}
