import QtQuick
import QtQuick.Controls

Rectangle {
    id: bar
    required property var viewport
    required property var theme
    implicitHeight: 36
    color: theme.panel
    Rectangle { width: parent.width; height: 1; color: bar.theme.stroke }
    Row {
        anchors.left: parent.left; anchors.leftMargin: bar.theme.panelMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        ActionButton {
            objectName: "canvasZoomOut"
            theme: bar.theme; text: "−"; width: 40; height: 32; padding: 0; font.pixelSize: 22
            enabled: bar.viewport.zoom > bar.viewport.minZoom
            Accessible.name: "缩小画布"
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
            onClicked: bar.viewport.zoomBy(-1)
        }
        Text {
            objectName: "canvasZoomLabel"
            width: Math.max(60, implicitWidth + 8); height: 32
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            readonly property real percent: 100 * bar.viewport.fitScale * bar.viewport.zoom
            text: Number(percent.toFixed(percent < 1 ? 2 : percent < 10 ? 1 : 0)) + "%"
            color: bar.theme.foreground; font.family: bar.theme.displayFont
            HoverHandler { id: zoomHint }
            ToolTip.visible: zoomHint.hovered
            ToolTip.text: "滚轮围绕指针缩放，中键拖动或按住空格拖动可平移"
        }
        ActionButton {
            objectName: "canvasZoomIn"
            theme: bar.theme; text: "+"; width: 40; height: 32; padding: 0; font.pixelSize: 22
            enabled: bar.viewport.zoom < bar.viewport.maxZoom
            Accessible.name: "放大画布"
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
            onClicked: bar.viewport.zoomBy(1)
        }
        ActionButton {
            objectName: "canvasFit"
            theme: bar.theme; text: "适应窗口"; height: 32; padding: 0
            onClicked: bar.viewport.fit()
            ToolTip.visible: hovered; ToolTip.text: "居中显示完整画布"
        }
    }
}
