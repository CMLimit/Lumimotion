import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Shapes
import LumiMotion.Native 1.0

Rectangle {
    id: panel
    required property var theme
    required property var controller
    required property string activeTool
    property var renderJob: null
    property bool spaceShortcutEnabled: true
    readonly property bool exporting: !!renderJob && renderJob.busy
    property alias outputCanvas: canvas
    function endEraser() { drawingOverlay.endEraser() }
    function clearSelection() { selectionOverlay.clearSelection() }
    readonly property bool canEditBitmapSelection: selectionOverlay.canEditPixels
    function deleteBitmapSelection() { selectionOverlay.deletePixels() }
    function selectCanvas() { selectionOverlay.selectCanvas() }
    function fitCanvas() { previewArea.fit() }
    function zoomCanvas(steps) { previewArea.zoomBy(steps) }
    readonly property bool canApplySelectionMask: {
        if (!hasCanvasSelection || !selectedLayer?.hasArtwork || selectedLayer.locked) return false
        const revision = controller.projectRevision, frame = controller.currentFrame
        return !!controller.projectedLayer(selectedLayer.id, frame).visible
    }
    function applySelectionMask(id = controller.selectedId) {
        if (hasCanvasSelection && id)
            controller.setLayerMask(id, selectionOverlay.canvasPoints(controller.projectWidth, controller.projectHeight))
    }
    signal moveToolRequested()
    signal mediaError()
    signal layerContextRequested(string layerId, point position)
    signal importRequested()
    readonly property bool hasCanvasSelection: selectionOverlay.selection !== null
    property string pathEditingId: ""
    property int selectedPoint: 0
    property string textEditId: ""
    function finishTextEdit() { canvasTextEditor?.item?.commit() }
    function editTextAt(x, y) {
        if (controller.playing) controller.togglePlayback()
        finishTextEdit()
        const point = Qt.point(x, y)
        for (let i = artworkItems.count - 1; i >= 0; --i) {
            const shape = artworkItems.itemAt(i)
            if (!shape || !shape.visible || shape.modelData.type !== "text") continue
            const local = shape.mapFromItem(canvas, x, y), bounds = shape.editBounds
            if (local.x < bounds.x || local.y < bounds.y
                || local.x > bounds.x + bounds.width || local.y > bounds.y + bounds.height) continue
            controller.selectLayer(shape.modelData.id)
            if (!shape.modelData.locked) startTextEdit(shape, point, false)
            return
        }
        const world = controller.worldFromCanvas(x / canvas.scaleFactor, y / canvas.scaleFactor)
        if (world.x === undefined || !controller.createTextAt(world.x, world.y)) return
        const id = controller.selectedId
        Qt.callLater(() => {
            if (panel.activeTool !== "text" || panel.controller.selectedId !== id) return
            const shape = compositor.itemForLayer(id)
            if (shape) panel.startTextEdit(shape, point, true)
        })
    }
    function startTextEdit(shape, point, created) {
        canvasTextEditor.targetShape = shape
        textEditId = shape.modelData.id
        if (canvasTextEditor.item) canvasTextEditor.item.start(shape.modelData.text, point, created)
        else closeTextEdit()
    }
    function closeTextEdit() {
        textEditId = ""
        canvasTextEditor.targetShape = null
    }
    function runLayerAction(id, action) {
        controller.selectLayer(id)
        if (action === "mask") applySelectionMask(id)
        else if (action === "anchors") {
            if (activeTool !== "move") moveToolRequested()
            pathEditingId = pathEditingId === id ? "" : id
            selectedPoint = 0
        }
    }
    function editPathPoint(layerId, index, action) {
        selectedPoint = index
        if (action === "insert" && controller.insertVectorPoint(layerId, index)) selectedPoint++
        else if (action === "remove" && controller.removeVectorPoint(layerId, index)) selectedPoint = Math.max(0, index - 1)
        else if (action === "smooth" || action === "corner") controller.setVectorSmooth(layerId, index, action === "smooth")
    }
    StyledMenu {
        id: pointMenu; theme: panel.theme; objectName: "pathPointContextMenu"
        property string layerId: ""
        property int pointIndex: 0
        property bool allowInsert: false
        property bool allowRemove: false
        StyledMenuItem { theme: panel.theme; text: "在此点后插入锚点"; enabled: pointMenu.allowInsert; onTriggered: panel.editPathPoint(pointMenu.layerId, pointMenu.pointIndex, "insert") }
        StyledMenuItem { theme: panel.theme; text: "删除锚点"; enabled: pointMenu.allowRemove; onTriggered: panel.editPathPoint(pointMenu.layerId, pointMenu.pointIndex, "remove") }
        StyledMenuItem { theme: panel.theme; text: "转换为平滑点"; onTriggered: panel.editPathPoint(pointMenu.layerId, pointMenu.pointIndex, "smooth") }
        StyledMenuItem { theme: panel.theme; text: "转换为直线点"; onTriggered: panel.editPathPoint(pointMenu.layerId, pointMenu.pointIndex, "corner") }
    }
    readonly property bool shaderMaskSupported: panel.GraphicsInfo.api !== GraphicsInfo.Software
    readonly property bool eraserActive: activeTool === "eraser" || activeTool === "localEraser"
    readonly property var activeCamera: {
        const revision = controller.projectRevision
        return controller.activeCameraAtFrame(controller.currentFrame)
    }
    onActiveToolChanged: {
        if (activeTool !== "move") pathEditingId = ""
        if (activeTool !== "text") finishTextEdit()
    }
    readonly property var selectedLayer: controller.selectedLayerData ?? null
    Layout.fillWidth: true; Layout.fillHeight: true; color: panel.theme.stage
    ColumnLayout {
        anchors.fill: parent; spacing: 0
        Rectangle {
            Layout.fillWidth: true; height: panel.theme.panelHeaderHeight + 1; color: panel.theme.panel
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: panel.theme.stroke }
            RowLayout {
                anchors.fill: parent; anchors.leftMargin: panel.theme.panelMargin; anchors.rightMargin: panel.theme.panelMargin
                PanelTitle { text: "预览"; theme: panel.theme }
                Text {
                    objectName: "activeCameraLabel"
                    visible: !!panel.activeCamera.id
                    text: panel.activeCamera.fallback ? "默认 · " + panel.activeCamera.name : (panel.activeCamera.name ?? "")
                    textFormat: Text.PlainText; elide: Text.ElideRight
                    Layout.maximumWidth: 120; color: panel.theme.cameraInk
                }
                Item { Layout.fillWidth: true }
                Text {
                    visible: panel.activeTool === "localEraser" && (!panel.selectedLayer?.vectorBrush || panel.selectedLayer.locked)
                    text: "请选择可编辑的画笔图层"
                    color: panel.theme.muted
                }
                ActionButton { theme: panel.theme; text: "取消选区"; visible: selectionOverlay.selection !== null; onClicked: selectionOverlay.clearSelection() }
                Text { text: panel.eraserActive ? "橡皮大小" : "画笔大小"; visible: panel.activeTool === "brush" || panel.eraserActive; color: panel.theme.muted }
                SpinBox { visible: panel.activeTool === "brush" || panel.eraserActive; from: 1; to: 500; value: panel.controller.brushWidth; editable: true; onValueModified: panel.controller.brushWidth = value }
                ActionButton {
                    objectName: "togglePathEditing"; theme: panel.theme
                    visible: !!panel.selectedLayer && panel.selectedLayer.type === "path"
                    text: panel.pathEditingId === panel.controller.selectedId ? "完成锚点编辑" : "编辑路径锚点"
                    onClicked: panel.runLayerAction(panel.controller.selectedId, "anchors")
                }
                ActionButton {
                    objectName: "insertPathPoint"; theme: panel.theme; text: "+ 锚点"
                    visible: !!panel.selectedLayer && panel.pathEditingId === panel.controller.selectedId && panel.selectedLayer.type === "path"
                    onClicked: if (panel.controller.insertVectorPoint(panel.pathEditingId, panel.selectedPoint)) panel.selectedPoint++
                }
                ActionButton {
                    objectName: "removePathPoint"; theme: panel.theme; text: "− 锚点"
                    visible: !!panel.selectedLayer && panel.pathEditingId === panel.controller.selectedId && panel.selectedLayer.type === "path"
                    enabled: visible && panel.selectedLayer.pathPoints.length > (panel.selectedLayer.pathClosed ? 3 : 2)
                    onClicked: if (panel.controller.removeVectorPoint(panel.pathEditingId, panel.selectedPoint)) panel.selectedPoint = Math.max(0, panel.selectedPoint - 1)
                }
                ActionButton {
                    objectName: "smoothPathPoint"; theme: panel.theme; text: "平滑"
                    visible: !!panel.selectedLayer && panel.pathEditingId === panel.controller.selectedId && panel.selectedLayer.type === "path"
                    onClicked: panel.controller.setVectorSmooth(panel.pathEditingId, panel.selectedPoint, true)
                    ToolTip.visible: hovered; ToolTip.text: "为选中锚点添加曲线手柄"
                }
                ActionButton {
                    objectName: "cornerPathPoint"; theme: panel.theme; text: "直线"
                    visible: !!panel.selectedLayer && panel.pathEditingId === panel.controller.selectedId && panel.selectedLayer.type === "path"
                    onClicked: panel.controller.setVectorSmooth(panel.pathEditingId, panel.selectedPoint, false)
                    ToolTip.visible: hovered; ToolTip.text: "移除选中锚点的曲线手柄"
                }
                Text {
                    text: panel.controller.projectWidth + " × " + panel.controller.projectHeight
                    color: panel.theme.muted
                    font.family: panel.theme.displayFont
                    font.pixelSize: 13
                }
            }
        }
        CanvasViewport {
            id: previewArea
            theme: panel.theme
            projectSize: Qt.size(panel.controller.projectWidth, panel.controller.projectHeight)
            exporting: panel.exporting
            captureScale: canvas.scaleFactor
            spaceShortcutEnabled: panel.spaceShortcutEnabled
            onPlaybackToggleRequested: panel.controller.togglePlayback()
            Layout.fillWidth: true; Layout.fillHeight: true
            Rectangle {
                anchors.fill: canvas
                anchors.margins: -7
                radius: 3
                color: panel.theme.frame
                border.color: panel.theme.stroke
            }
            Canvas {
                anchors.fill: canvas
                anchors.margins: -14
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.strokeStyle = panel.theme.muted
                    ctx.globalAlpha = 0.45
                    ctx.lineWidth = 1
                    const corners = [[5, 5, 1, 1], [width - 5, 5, -1, 1],
                                     [5, height - 5, 1, -1], [width - 5, height - 5, -1, -1]]
                    ctx.beginPath()
                    for (const [x, y, dx, dy] of corners) {
                        ctx.moveTo(x, y + dy * 9)
                        ctx.lineTo(x, y)
                        ctx.lineTo(x + dx * 9, y)
                    }
                    ctx.stroke()
                }
            }
            Rectangle {
                id: canvas
                objectName: "compositeCanvas"
                readonly property real scaleFactor: panel.exporting ? Math.min(
                    4096 / Math.max(panel.controller.projectWidth, panel.controller.projectHeight),
                    Math.max(panel.renderJob.frameSize.width / panel.controller.projectWidth,
                             panel.renderJob.frameSize.height / panel.controller.projectHeight)) : previewArea.fitScale
                width: panel.controller.projectWidth * scaleFactor
                    * (panel.exporting ? panel.renderJob.captureSize.width / panel.renderJob.frameSize.width : 1)
                height: panel.controller.projectHeight * scaleFactor
                    * (panel.exporting ? panel.renderJob.captureSize.height / panel.renderJob.frameSize.height : 1)
                anchors.centerIn: parent
                color: panel.exporting ? panel.renderJob.captureBackground : "#f0f1f1"
                clip: true
                border.color: panel.theme.stroke; border.width: panel.exporting || panel.activeTool === "eyedropper" ? 0 : 1
                LayerCompositor {
                    id: compositor
                    anchors.fill: parent
                    layerData: panel.controller.layers
                    layerItems: artworkItems
                    accelerated: panel.shaderMaskSupported
                }
                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton && !panel.exporting) canvasMenu.popup()
                        else if (mouse.button === Qt.LeftButton) panel.controller.selectLayer("")
                    }
                }
                StyledMenu {
                    id: canvasMenu; theme: panel.theme; objectName: "canvasBackgroundMenu"
                    StyledMenuItem { theme: panel.theme; text: "导入素材…"; onTriggered: panel.importRequested() }
                    StyledMenuItem { theme: panel.theme; text: "全选画布"; onTriggered: panel.selectCanvas() }
                    StyledMenuItem { theme: panel.theme; text: "取消选区"; enabled: panel.hasCanvasSelection; onTriggered: panel.clearSelection() }
                    StyledMenuItem { theme: panel.theme; text: "删除选区内像素"; shown: panel.canEditBitmapSelection; onTriggered: panel.deleteBitmapSelection() }
                    StyledMenuItem { theme: panel.theme; text: "适应窗口"; onTriggered: panel.fitCanvas() }
                    StyledMenuItem { theme: panel.theme; text: "放大画布"; onTriggered: panel.zoomCanvas(1) }
                    StyledMenuItem { theme: panel.theme; text: "缩小画布"; onTriggered: panel.zoomCanvas(-1) }
                }
                Repeater {
                    id: artworkItems
                    onItemAdded: ++compositor.layerItemsRevision
                    onItemRemoved: (index, item) => {
                        item.retired = true
                        ++compositor.layerItemsRevision
                    }
                    model: panel.controller.layerModel
                    delegate: Rectangle {
                        id: shape
                        objectName: "canvasShape"
                        required property var modelData
                        required property int index
                        property bool retired: false
                        readonly property bool matteSource: compositor.routing.matteIds.has(modelData.id)
                        readonly property int matteMode: !panel.shaderMaskSupported || !modelData.matteId ? 0 : modelData.matteInverted ? 2 : 1
                        readonly property bool advancedBlend: panel.shaderMaskSupported && !matteSource && modelData.blendMode !== 0
                        readonly property var effectValues: projection.layerEffects ?? []
                        readonly property color fillColor: projection.fillColor ?? modelData.color
                        readonly property color strokeColor: projection.strokeColor ?? modelData.strokeColor
                        readonly property real strokeWidth: projection.strokeWidth ?? modelData.strokeWidth
                        readonly property var bitmapDraft: !panel.exporting && selectionOverlay.bitmapDraft?.id === modelData.id
                            ? selectionOverlay.bitmapDraft : null
                        readonly property rect bitmapBounds: modelData.bitmapBounds
                        readonly property rect floatingBounds: {
                            if (!bitmapDraft) return Qt.rect(0, 0, 0, 0)
                            const draft = bitmapDraft, dx = selectionOverlay.canvasDelta.x, dy = selectionOverlay.canvasDelta.y
                            return Qt.rect(draft.bounds.x + draft.deltaX.x * dx + draft.deltaY.x * dy,
                                           draft.bounds.y + draft.deltaX.y * dx + draft.deltaY.y * dy,
                                           draft.bounds.width, draft.bounds.height)
                        }
                        readonly property rect pathBounds: {
                            if (modelData.type !== "path") return Qt.rect(0, 0, 1, 1)
                            let left = 0, top = 0, right = 1, bottom = 1
                            for (const p of previewPoints ?? modelData.pathPoints) {
                                left = Math.min(left, p.x, p.x + p.inX, p.x + p.outX)
                                top = Math.min(top, p.y, p.y + p.inY, p.y + p.outY)
                                right = Math.max(right, p.x, p.x + p.inX, p.x + p.outX)
                                bottom = Math.max(bottom, p.y, p.y + p.inY, p.y + p.outY)
                            }
                            return Qt.rect(left, top, right - left, bottom - top)
                        }
                        readonly property rect paintRect: {
                            if (modelData.type === "text") {
                                const bounds = textArtwork.inkRect
                                const scale = textSceneScale
                                return Qt.rect(bounds.x * scale, bounds.y * scale,
                                               bounds.width * scale, bounds.height * scale)
                            }
                            if (modelData.type === "bitmap") {
                                const b = bitmapBounds, f = bitmapDraft ? floatingBounds : b
                                const left = Math.floor(Math.min(0, b.x, f.x) * width)
                                const top = Math.floor(Math.min(0, b.y, f.y) * height)
                                return Qt.rect(left, top, Math.ceil(Math.max(1, b.x + b.width, f.x + f.width) * width) - left,
                                               Math.ceil(Math.max(1, b.y + b.height, f.y + f.height) * height) - top)
                            }
                            const outlineOutside = ["ellipse", "polygon", "path"].includes(modelData.type)
                            const padding = outlineOutside && strokeWidth > 0
                                ? Math.ceil(strokeWidth * canvas.scaleFactor * depthScale / 2) + 1 : 0
                            return Qt.rect(pathBounds.x * width - padding, pathBounds.y * height - padding,
                                           pathBounds.width * width + 2 * padding, pathBounds.height * height + 2 * padding)
                        }
                        readonly property bool needsTexture: !retired && (matteSource || matteMode !== 0 || advancedBlend)
                        readonly property var destination: compositor.destination(index)
                        readonly property alias sourceTexture: sourceTexture
                        readonly property var matteTextureItem: matteMode ? (compositor.itemForLayer(modelData.matteId)?.sourceTexture ?? null) : null
                        readonly property vector2d featherStep: Qt.vector2d(
                            modelData.matteFeather * canvas.scaleFactor / Math.max(1, 2 * canvas.width),
                            modelData.matteFeather * canvas.scaleFactor / Math.max(1, 2 * canvas.height))
                        property real dragX: 0
                        property real dragY: 0
                        property real previewWidth: 0
                        property real previewHeight: 0
                        property real previewDeltaX: 0
                        property real previewDeltaY: 0
                        property real previewRotation: NaN
                        property real previewFontSize: 0
                        readonly property real displayedFontSize: projection.fontSize ?? modelData.fontSize
                        readonly property real fontRatio: modelData.type === "text" ? displayedFontSize / modelData.textLayoutSize : 1
                        readonly property real previewFontRatio: previewFontSize > 0 ? previewFontSize / displayedFontSize : 1
                        readonly property real referenceWidth: (projection.width ?? modelData.width) / fontRatio
                        readonly property real textSceneScale: canvas.scaleFactor * depthScale * fontRatio * previewFontRatio
                        readonly property font layoutFont: Qt.font({ family: modelData.fontFamily || FontCatalog.defaultFamily,
                            pixelSize: Math.max(1, Math.round(modelData.textLayoutSize)), letterSpacing: modelData.letterSpacing })
                        readonly property real animatedRotation: (projection.rotation ?? modelData.rotation) + cameraRoll
                        readonly property real worldWidth: previewWidth > 0 ? previewWidth : (projection.width ?? modelData.width) * previewFontRatio
                        readonly property real worldHeight: previewHeight > 0 ? previewHeight : (projection.height ?? modelData.height) * previewFontRatio
                        readonly property rect editBounds: modelData.type === "text" && !modelData.autoTextBounds && textArtwork.width > 0
                            ? Qt.rect(textArtwork.x, textArtwork.y, textArtwork.width * textSceneScale, textArtwork.height * textSceneScale)
                            : Qt.rect(0, 0, width, height)
                        function resetTransformPreview() {
                            previewWidth = 0; previewHeight = 0; previewDeltaX = 0; previewDeltaY = 0
                            previewRotation = NaN; previewFontSize = 0
                        }
                        property var previewPoints: null
                        readonly property point localPosition: Qt.point(projection.localX ?? modelData.x, projection.localY ?? modelData.y)
                        property var projection: {
                            const version = panel.controller.projectRevision
                            const time = panel.controller.previewTimeMs
                            return panel.controller.previewLayer(modelData.id)
                        }
                        property real depthScale: projection.scale ?? 1
                        readonly property real cameraRoll: projection.roll ?? 0
                        transform: Rotation { origin.x: shape.width * shape.modelData.anchorRelativeX; origin.y: shape.height * shape.modelData.anchorRelativeY; angle: (Number.isFinite(shape.previewRotation) ? shape.previewRotation : shape.animatedRotation) - shape.cameraRoll }
                        x: ((projection.x ?? modelData.x) + previewDeltaX * depthScale - worldWidth * modelData.anchorRelativeX * depthScale) * canvas.scaleFactor + dragX
                        y: ((projection.y ?? modelData.y) + previewDeltaY * depthScale - worldHeight * modelData.anchorRelativeY * depthScale) * canvas.scaleFactor + dragY
                        width: worldWidth * canvas.scaleFactor * depthScale; height: worldHeight * canvas.scaleFactor * depthScale
                        color: "transparent"
                        visible: !retired && projection.visible === true && (!matteSource || shape.modelData.id === panel.controller.selectedId)
                        readonly property real artworkAngle: (Number.isFinite(previewRotation) ? previewRotation : animatedRotation) - cameraRoll
                        Item {
                            id: plate
                            parent: shape.needsTexture ? compositor : shape
                            width: canvas.width; height: canvas.height
                            visible: shape.needsTexture
                        }
                        ShaderEffectSource {
                            id: sourceTexture
                            visible: false
                            hideSource: true
                            sourceItem: shape.needsTexture ? plate : null
                        }
                        LayerCompositeEffect {
                            parent: shape.destination
                            width: canvas.width; height: canvas.height; z: shape.index
                            visible: !shape.retired && shape.matteMode !== 0 && !shape.advancedBlend && !shape.matteSource
                            foreground: sourceTexture
                            matte: shape.matteTextureItem
                            matteMode: shape.matteMode
                            featherStep: shape.featherStep
                        }
                        Item {
                            id: artworkPlane
                            parent: shape.needsTexture ? plate : compositor.active ? shape.destination : shape
                            x: compositor.active ? shape.x : 0
                            y: compositor.active ? shape.y : 0
                            width: shape.width; height: shape.height
                            z: compositor.active ? shape.index : 0
                            visible: !shape.retired && shape.projection.visible === true && (!shape.matteSource || !shape.modelData.missing)
                            transform: Rotation {
                                origin.x: shape.width * shape.modelData.anchorRelativeX
                                origin.y: shape.height * shape.modelData.anchorRelativeY
                                angle: compositor.active ? shape.artworkAngle : 0
                            }
                        Item {
                            id: effectInput
                            anchors.fill: parent
                        CameraArtworkEffect {
                        id: artwork
                        opacity: shape.projection.opacity ?? 1
                        anchors.fill: parent
                        shaderMask: !shape.modelData.clippedBrush && shape.modelData.maskPoints.length > 0
                        contentRect: shape.paintRect
                        visible: !shaderMask || panel.shaderMaskSupported
                        accelerated: panel.shaderMaskSupported
                        exporting: panel.exporting
                        renderable: !shape.retired && shape.projection.visible === true
                        blurRadius: Math.min(100, (shape.projection.blur ?? 0) * canvas.scaleFactor)
                        fogAmount: shape.projection.fog ?? 0
                        fogColor: shape.projection.fogColor ?? "white"
                        maskSource: maskTexture
                        Rectangle {
                            anchors.fill: parent
                            visible: shape.modelData.type === "rectangle" || (!panel.exporting && shape.modelData.missing)
                            color: shape.modelData.missing ? "#364450" : shape.fillColor
                            border.width: shape.modelData.type === "rectangle" ? shape.strokeWidth * canvas.scaleFactor * shape.depthScale : 0
                            border.color: shape.strokeColor
                        }
                        Text {
                            objectName: "maskFallbackMessage"
                            anchors.centerIn: parent
                            visible: artwork.shaderMask && !panel.shaderMaskSupported && !panel.exporting
                            text: "当前软件渲染不支持蒙版预览"; color: "#d48d61"; font.pixelSize: 11
                        }
                        Loader {
                            anchors.fill: parent
                            active: shape.modelData.type === "ellipse"
                            sourceComponent: Shape {
                                ShapePath {
                                    fillColor: shape.fillColor
                                    strokeColor: shape.strokeColor
                                    strokeWidth: shape.strokeWidth > 0 ? shape.strokeWidth * canvas.scaleFactor * shape.depthScale : -1
                                    PathAngleArc {
                                        centerX: shape.width / 2; centerY: shape.height / 2
                                        radiusX: shape.width / 2; radiusY: shape.height / 2
                                        startAngle: 0; sweepAngle: 360; moveToStart: true
                                    }
                                }
                            }
                        }
                        VectorArtwork {
                            anchors.fill: parent
                            visible: shape.modelData.type === "polygon" || shape.modelData.type === "path"
                            type: shape.modelData.type; fill: shape.fillColor
                            selected: !panel.exporting && shape.modelData.id === panel.controller.selectedId
                            closed: shape.modelData.pathClosed
                            stroke: shape.strokeColor
                            strokeWidth: shape.strokeWidth * canvas.scaleFactor * shape.depthScale
                            sides: shape.modelData.polygonSides
                            points: shape.previewPoints || shape.modelData.pathPoints
                            drawProgress: shape.projection.drawProgress ?? 100
                            partialOutline: type === "path" && drawProgress > 0 && drawProgress < 100 && strokeWidth > 0 && !useClippedOutline
                                ? panel.controller.partialVectorOutline(shape.modelData.id, width, height, shape.previewPoints || [], drawProgress)
                                : ""
                            useClippedOutline: shape.modelData.clippedBrush
                            clippedOutline: useClippedOutline
                                ? panel.controller.clippedBrushOutline(shape.modelData.id, width, height, strokeWidth, shape.previewPoints || [], drawProgress)
                                : ""
                        }
                        Image {
                            objectName: "imageLayer"
                            anchors.fill: parent
                            source: shape.modelData.type === "image" || shape.modelData.type === "svg" ? shape.modelData.previewUrl : ""
                            visible: (shape.modelData.type === "image" || shape.modelData.type === "svg") && !shape.modelData.missing
                            sourceSize.width: shape.modelData.type === "svg" ? Math.min(8192, Math.ceil(shape.modelData.width)) : 0
                            sourceSize.height: shape.modelData.type === "svg" ? Math.min(8192, Math.ceil(shape.modelData.height)) : 0
                            asynchronous: true; fillMode: Image.Stretch; smooth: true
                        }
                        Loader {
                            active: shape.modelData.type === "bitmap"
                            x: shape.bitmapBounds.x * shape.width; y: shape.bitmapBounds.y * shape.height
                            width: shape.bitmapBounds.width * shape.width; height: shape.bitmapBounds.height * shape.height
                            sourceComponent: RenderedMedia {
                                image: {
                                    const version = shape.modelData.bitmapId
                                    return shape.bitmapDraft ? panel.controller.bitmapSelectionPreviewImage(false)
                                                             : panel.controller.bitmapImage(shape.modelData.id)
                                }
                            }
                        }
                        Loader {
                            active: !!shape.bitmapDraft
                            x: shape.floatingBounds.x * shape.width; y: shape.floatingBounds.y * shape.height
                            width: shape.floatingBounds.width * shape.width; height: shape.floatingBounds.height * shape.height
                            sourceComponent: RenderedMedia { image: panel.controller.bitmapSelectionPreviewImage(true) }
                        }
                        Loader {
                            anchors.fill: parent
                            active: shape.modelData.isMedia && !panel.exporting
                            sourceComponent: ClipPlayback {
                                controller: panel.controller
                                clip: shape.modelData
                            }
                        }
                        Loader {
                            anchors.fill: parent
                            active: panel.exporting && shape.modelData.type === "video"
                            sourceComponent: RenderedMedia {
                                image: {
                                    const revision = panel.renderJob.visualRevision
                                    return panel.renderJob.mediaFrame(shape.modelData.id)
                                }
                            }
                        }
                        TextArtwork {
                            id: textArtwork
                            readonly property real sceneScale: shape.textSceneScale
                            visible: shape.modelData.type === "text" && (panel.exporting || panel.textEditId !== shape.modelData.id)
                            objectName: "canvasArtworkText"
                            x: inkRect.x * sceneScale; y: inkRect.y * sceneScale
                            width: inkRect.width; height: inkRect.height
                            transform: Scale { xScale: textArtwork.sceneScale; yScale: xScale }
                            textureSize: Qt.size(Math.min(4096, Math.ceil(width)), Math.min(4096, Math.ceil(height)))
                            text: shape.modelData.type === "text" ? shape.modelData.text : ""
                            wrapWidth: shape.modelData.autoTextBounds ? 0 : shape.referenceWidth
                            font: shape.layoutFont
                            lineSpacing: shape.modelData.lineSpacing
                            fill: shape.fillColor; stroke: shape.strokeColor
                            strokeWidth: shape.strokeWidth
                        }
                        Text {
                            anchors.centerIn: parent; visible: !panel.exporting && shape.modelData.missing
                            text: "素材丢失"; color: "#f2d69b"; font.pixelSize: 12
                        }
                        }
                        Shape {
                            id: maskVector
                            anchors.fill: parent
                            visible: artwork.shaderMask && panel.shaderMaskSupported
                            function outline() {
                                const points = shape.modelData.maskPoints
                                let path = ""
                                for (let i = 0; i < points.length; ++i)
                                    path += (i ? " L " : "M ") + points[i].x * width + " " + points[i].y * height
                                return path.length ? path + " Z" : ""
                            }
                            ShapePath { fillColor: "white"; strokeWidth: -1; PathSvg { path: maskVector.outline() } }
                        }
                        ShaderEffectSource {
                            id: maskTexture
                            anchors.fill: parent
                            sourceItem: artwork.shaderMask && panel.shaderMaskSupported ? maskVector : null
                            sourceRect: artwork.contentRect
                            textureSize: artwork.samplingScale < 1 ? artwork.samplingSize : Qt.size(0, 0)
                            hideSource: true; live: artwork.shaderMask; visible: false
                        }
                        }
                        Loader {
                            anchors.fill: parent
                            active: panel.shaderMaskSupported && shape.effectValues.some(effect => effect.mode !== 4 || (effect.extent ?? 0) > 0)
                            sourceComponent: LayerEffectStack {
                                sourceItem: effectInput
                                contentRect: shape.paintRect
                                effects: shape.effectValues
                                pixelScale: canvas.scaleFactor * shape.depthScale
                                canvasScale: canvas.scaleFactor
                                anchor: Qt.point(shape.modelData.anchorRelativeX, shape.modelData.anchorRelativeY)
                            }
                        }
                        }
                        Rectangle {
                            x: shape.editBounds.x; y: shape.editBounds.y
                            width: shape.editBounds.width; height: shape.editBounds.height
                            z: 2; color: "transparent"; border.color: panel.theme.accent; border.width: 1
                            visible: !panel.exporting && shape.modelData.id === panel.controller.selectedId && panel.activeTool === "move"
                        }
                        TransformHandles {
                            viewZoom: previewArea.zoom
                            targetShape: shape; canvasItem: canvas; controller: panel.controller; sceneScale: canvas.scaleFactor * shape.depthScale
                            visible: !panel.exporting && shape.modelData.id === panel.controller.selectedId && panel.activeTool === "move" && panel.pathEditingId !== shape.modelData.id && !shape.modelData.locked
                        }
                        MouseArea {
                            x: shape.editBounds.x; y: shape.editBounds.y
                            width: shape.editBounds.width; height: shape.editBounds.height
                            cursorShape: shape.modelData.locked ? Qt.ArrowCursor : Qt.SizeAllCursor
                            property point startPoint
                            property point layerStart
                            onPressed: function(mouse) {
                                if (panel.controller.playing) panel.controller.togglePlayback()
                                startPoint = mapToItem(canvas, mouse.x, mouse.y)
                                layerStart = shape.localPosition
                            }
                            onPositionChanged: function(mouse) {
                                if (!pressed || shape.modelData.locked) return
                                const now = mapToItem(canvas, mouse.x, mouse.y)
                                shape.dragX = now.x - startPoint.x
                                shape.dragY = now.y - startPoint.y
                            }
                            onReleased: {
                                const dx = shape.dragX
                                const dy = shape.dragY
                                shape.dragX = 0
                                shape.dragY = 0
                                if ((Math.abs(dx) + Math.abs(dy)) * previewArea.zoom > 1) {
                                    const delta = panel.controller.layerDeltaFromCanvas(shape.modelData.id, dx / canvas.scaleFactor, dy / canvas.scaleFactor, shape.depthScale)
                                    panel.controller.moveLayer(shape.modelData.id,
                                                     layerStart.x + delta.x, layerStart.y + delta.y)
                                }
                                else panel.controller.selectLayer(shape.modelData.id)
                            }
                            onCanceled: { shape.dragX = 0; shape.dragY = 0 }
                        }
                        MouseArea {
                            x: shape.editBounds.x; y: shape.editBounds.y
                            width: shape.editBounds.width; height: shape.editBounds.height
                            acceptedButtons: Qt.RightButton
                            enabled: !panel.exporting && panel.activeTool === "move"
                            onClicked: mouse => panel.layerContextRequested(shape.modelData.id, mapToItem(Overlay.overlay, mouse.x, mouse.y))
                        }
                        Item {
                            id: anchorMark
                            objectName: "layerAnchor"
                            scale: 1 / previewArea.zoom
                            property real offsetX: 0
                            property real offsetY: 0
                            width: 22; height: 22; z: 4
                            x: shape.width * shape.modelData.anchorRelativeX - width / 2 + offsetX
                            y: shape.height * shape.modelData.anchorRelativeY - height / 2 + offsetY
                            visible: !panel.exporting && shape.modelData.id === panel.controller.selectedId && panel.pathEditingId !== shape.modelData.id && !shape.modelData.locked && panel.activeTool === "move"
                            Rectangle { anchors.centerIn: parent; width: 14; height: 14; radius: 7; color: "transparent"; border.color: "#1a5148"; border.width: 1 }
                            Rectangle { anchors.centerIn: parent; width: 22; height: 1; color: "#1a5148" }
                            Rectangle { anchors.centerIn: parent; width: 1; height: 22; color: "#1a5148" }
                            MouseArea {
                                anchors.fill: parent; cursorShape: Qt.CrossCursor; hoverEnabled: true
                                property point startPoint
                                ToolTip.visible: containsMouse && !pressed; ToolTip.text: "拖动调整图层锚点，画面位置保持不变"
                                onPressed: mouse => { startPoint = mapToItem(shape, mouse.x, mouse.y) }
                                onPositionChanged: mouse => {
                                    if (!pressed) return
                                    const point = mapToItem(shape, mouse.x, mouse.y)
                                    anchorMark.offsetX = point.x - startPoint.x
                                    anchorMark.offsetY = point.y - startPoint.y
                                }
                                onReleased: {
                                    const x = shape.worldWidth * shape.modelData.anchorRelativeX + anchorMark.offsetX / (canvas.scaleFactor * shape.depthScale)
                                    const y = shape.worldHeight * shape.modelData.anchorRelativeY + anchorMark.offsetY / (canvas.scaleFactor * shape.depthScale)
                                    anchorMark.offsetX = 0; anchorMark.offsetY = 0
                                    panel.controller.setLayerAnchor(shape.modelData.id, x, y)
                                }
                                onCanceled: { anchorMark.offsetX = 0; anchorMark.offsetY = 0 }
                            }
                        }
                        Repeater {
                            model: !panel.exporting && shape.modelData.type === "path" && !shape.modelData.locked && panel.pathEditingId === shape.modelData.id && panel.controller.selectedId === shape.modelData.id ? shape.modelData.pathPoints : []
                            delegate: Rectangle {
                                required property int index
                                required property var modelData
                                objectName: "vectorPoint"
                                scale: 1 / previewArea.zoom
                                width: 16; height: 16; radius: 8; z: 5
                                x: (shape.previewPoints ? shape.previewPoints[index].x : modelData.x) * shape.width - width / 2
                                y: (shape.previewPoints ? shape.previewPoints[index].y : modelData.y) * shape.height - height / 2
                                color: index === panel.selectedPoint ? panel.theme.accent : "#ffffff"; border.color: "#244f49"; border.width: 1
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4; acceptedButtons: Qt.RightButton; z: 1
                                    onClicked: {
                                        pointMenu.layerId = shape.modelData.id
                                        pointMenu.pointIndex = index
                                        pointMenu.allowInsert = shape.modelData.pathClosed || index + 1 < shape.modelData.pathPoints.length
                                        pointMenu.allowRemove = shape.modelData.pathPoints.length > (shape.modelData.pathClosed ? 3 : 2)
                                        pointMenu.popup()
                                    }
                                }
                                MouseArea {
                                    anchors.fill: parent; anchors.margins: -4; cursorShape: Qt.CrossCursor
                                    onPressed: { panel.selectedPoint = index }
                                    onPositionChanged: mouse => {
                                        if (!pressed) return
                                        const point = mapToItem(shape, mouse.x, mouse.y)
                                        const points = (shape.previewPoints || shape.modelData.pathPoints).slice()
                                        const current = points[index]
                                        const minX = Math.max(-8, -8 - current.inX, -8 - current.outX)
                                        const maxX = Math.min(8, 8 - current.inX, 8 - current.outX)
                                        const minY = Math.max(-8, -8 - current.inY, -8 - current.outY)
                                        const maxY = Math.min(8, 8 - current.inY, 8 - current.outY)
                                        points[index] = Object.assign({}, current, {x: Math.max(minX, Math.min(maxX, point.x / shape.width)), y: Math.max(minY, Math.min(maxY, point.y / shape.height))})
                                        shape.previewPoints = points
                                    }
                                    onReleased: {
                                        if (!shape.previewPoints) return
                                        const point = shape.previewPoints[index]
                                        shape.previewPoints = null
                                        panel.controller.setVectorPoint(shape.modelData.id, index, point.x, point.y)
                                    }
                                    onCanceled: shape.previewPoints = null
                                }
                            }
                        }
                        Repeater {
                            model: !panel.exporting && shape.modelData.type === "path" && !shape.modelData.locked && panel.pathEditingId === shape.modelData.id && panel.controller.selectedId === shape.modelData.id ? 2 : 0
                            delegate: Item {
                                required property int index
                                anchors.fill: parent; z: 6
                                property var node: (shape.previewPoints || shape.modelData.pathPoints)[panel.selectedPoint]
                                property real handleX: node ? node.x + (index === 0 ? node.inX : node.outX) : 0
                                property real handleY: node ? node.y + (index === 0 ? node.inY : node.outY) : 0
                                property real dx: node ? (handleX - node.x) * shape.width : 0
                                property real dy: node ? (handleY - node.y) * shape.height : 0
                                visible: !!node && Math.abs(dx) + Math.abs(dy) > 0.01
                                Rectangle {
                                    x: node.x * shape.width; y: node.y * shape.height
                                    width: Math.sqrt(parent.dx * parent.dx + parent.dy * parent.dy); height: 1
                                    transformOrigin: Item.Left; rotation: Math.atan2(parent.dy, parent.dx) * 180 / Math.PI
                                    color: "#286c61"
                                }
                                Rectangle {
                                    objectName: "vectorHandle"
                                    scale: 1 / previewArea.zoom
                                    x: parent.handleX * shape.width - width / 2; y: parent.handleY * shape.height - height / 2
                                    width: 14; height: 14; radius: 7; color: "#ecfff9"; border.color: "#286c61"
                                    MouseArea {
                                        anchors.fill: parent; anchors.margins: -5; cursorShape: Qt.CrossCursor
                                        onPositionChanged: mouse => {
                                            if (!pressed) return
                                            const p = mapToItem(shape, mouse.x, mouse.y)
                                            const points = (shape.previewPoints || shape.modelData.pathPoints).slice()
                                            const current = Object.assign({}, points[panel.selectedPoint])
                                            const x = Math.max(-8, Math.min(8, p.x / shape.width)) - current.x
                                            const y = Math.max(-8, Math.min(8, p.y / shape.height)) - current.y
                                            if (index === 0) { current.inX = x; current.inY = y } else { current.outX = x; current.outY = y }
                                            points[panel.selectedPoint] = current; shape.previewPoints = points
                                        }
                                        onReleased: {
                                            if (!shape.previewPoints) return
                                            const point = shape.previewPoints[panel.selectedPoint]
                                            const x = point.x + (index === 0 ? point.inX : point.outX)
                                            const y = point.y + (index === 0 ? point.inY : point.outY)
                                            shape.previewPoints = null
                                            panel.controller.setVectorHandle(shape.modelData.id, panel.selectedPoint, index === 0, x, y)
                                        }
                                        onCanceled: shape.previewPoints = null
                                    }
                                }
                            }
                        }
                    }
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter; anchors.top: parent.top; anchors.topMargin: 8
                    z: 10
                    visible: !panel.shaderMaskSupported && !panel.exporting
                        && panel.controller.layers.some(layer => layer.matteId || layer.blendMode || layer.layerEffects.some(effect => effect.enabled))
                    text: "图层效果、蒙版与混合模式需要图形加速"
                    color: "#98582d"; font.pixelSize: 12
                }
                DrawingOverlay {
                    id: drawingOverlay
                    selection: selectionOverlay.canvasPoints(panel.controller.projectWidth, panel.controller.projectHeight)
                    viewZoom: previewArea.zoom
                    anchors.fill: parent; opacity: panel.exporting ? 0 : 1; controller: panel.controller; tool: panel.activeTool; canvasScale: canvas.scaleFactor
                    onSampleRequested: (x, y) => panel.controller.drawingColor = CanvasColorSampler.colorAt(canvas, Qt.point(x * canvas.width, y * canvas.height))
                    onTextRequested: (x, y) => panel.editTextAt(x, y)
                }
                Loader {
                    id: canvasTextEditor
                    z: 110
                    property Item targetShape: null
                    active: panel.textEditId.length > 0 && targetShape !== null
                    visible: active && !panel.exporting
                    sourceComponent: CanvasTextEditor {
                        shape: canvasTextEditor.targetShape
                        theme: panel.theme
                        maximumLength: panel.controller.maximumLayerTextLength
                        onCanceled: panel.closeTextEdit()
                        onCommitted: text => {
                            const id = panel.textEditId
                            panel.closeTextEdit()
                            panel.controller.setLayerTextContent(id, text)
                        }
                    }
                }
                Rectangle {
                    id: nullControl
                    objectName: "nullCanvasControl"
                    readonly property var projection: {
                        const revision = panel.controller.projectRevision, time = panel.controller.previewTimeMs
                        return panel.selectedLayer?.type === "null" && !panel.exporting
                            ? panel.controller.previewLayer(panel.selectedLayer.id) : ({})
                    }
                    visible: !!projection.controlVisible && panel.activeTool === "move"
                    width: 28 / previewArea.zoom; height: width
                    x: (projection.x ?? 0) * canvas.scaleFactor - width / 2
                    y: (projection.y ?? 0) * canvas.scaleFactor - height / 2
                    z: 9; color: "transparent"; border.color: panel.theme.accent
                    Rectangle { anchors.centerIn: parent; width: parent.width * 0.55; height: 1 / previewArea.zoom; color: panel.theme.accent }
                    Rectangle { anchors.centerIn: parent; height: parent.height * 0.55; width: 1 / previewArea.zoom; color: panel.theme.accent }
                    MouseArea {
                        z: 1; anchors.fill: parent; acceptedButtons: Qt.RightButton
                        onClicked: mouse => panel.layerContextRequested(panel.selectedLayer.id, mapToItem(Overlay.overlay, mouse.x, mouse.y))
                    }
                    MouseArea {
                        anchors.fill: parent; preventStealing: true
                        enabled: !panel.selectedLayer?.locked && !panel.controller.playing
                        cursorShape: Qt.SizeAllCursor
                        property string movingId: ""
                        property point start
                        property var local
                        property real scaleAtPress
                        onPressed: mouse => {
                            movingId = panel.selectedLayer.id
                            start = mapToItem(canvas, mouse.x, mouse.y)
                            local = panel.controller.positionAtFrame(movingId, panel.controller.currentFrame)
                            scaleAtPress = nullControl.projection.scale
                            panel.controller.beginContinuousEdit()
                        }
                        onPositionChanged: mouse => {
                            if (!pressed || movingId !== panel.selectedLayer?.id) return
                            const pointer = mapToItem(canvas, mouse.x, mouse.y)
                            const delta = panel.controller.layerDeltaFromCanvas(movingId, (pointer.x - start.x) / canvas.scaleFactor,
                                (pointer.y - start.y) / canvas.scaleFactor, scaleAtPress)
                            panel.controller.editAnimatedProperty(movingId, "position", local.x + delta.x, local.y + delta.y)
                        }
                        function finish() {
                            if (movingId) panel.controller.endContinuousEdit()
                            movingId = ""
                        }
                        onReleased: finish()
                        onCanceled: finish()
                    }
                }
                SelectionOverlay {
                    id: selectionOverlay
                    anchors.fill: parent
                    enabled: !panel.exporting
                    opacity: panel.exporting || panel.activeTool === "eyedropper" ? 0 : 1
                    tool: panel.activeTool; viewZoom: previewArea.zoom; controller: panel.controller
                }
                DropArea {
                    id: canvasDrop
                    objectName: "canvasAssetDrop"
                    anchors.fill: parent
                    z: 20
                    keys: ["lumimotion-library-asset"]
                    onDropped: drop => {
                        if (panel.controller.addAssetAtCanvasPosition(drop.source.assetId,
                                drop.x / canvas.scaleFactor, drop.y / canvas.scaleFactor))
                            drop.acceptProposedAction()
                        else
                            Qt.callLater(panel.mediaError)
                    }
                    Rectangle {
                        anchors.fill: parent
                        visible: canvasDrop.containsDrag
                        color: "transparent"
                        border.width: 2
                        border.color: "#287b68"
                    }
                    Rectangle {
                        x: canvasDrop.drag.x - width / 2
                        scale: 1 / previewArea.zoom
                        y: canvasDrop.drag.y - height / 2
                        width: 16; height: 16; radius: 8
                        visible: canvasDrop.containsDrag
                        color: "transparent"
                        border.width: 2
                        border.color: "#287b68"
                    }
                }
            }
        }
        CanvasNavigationBar {
            Layout.fillWidth: true
            viewport: previewArea
            theme: panel.theme
            enabled: !panel.exporting
        }
    }
    Connections {
        target: panel.controller
        function onProjectReplaced() {
            panel.closeTextEdit()
            previewArea.fit()
            selectionOverlay.clearSelection()
            panel.pathEditingId = ""
            panel.selectedPoint = 0
        }
    }
}
