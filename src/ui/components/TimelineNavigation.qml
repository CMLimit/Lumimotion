import QtQuick
import QtQuick.Controls

Rectangle {
    id: navigation
    required property var timeline
    readonly property var theme: timeline.theme
    color: theme.panel
    Rectangle { width: parent.width; height: 1; color: navigation.theme.stroke }

    Row {
        x: navigation.theme.panelMargin
        anchors.verticalCenter: parent.verticalCenter
        spacing: 4
        ActionButton {
            objectName: "timelineZoomOut"
            theme: navigation.theme; text: "−"; width: 40; height: 32; padding: 0; font.pixelSize: 22
            Accessible.name: "缩小时间轴"
            enabled: timeline.span < 1
            onClicked: timeline.zoomAtPlayhead(1 / 1.5)
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
        }
        Text {
            width: 70; height: 32
            horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
            text: Math.round(100 / timeline.span) + "%"
            color: navigation.theme.muted; font.family: navigation.theme.displayFont
        }
        ActionButton {
            objectName: "timelineZoomIn"
            theme: navigation.theme; text: "+"; width: 40; height: 32; padding: 0; font.pixelSize: 22
            Accessible.name: "放大时间轴"
            enabled: timeline.span > timeline.minSpan + 0.000000001
            onClicked: timeline.zoomAtPlayhead(1.5)
            ToolTip.visible: hovered; ToolTip.text: Accessible.name
        }
        ActionButton {
            objectName: "addBeatMarker"
            theme: navigation.theme; text: "打点"; height: 32
            enabled: timeline.canEditBeats
            ToolTip.visible: hovered; ToolTip.text: "在播放头添加节拍标记（Ctrl+Alt+M，播放中也可按 M）"
            onClicked: timeline.addBeatRequested()
        }
        ActionButton {
            objectName: "snapToBeats"
            theme: navigation.theme; text: "吸附"; height: 32
            checkable: true; checked: timeline.snapBeats; primary: checked
            onToggled: timeline.snapBeats = checked
            ToolTip.visible: hovered; ToolTip.text: checked ? "节拍吸附已开启" : "节拍吸附已关闭"
        }
    }
    Item {
        id: rail
        anchors.left: parent.left; anchors.leftMargin: timeline.layerColumnWidth
        anchors.right: parent.right; anchors.rightMargin: timeline.trackRightMargin
        anchors.verticalCenter: parent.verticalCenter; height: 30
        readonly property real gripWidth: Math.min(16, width / 4)
        readonly property real minimumThumb: 3 * gripWidth
        readonly property real travel: Math.max(1, width - minimumThumb)
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 10
            color: navigation.theme.panelDeep; radius: 5
        }
        Item {
            id: thumb
            x: timeline.range.x * rail.travel
            width: timeline.span * rail.travel + rail.minimumThumb
            height: rail.height
            Rectangle {
                anchors.fill: parent; anchors.topMargin: 5; anchors.bottomMargin: 5; radius: 7
                color: navigation.theme.raised
                border.color: navigation.theme.stroke
            }
            MouseArea {
                objectName: "timelineScrollThumb"
                anchors.fill: parent; anchors.leftMargin: rail.gripWidth; anchors.rightMargin: rail.gripWidth
                acceptedButtons: Qt.LeftButton; hoverEnabled: true; preventStealing: true
                cursorShape: timeline.span >= 1 ? Qt.ArrowCursor : pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                property real pressX
                property point originalRange
                function panTo(mouse) {
                    const delta = (mapToItem(rail, mouse.x, mouse.y).x - pressX) / rail.travel
                    timeline.setRange(originalRange.x + delta, originalRange.y - originalRange.x)
                }
                onPressed: mouse => {
                    pressX = mapToItem(rail, mouse.x, mouse.y).x
                    originalRange = timeline.range
                }
                onPositionChanged: mouse => { if (pressed) panTo(mouse) }
                onReleased: mouse => panTo(mouse)
                ToolTip.visible: containsMouse; ToolTip.delay: 600
                ToolTip.text: timeline.span >= 1 ? "放大时间轴后可拖动滑块横向滚动" : "拖动滑块浏览时间轴，拖动两端调整缩放"
            }
            Repeater {
                model: 2
                MouseArea {
                    id: grip
                    required property int index
                    readonly property bool leftEdge: index === 0
                    objectName: leftEdge ? "timelineScrollStart" : "timelineScrollEnd"
                    width: rail.gripWidth; height: parent.height; x: leftEdge ? 0 : parent.width - width
                    hoverEnabled: true; preventStealing: true; cursorShape: Qt.SizeHorCursor
                    property real pressX
                    property point originalRange
                    onPressed: mouse => { pressX = mapToItem(rail, mouse.x, mouse.y).x; originalRange = timeline.range }
                    function resizeTo(mouse) {
                        const delta = (mapToItem(rail, mouse.x, mouse.y).x - pressX) / rail.travel
                        if (leftEdge) {
                            const start = Math.max(0, Math.min(originalRange.y - timeline.minSpan, originalRange.x + delta))
                            timeline.setRange(start, originalRange.y - start)
                        } else {
                            const end = Math.min(1, Math.max(originalRange.x + timeline.minSpan, originalRange.y + delta))
                            timeline.setRange(originalRange.x, end - originalRange.x)
                        }
                    }
                    onPositionChanged: mouse => { if (pressed) resizeTo(mouse) }
                    onReleased: mouse => resizeTo(mouse)
                    Rectangle {
                        anchors.centerIn: parent; width: 3; height: 10; radius: 1
                        color: grip.containsMouse || grip.pressed ? navigation.theme.accent : navigation.theme.muted
                    }
                }
            }
        }
    }
}
