import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Shapes
import LumiMotion.Native 1.0

Rectangle {
    id: panel
    objectName: "assetLibrary"
    required property var theme
    required property var controller
    required property var mediaTools
    signal mediaError()

    Layout.preferredWidth: 238
    Layout.minimumWidth: 190
    Layout.fillHeight: true
    color: panel.theme.panel

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: panel.theme.panelHeaderHeight
            Layout.leftMargin: panel.theme.panelMargin
            Layout.rightMargin: panel.theme.panelMargin
            PanelTitle { objectName: "assetLibraryTitle"; theme: panel.theme; text: "素材库" }
            Item { Layout.fillWidth: true }
            Text {
                text: assetList.count + " 项"
                color: panel.theme.muted
                font.pixelSize: 12
            }
        }
        Rectangle { Layout.fillWidth: true; height: 1; color: panel.theme.stroke }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.margins: 10

            Column {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 8
                anchors.topMargin: 14
                spacing: 8
                visible: assetList.count === 0
                PanelTitle { theme: panel.theme; text: "还没有素材" }
                Text {
                    width: parent.width
                    text: "用左侧工具导入素材，或在画布上创建图形。"
                    color: panel.theme.muted
                    wrapMode: Text.Wrap
                    font.pixelSize: 13
                    lineHeight: 1.25
                }
            }
            ListView {
                id: assetList
                objectName: "assetLibraryList"
                anchors.fill: parent
                clip: true
                spacing: 4
                model: panel.controller.assets
                ScrollBar.vertical: ScrollBar {}

                delegate: Rectangle {
                    id: row
                    required property var modelData
                    required property int index
                    width: assetList.width - (assetList.contentHeight > assetList.height ? 12 : 0)
                    height: 58
                    radius: panel.theme.controlRadius
                    color: dragArea.containsMouse || assetMenu.opened ? panel.theme.hover : panel.theme.raised

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 7
                        anchors.rightMargin: 4
                        spacing: 4
                        Rectangle {
                            id: tile
                            Layout.preferredWidth: 38
                            Layout.preferredHeight: 38
                            Layout.rightMargin: 4
                            radius: 4
                            color: panel.theme.panelDeep
                            readonly property bool geometric: ["rectangle", "ellipse", "polygon", "path"].includes(row.modelData.type)
                            Image {
                                id: assetPreview
                                objectName: "libraryAssetPreview_" + row.index
                                anchors.fill: parent
                                anchors.margins: 3
                                source: row.modelData.isFile && !row.modelData.missing ? row.modelData.previewUrl : ""
                                sourceSize.width: row.modelData.type === "video" ? 0 : 64
                                sourceSize.height: row.modelData.type === "video" ? 0 : 64
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                            }
                            ToolIcon {
                                anchors.centerIn: parent
                                width: 24; height: 24
                                visible: !row.modelData.isFile && !tile.geometric && !["bitmap", "text"].includes(row.modelData.type)
                                kind: row.modelData.brushStroke ? "brush"
                                    : row.modelData.type === "path" ? "pen"
                                    : row.modelData.type === "polygon" && row.modelData.polygonSides === 3 ? "triangle"
                                    : row.modelData.type
                                ink: row.modelData.color
                            }
                            Loader {
                                anchors.centerIn: parent
                                active: row.modelData.type === "bitmap"
                                width: 30 * Math.min(1, row.modelData.bitmapWidth / Math.max(1, row.modelData.bitmapHeight))
                                height: 30 * Math.min(1, row.modelData.bitmapHeight / Math.max(1, row.modelData.bitmapWidth))
                                sourceComponent: RenderedMedia {
                                    image: {
                                        const version = row.modelData.bitmapId
                                        return panel.controller.bitmapThumbnail(row.modelData.id)
                                    }
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: row.modelData.type === "text"
                                text: row.modelData.text.slice(0, 2)
                                color: row.modelData.color; font.pixelSize: 13
                            }
                            Loader {
                                anchors.centerIn: parent
                                active: tile.geometric
                                readonly property real fit: 28 / Math.max(row.modelData.width, row.modelData.height)
                                width: row.modelData.width * fit
                                height: row.modelData.height * fit
                                sourceComponent: Item {
                                    id: thumbnailArt
                                    readonly property real stroke: row.modelData.strokeWidth > 0
                                        ? Math.min(12, Math.max(0.75, row.modelData.strokeWidth * parent.fit)) : 0
                                    Rectangle {
                                        anchors.fill: parent
                                        visible: row.modelData.type === "rectangle"
                                        color: row.modelData.color
                                        border.color: row.modelData.strokeColor
                                        border.width: parent.stroke
                                    }
                                    Shape {
                                        id: thumbnailEllipse
                                        anchors.fill: parent
                                        visible: row.modelData.type === "ellipse"
                                        ShapePath {
                                            fillColor: row.modelData.color
                                            strokeColor: row.modelData.strokeColor
                                            strokeWidth: thumbnailArt.stroke || -1
                                            PathAngleArc {
                                                centerX: thumbnailEllipse.width / 2; centerY: thumbnailEllipse.height / 2
                                                radiusX: centerX; radiusY: centerY
                                                sweepAngle: 360; moveToStart: true
                                            }
                                        }
                                    }
                                    VectorArtwork {
                                        anchors.fill: parent
                                        visible: row.modelData.type === "polygon" || row.modelData.type === "path"
                                        type: row.modelData.type; selected: false; fill: row.modelData.color
                                        closed: row.modelData.pathClosed; points: row.modelData.pathPoints
                                        sides: row.modelData.polygonSides
                                        stroke: row.modelData.strokeColor; strokeWidth: parent.stroke
                                    }
                                }
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: row.modelData.missing
                                text: "!"
                                color: panel.theme.playhead
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: !row.modelData.missing && (row.modelData.type === "audio"
                                    || (row.modelData.type === "video" && assetPreview.status !== Image.Ready))
                                text: row.modelData.type === "video" ? "▶" : "♫"
                                color: panel.theme.accent
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 1
                            Text {
                                Layout.fillWidth: true
                                textFormat: Text.PlainText
                                text: row.modelData.name
                                color: panel.theme.foreground
                                elide: Text.ElideMiddle
                                font.pixelSize: 13
                            }
                            Text {
                                Layout.fillWidth: true
                                text: row.modelData.missing ? "原文件丢失"
                                    : row.modelData.type === "image" ? "图片"
                                    : row.modelData.type === "bitmap" ? "位图图形"
                                    : row.modelData.type === "video" ? "视频"
                                    : row.modelData.type === "audio" ? "音频"
                                    : row.modelData.type === "svg" ? "SVG"
                                    : row.modelData.type === "text" ? "文字" : "图形"
                                color: row.modelData.missing ? panel.theme.playhead : panel.theme.muted
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                        ActionButton {
                            id: addButton
                            objectName: "addLibraryAsset_" + row.index
                            theme: panel.theme
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 38
                            padding: 2
                            text: "+"
                            contentItem: Item {
                                ToolIcon { anchors.centerIn: parent; width: 19; height: 19; kind: "addAsset"; ink: panel.theme.foreground }
                            }
                            Accessible.name: "添加到画布：" + row.modelData.name
                            enabled: !row.modelData.missing
                            ToolTip.visible: hovered
                            ToolTip.text: Accessible.name
                            onClicked: if (!panel.controller.addAssetToCanvas(row.modelData.id)) panel.mediaError()
                        }
                        ActionButton {
                            id: moreButton
                            objectName: "libraryAssetMenu_" + row.index
                            theme: panel.theme
                            Layout.preferredWidth: 34
                            Layout.preferredHeight: 38
                            padding: 2
                            text: "⋯"
                            contentItem: Item {
                                ToolIcon { anchors.centerIn: parent; width: 19; height: 19; kind: "more"; ink: panel.theme.foreground }
                            }
                            Accessible.name: "素材操作：" + row.modelData.name
                            ToolTip.visible: hovered && !assetMenu.opened
                            ToolTip.text: "素材操作"
                            onClicked: assetMenu.popup(moreButton, moreButton.width, 0)
                        }
                    }
                    StyledMenu {
                        id: assetMenu
                        theme: panel.theme
                        StyledMenuItem {
                            objectName: "addAssetToCanvasMenu_" + row.index; theme: panel.theme; text: "添加到画布"
                            enabled: !row.modelData.missing
                            onTriggered: if (!panel.controller.addAssetToCanvas(row.modelData.id)) panel.mediaError()
                        }
                        StyledMenuItem {
                            objectName: "addAssetAtPlayheadMenu_" + row.index; theme: panel.theme; text: "插入到播放头"
                            enabled: !row.modelData.missing
                            onTriggered: if (!panel.controller.addAssetToTimeline(row.modelData.id, panel.controller.currentFrame)) panel.mediaError()
                        }
                        StyledMenuItem {
                            objectName: "relinkLibraryMedia_" + row.index
                            theme: panel.theme
                            shown: row.modelData.type === "video" || row.modelData.type === "audio"
                            text: "重新关联音视频…"
                            onTriggered: {
                                relinkMediaDialog.assetId = row.modelData.id
                                relinkMediaDialog.open()
                            }
                        }
                        StyledMenuItem {
                            theme: panel.theme
                            shown: row.modelData.missing && ["image", "svg"].includes(row.modelData.type)
                            text: "重新关联图片…"
                            onTriggered: {
                                relinkImageDialog.assetId = row.modelData.id
                                relinkImageDialog.vectorImage = row.modelData.type === "svg"
                                relinkImageDialog.open()
                            }
                        }
                        StyledMenuItem {
                            objectName: "removeLibraryAsset_" + row.index
                            theme: panel.theme
                            destructive: true
                            text: "删除素材及其图层"
                            onTriggered: {
                                const assetId = row.modelData.id
                                Qt.callLater(() => panel.controller.removeAsset(assetId))
                            }
                        }
                    }
                    MouseArea {
                        id: dragArea
                        objectName: "dragLibraryAsset_" + row.index
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.rightMargin: addButton.width + moreButton.width + 8
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        hoverEnabled: true
                        preventStealing: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                        property point pressPoint

                        function followPointer(mouse) {
                            const point = mapToItem(dragBadge.parent, mouse.x, mouse.y)
                            dragBadge.x = point.x
                            dragBadge.y = point.y
                        }

                        onPressed: mouse => { pressPoint = Qt.point(mouse.x, mouse.y) }
                        onPositionChanged: mouse => {
                            if (!pressed || row.modelData.missing || !(mouse.buttons & Qt.LeftButton)) return
                            if (!dragBadge.Drag.active &&
                                    Math.hypot(mouse.x - pressPoint.x, mouse.y - pressPoint.y) < 8) return
                            followPointer(mouse)
                            if (!dragBadge.Drag.active) {
                                dragBadge.assetId = row.modelData.id
                                dragBadge.assetName = row.modelData.name
                                dragBadge.Drag.active = true
                            }
                        }
                        onReleased: mouse => {
                            if (mouse.button !== Qt.LeftButton || !dragBadge.Drag.active) return
                            followPointer(mouse)
                            dragBadge.Drag.drop()
                        }
                        onClicked: mouse => { if (mouse.button === Qt.RightButton) assetMenu.popup() }
                        onCanceled: if (dragBadge.Drag.active) dragBadge.Drag.cancel()
                    }
                }
            }
        }
    }

    FileDialog {
        id: relinkImageDialog
        property string assetId
        property bool vectorImage
        title: "选择替换图片"
        nameFilters: vectorImage ? ["SVG (*.svg)"] : ["图片 (*.png *.jpg *.jpeg *.bmp *.webp *.tif *.tiff)"]
        onAccepted: if (!panel.controller.relinkImage(assetId, selectedFile, true)) panel.mediaError()
    }
    FileDialog {
        id: relinkMediaDialog
        property string assetId
        title: "选择替换的音视频素材"; fileMode: FileDialog.OpenFile
        nameFilters: ["音视频 (*.mp4 *.mov *.m4a *.mp3 *.wav)", "所有文件 (*)"]
        onAccepted: {
            const id = assetId, file = selectedFile
            panel.mediaTools.requireTools(() => { if (!panel.controller.relinkMedia(id, file, true)) panel.mediaError() })
        }
    }

    Item {
        id: dragBadge
        parent: Overlay.overlay
        z: 100
        property string assetId
        property string assetName
        Drag.keys: ["lumimotion-library-asset"]
        Drag.supportedActions: Qt.CopyAction
        Drag.proposedAction: Qt.CopyAction
        visible: Drag.active

        Rectangle {
            x: 12; y: 12
            width: Math.min(220, badgeText.implicitWidth + 22)
            height: 32
            radius: 6
            color: panel.theme.panelDeep
            border.color: panel.theme.accent
            Text {
                id: badgeText
                anchors.fill: parent
                anchors.leftMargin: 11; anchors.rightMargin: 11
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
                text: dragBadge.assetName
                color: panel.theme.foreground
                font.pixelSize: 13
            }
        }
    }
}
