import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Rectangle {
    id: panel
    required property var theme
    required property var controller
    required property var selectedLayer
    signal mediaError()
    signal audioFadesRequested(var layer)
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
            colorDialog.openColor(action === "fill" ? layer.color : layer.strokeColor, action === "fill" ? "选择填充颜色" : "选择描边颜色")
        } else {
            inspectorScroll.contentItem.contentY = 0
            inspectorScroll.forceActiveFocus()
        }
    }
    readonly property bool groupSelected: !!selectedLayer && selectedLayer.type === "group"
    readonly property bool nullSelected: selectedLayer?.type === "null"
    readonly property point displayedPosition: {
        const revision = controller.projectRevision
        return displayPoint(selectedLayer ? controller.positionAtFrame(selectedLayer.id, controller.currentFrame) : null)
    }
    readonly property point displayedSize: displayPoint(selectedLayer ? controller.propertyAtFrame(selectedLayer.id, "scale", controller.currentFrame) : null)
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
        SectionLabel { theme: panel.theme; text: panel.selectedLayer ? "已选图层" : "项目" }
        Text { textFormat: Text.PlainText; text: panel.selectedLayer ? panel.selectedLayer.name : panel.controller.projectName; color: panel.theme.foreground; font.pixelSize: 14; font.bold: true; Layout.fillWidth: true; elide: Text.ElideRight }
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
        RowLayout { Layout.fillWidth: true; Text { text: "画布"; color: panel.theme.muted } Item { Layout.fillWidth: true } Text { text: panel.controller.projectWidth + " × " + panel.controller.projectHeight; color: panel.theme.foreground } }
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
                    panel.controller.setLayerText(editingId, text, layer.fontSize)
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
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "字号"; fieldObjectName: "fontSize"; minimum: 1; maximum: 10000; visible: !!panel.selectedLayer && panel.selectedLayer.type === "text"; value: panel.selectedLayer ? panel.selectedLayer.fontSize : 72; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerText(panel.selectedLayer.id, panel.selectedLayer.text, value) } }
        Repeater {
            model: panel.groupSelected ? [["位置 X", "groupX", "position"], ["位置 Y", "groupY", "position"],
                ["等比缩放 %", "groupScale", "uniformScale"], ["旋转（°）", "groupAngle", "rotation"]] : []
            AnimatedField {
                required property var modelData
                readonly property string field: modelData[1]
                trackName: modelData[2]
                trackLabel: trackName === "position" ? "位置（X、Y）" : label
                fieldObjectName: field; label: modelData[0]
                minimum: field === "groupScale" ? 0.1 : -1000000
                maximum: field === "groupScale" ? 100000 : 1000000
                value: field === "groupX" ? panel.displayedPosition.x : field === "groupY" ? panel.displayedPosition.y
                    : panel.animatedValue(trackName, 0) * (field === "groupScale" ? 100 : 1)
                onEdited: value => {
                    const group = panel.selectedLayer
                    if (!panel.groupSelected) return
                    if (trackName === "position") panel.updateValue(field === "groupX" ? "x" : "y", value)
                    else panel.controller.editAnimatedProperty(group.id, trackName, field === "groupScale" ? value / 100 : value, 0)
                }
            }
        }
        AnimatedField { trackName: "position"; trackLabel: "位置（X、Y）"; label: "位置 X"; fieldObjectName: "geometryX"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.displayedPosition.x; onEdited: value => panel.updateValue("x", value) }
        AnimatedField { trackName: "position"; trackLabel: "位置（X、Y）"; label: "位置 Y"; fieldObjectName: "geometryY"; visible: !panel.groupSelected && !!panel.selectedLayer; value: panel.displayedPosition.y; onEdited: value => panel.updateValue("y", value) }
        ColumnLayout {
            Layout.fillWidth: true
            visible: !panel.groupSelected && !!panel.selectedLayer && panel.controller.hasPositionKeyframe(panel.selectedLayer.id, panel.controller.currentFrame)
            Text { text: "到此位置关键帧的缓动"; color: panel.theme.muted; font.pixelSize: 12 }
            ComboBox {
                objectName: "keyframeEasing"
                Layout.fillWidth: true
                property var easingValues: ["linear", "ease-in", "ease-out", "ease-in-out"]
                model: ["线性", "缓入", "缓出", "缓入缓出"]
                currentIndex: panel.selectedLayer ? Math.max(0, easingValues.indexOf(panel.controller.positionKeyEasing(panel.selectedLayer.id, panel.controller.currentFrame))) : 0
                onActivated: index => { if (panel.selectedLayer) panel.controller.setPositionKeyEasing(panel.selectedLayer.id, panel.controller.currentFrame, easingValues[index]) }
            }
            ActionButton {
                theme: panel.theme; text: "编辑缓动曲线"; Layout.fillWidth: true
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
        AnimatedField { trackName: "scale"; trackLabel: "缩放（宽高）"; label: "宽度"; fieldObjectName: "geometryWidth"; minimum: 0.1; maximum: 1000000; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.displayedSize.x; onEdited: value => panel.updateValue("width", value) }
        AnimatedField { trackName: "scale"; trackLabel: "缩放（宽高）"; label: "高度"; fieldObjectName: "geometryHeight"; minimum: 0.1; maximum: 1000000; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.displayedSize.y; onEdited: value => panel.updateValue("height", value) }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "锚点 X"; fieldObjectName: "anchorX"; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.selectedLayer ? panel.selectedLayer.anchorRelativeX * panel.displayedSize.x : 0; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerAnchor(panel.selectedLayer.id, value, panel.selectedLayer.anchorRelativeY * panel.displayedSize.y) } }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "锚点 Y"; fieldObjectName: "anchorY"; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera"; value: panel.selectedLayer ? panel.selectedLayer.anchorRelativeY * panel.displayedSize.y : 0; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerAnchor(panel.selectedLayer.id, panel.selectedLayer.anchorRelativeX * panel.displayedSize.x, value) } }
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
                ["focusDistance", "对焦距离", 0, 1000000], ["focusRange", "清晰范围", 0, 1000000], ["blur", "失焦模糊", 0, 48],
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
        RowLayout {
            Layout.fillWidth: true; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera" && panel.selectedLayer.type !== "image" && panel.selectedLayer.type !== "svg"
            Text { text: "填充颜色"; color: panel.theme.muted; Layout.fillWidth: true }
            Button {
                objectName: "openFillColor"
                enabled: panel.selectedLayer !== null
                implicitWidth: 96; implicitHeight: 32
                background: Rectangle { radius: 4; color: panel.selectedLayer ? panel.selectedLayer.color : "#26313c"; border.color: "#53616a" }
                onClicked: { colorDialog.targetId = panel.selectedLayer.id; colorDialog.targetProperty = "fill"; colorDialog.openColor(panel.selectedLayer.color, "选择填充颜色") }
            }
        }
        PropertyField { theme: panel.theme; controller: panel.controller; targetId: panel.selectedLayer ? panel.selectedLayer.id : ""; label: "描边粗细"; fieldObjectName: "strokeWidth"; minimum: 0; maximum: 10000; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera" && panel.selectedLayer.type !== "image" && panel.selectedLayer.type !== "svg" && panel.selectedLayer.type !== "text"; value: panel.selectedLayer ? panel.selectedLayer.strokeWidth : 0; onEdited: value => { if (panel.selectedLayer) panel.controller.setLayerStroke(panel.selectedLayer.id, panel.selectedLayer.strokeColor, value) } }
        RowLayout {
            Layout.fillWidth: true; visible: !panel.groupSelected && !!panel.selectedLayer && !panel.nullSelected && panel.selectedLayer.type !== "camera" && panel.selectedLayer.type !== "image" && panel.selectedLayer.type !== "svg" && panel.selectedLayer.type !== "text"
            Text { text: "描边颜色"; color: panel.theme.muted; Layout.fillWidth: true }
            Button {
                objectName: "openStrokeColor"; implicitWidth: 96; implicitHeight: 32
                background: Rectangle { radius: 4; color: panel.selectedLayer ? panel.selectedLayer.strokeColor : "#26313c"; border.color: "#53616a" }
                onClicked: { colorDialog.targetId = panel.selectedLayer.id; colorDialog.targetProperty = "stroke"; colorDialog.openColor(panel.selectedLayer.strokeColor, "选择描边颜色") }
            }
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
        onColorChosen: color => {
            if (targetProperty === "fill") panel.controller.setLayerColor(targetId, color)
            else if (targetProperty === "fog") panel.controller.setFogColor(targetId, color)
            else {
                const layers = panel.controller.layers
                for (let i = 0; i < layers.length; ++i)
                    if (layers[i].id === targetId) { panel.controller.setLayerStroke(targetId, color, layers[i].strokeWidth); break }
            }
        }
    }
    FileDialog {
        id: relinkDialog; property string targetId: ""; property bool media: false
        title: "选择要关联的素材"; fileMode: FileDialog.OpenFile
        nameFilters: [media ? "音视频 (*.mp4 *.mov *.m4a *.mp3 *.wav)" : "图片及 SVG (*.png *.jpg *.jpeg *.bmp *.webp *.svg)", "所有文件 (*)"]
        onAccepted: {
            const accepted = media ? panel.controller.relinkMedia(targetId, selectedFile, false)
                                   : panel.controller.relinkImage(targetId, selectedFile)
            if (!accepted) panel.mediaError()
        }
    }
}
