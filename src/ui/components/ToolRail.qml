import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import QtQml.Models

Rectangle {
    id: rail
    objectName: "toolRail"
    required property var theme
    required property string activeTool
    required property var controller
    required property var mediaTools
    property var toolHints: ({})
    signal toolSelected(string tool)
    signal mediaError()
    function openImport() { importDialog.open() }
    function importMedia(file) {
        mediaTools.requireTools(() => { if (!controller.addMedia(file)) mediaError() })
    }
    readonly property int minimumRailWidth: 48
    readonly property int maximumRailWidth: 192
    readonly property bool showToolLabels: width >= 128
    property real railWidth: minimumRailWidth
    Layout.minimumWidth: minimumRailWidth
    Layout.preferredWidth: railWidth
    Layout.maximumWidth: maximumRailWidth
    Layout.fillHeight: true
    color: rail.theme.frame
    readonly property var groups: [
        {name: "移动工具", icon: "↖", tools: [{id: "move", name: "移动工具", icon: "↖", ready: true}]},
        {name: "选择工具", icon: "▧", tools: [{id: "selectRect", name: "矩形选框", icon: "▧", ready: true}, {id: "selectEllipse", name: "椭圆选框", icon: "◌", ready: true}, {id: "lasso", name: "套索工具", icon: "⌁", ready: true}, {id: "polygonLasso", name: "多边形套索", icon: "⬠", ready: true}]},
        {name: "吸管工具", icon: "♢", tools: [{id: "eyedropper", name: "吸管工具", icon: "♢", ready: true}]},
        {name: "画笔工具", icon: "✎", tools: [{id: "brush", name: "画笔工具", icon: "✎", ready: true}]},
        {name: "橡皮工具", icon: "⌫", tools: [{id: "localEraser", name: "局部橡皮", icon: "⌫", ready: true}, {id: "eraser", name: "整笔橡皮", icon: "⌫", ready: true}]},
        {name: "钢笔工具", icon: "✒", tools: [{id: "pen", name: "钢笔工具", icon: "✒", ready: true}], quick: [
            {action: "addVectorPath", shape: "path", name: "快速添加矢量路径"}
        ]},
        {name: "文字工具", icon: "T", tools: [{id: "text", name: "文字工具", icon: "T", ready: true}]},
        {name: "图形工具", icon: "▭", tools: [{id: "rectangle", name: "矩形工具", icon: "▭", ready: true}, {id: "ellipse", name: "椭圆工具", icon: "◯", ready: true}, {id: "polygon", name: "正多边形工具", icon: "⬠", ready: true}, {id: "triangle", name: "三角形工具", icon: "△", ready: true}, {id: "line", name: "直线工具", icon: "╱", ready: true}, {id: "freePolygon", name: "逐点多边形工具", icon: "⬡", ready: true}], quick: [
            {action: "addRectangle", shape: "rectangle", name: "快速添加矩形"},
            {action: "addEllipse", shape: "ellipse", name: "快速添加圆形"},
            {action: "addPolygon", shape: "polygon", name: "快速添加多边形"}
        ]}
    ]
    component RailButton: Button {
        id: tool
        required property string toolId
        property bool selected: false
        property bool hasMenu: false
        width: parent.width
        height: 40
        padding: 0
        hoverEnabled: true
        Accessible.name: text
        ToolTip.visible: hovered
        ToolTip.text: text + (rail.toolHints[toolId] ? "（" + rail.toolHints[toolId] + "）" : "")
            + (hasMenu ? " · 右键查看更多" : "")
        contentItem: Item {
            ToolIcon {
                objectName: "toolIcon_" + tool.toolId
                x: rail.showToolLabels ? 8 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 24; height: 24
                kind: tool.toolId
                ink: rail.theme.foreground
                visible: !["drawingColor", "drawingStrokeColor", "drawingStrokeWidth"].includes(tool.toolId)
            }
            Rectangle {
                x: rail.showToolLabels ? 8 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 24; height: 24; radius: 3
                color: tool.toolId === "drawingColor" ? rail.controller.drawingColor : rail.controller.drawingStrokeColor
                border.color: rail.theme.stroke
                visible: tool.toolId === "drawingColor" || tool.toolId === "drawingStrokeColor"
            }
            Item {
                x: rail.showToolLabels ? 8 : (parent.width - width) / 2
                anchors.verticalCenter: parent.verticalCenter
                width: 24; height: 24
                visible: tool.toolId === "drawingStrokeWidth"
                Rectangle {
                    anchors.centerIn: parent
                    width: Math.max(4, Math.min(24, rail.controller.drawingStrokeWidth))
                    height: width; radius: width / 2
                    color: rail.controller.drawingStrokeWidth > 0 ? rail.theme.foreground : "transparent"
                    border.color: rail.theme.foreground
                }
            }
            Text {
                id: label
                objectName: "toolLabel_" + tool.toolId
                x: 40
                width: Math.max(0, parent.width - x - 10)
                anchors.verticalCenter: parent.verticalCenter
                text: tool.text
                color: rail.theme.foreground
                visible: rail.showToolLabels
                elide: Text.ElideRight
                font.pixelSize: 13
            }
        }
        background: Rectangle {
            radius: 4
            color: tool.selected ? rail.theme.selected : (tool.hovered ? rail.theme.hover : "transparent")
            border.color: tool.visualFocus ? rail.theme.accent : "transparent"
            Rectangle {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: 2; height: 18; radius: 1
                color: rail.theme.accent
                visible: tool.selected
            }
        }
        Text {
            anchors.right: parent.right; anchors.bottom: parent.bottom
            anchors.rightMargin: 2; anchors.bottomMargin: 1
            visible: tool.hasMenu
            text: "◢"; color: rail.theme.muted; font.pixelSize: 8
        }
    }

    Flickable {
        id: toolList
        anchors.fill: parent
        anchors.rightMargin: 4
        anchors.leftMargin: 4
        contentWidth: width
        contentHeight: buttons.height + 20
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: buttons
            y: 10
            width: toolList.width
            spacing: 4
            Repeater {
                model: rail.groups
                delegate: RailButton {
                    id: group
                    required property var modelData
                    property var chosen: modelData.tools[0]
                    objectName: "toolGroup_" + modelData.tools[0].id
                    toolId: chosen.id
                    text: chosen.name
                    selected: rail.activeTool === chosen.id
                    Connections {
                        target: rail
                        function onActiveToolChanged() {
                            const active = group.modelData.tools.find(tool => tool.id === rail.activeTool)
                            if (active) group.chosen = active
                        }
                    }
                    hasMenu: modelData.tools.length > 1 || !!modelData.quick
                    onClicked: rail.toolSelected(chosen.id)
                    MouseArea { anchors.fill: parent; enabled: group.hasMenu; acceptedButtons: Qt.RightButton; onClicked: context.popup() }
                    StyledMenu {
                        id: context
                        theme: rail.theme
                        Instantiator {
                            model: group.modelData.tools.concat(group.modelData.quick || [])
                            delegate: StyledMenuItem {
                                theme: rail.theme
                                required property var modelData
                                objectName: modelData.action || ("tool_" + modelData.id)
                                text: modelData.action ? modelData.name : modelData.icon + "  " + modelData.name
                                    + (rail.toolHints[modelData.id] ? "  " + rail.toolHints[modelData.id] : "")
                                onTriggered: {
                                    if (modelData.action) {
                                        rail.toolSelected("move")
                                        rail.controller.addShape(modelData.shape)
                                    } else {
                                        group.chosen = modelData
                                        rail.toolSelected(modelData.id)
                                    }
                                }
                            }
                            onObjectAdded: (index, object) => context.insertItem(index, object)
                            onObjectRemoved: (index, object) => context.removeItem(object)
                        }
                    }
                }
            }
            RailButton {
                toolId: "drawingColor"
                text: "填充／画笔颜色"
                onClicked: drawingColorDialog.openColor(rail.controller.drawingColor, "选择绘图颜色")
            }
            RailButton {
                objectName: "toolDrawingStrokeColor"; toolId: "drawingStrokeColor"; text: "描边颜色"
                onClicked: strokeColorDialog.openColor(rail.controller.drawingStrokeColor, "选择描边颜色")
            }
            RailButton {
                objectName: "toolDrawingStrokeWidth"; toolId: "drawingStrokeWidth"; text: "描边粗细"
                onClicked: strokeWidthDialog.open()
            }
            Rectangle { width: parent.width; height: 1; color: rail.theme.stroke }
            RailButton { objectName: "importImage"; toolId: "importImage"; text: "导入图片"; onClicked: imageDialog.open() }
            RailButton { objectName: "importSvg"; toolId: "importSvg"; text: "导入 SVG"; onClicked: svgDialog.open() }
            RailButton { objectName: "importMedia"; toolId: "importImage"; text: "导入音视频"; onClicked: mediaDialog.open() }
            RailButton { objectName: "addCamera"; toolId: "addCamera"; text: "添加摄像机"; onClicked: rail.controller.addCamera() }
            RailButton { objectName: "addNullObject"; toolId: "addNullObject"; text: "添加空对象"; onClicked: rail.controller.addNullObject() }
        }
    }
    FileDialog {
        id: importDialog
        objectName: "importAssetDialog"
        title: "导入素材"
        nameFilters: ["支持的素材 (*.png *.jpg *.jpeg *.bmp *.webp *.svg *.mp4 *.mov *.m4a *.mp3 *.wav)",
                      "图片 (*.png *.jpg *.jpeg *.bmp *.webp)", "SVG (*.svg)", "音视频 (*.mp4 *.mov *.m4a *.mp3 *.wav)"]
        onAccepted: {
            const path = selectedFile.toString().toLowerCase()
            if (/\.(mp4|mov|m4a|mp3|wav)$/.test(path)) { rail.importMedia(selectedFile); return }
            const imported = path.endsWith(".svg") ? rail.controller.addSvg(selectedFile) : rail.controller.addImage(selectedFile)
            if (!imported) rail.mediaError()
        }
    }
    MouseArea {
        id: resizeHandle
        objectName: "toolRailResizeHandle"
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 6
        hoverEnabled: true
        cursorShape: Qt.SizeHorCursor
        property real startX
        property real startWidth
        onPressed: mouse => {
            startX = mapToItem(rail.parent, mouse.x, mouse.y).x
            startWidth = rail.width
        }
        onPositionChanged: mouse => {
            if (!pressed) return
            const x = mapToItem(rail.parent, mouse.x, mouse.y).x
            rail.railWidth = Math.max(rail.minimumRailWidth, Math.min(rail.maximumRailWidth, startWidth + x - startX))
        }
        Rectangle {
            anchors.top: parent.top; anchors.bottom: parent.bottom; anchors.right: parent.right
            width: resizeHandle.containsMouse || resizeHandle.pressed ? 2 : 1
            color: resizeHandle.containsMouse || resizeHandle.pressed ? rail.theme.accent : rail.theme.stroke
        }
    }
    FileDialog {
        id: imageDialog
        title: "导入图片"
        nameFilters: ["图片文件 (*.png *.jpg *.jpeg *.bmp *.webp)", "所有文件 (*)"]
        onAccepted: if (!rail.controller.addImage(selectedFile)) rail.mediaError()
    }
    FileDialog {
        id: svgDialog
        title: "导入 SVG 矢量图"
        nameFilters: ["SVG 文件 (*.svg)"]
        onAccepted: if (!rail.controller.addSvg(selectedFile)) rail.mediaError()
    }
    FileDialog {
        id: mediaDialog
        title: "导入音视频到素材库"
        nameFilters: ["音视频 (*.mp4 *.mov *.m4a *.mp3 *.wav)"]
        onAccepted: rail.importMedia(selectedFile)
    }
    Connections {
        target: rail.controller
        function onMediaImportFailed() { rail.mediaError() }
    }
    ColorPickerDialog {
        id: drawingColorDialog; objectName: "drawingColorPicker"; theme: rail.theme; parent: Overlay.overlay; anchors.centerIn: parent
        showAlpha: true
        onColorChosen: color => { rail.controller.drawingColor = color }
    }
    ColorPickerDialog {
        id: strokeColorDialog; objectName: "drawingStrokeColorPicker"
        theme: rail.theme; parent: Overlay.overlay; anchors.centerIn: parent; showAlpha: true
        onColorChosen: color => { rail.controller.drawingStrokeColor = color }
    }
    StyledDialog {
        id: strokeWidthDialog
        theme: rail.theme; title: "描边粗细"; width: 310; modal: true
        parent: Overlay.overlay; anchors.centerIn: parent
        contentItem: ColumnLayout {
            PropertyField {
                theme: rail.theme; controller: rail.controller; label: "粗细（px）"
                fieldObjectName: "drawingStrokeWidthValue"
                minimum: 0; maximum: 10000; value: rail.controller.drawingStrokeWidth
                onEdited: value => { rail.controller.drawingStrokeWidth = value }
            }
            ActionButton {
                Layout.alignment: Qt.AlignRight
                theme: rail.theme; text: "完成"; primary: true; onClicked: strokeWidthDialog.close()
            }
        }
    }
}
