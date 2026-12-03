import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Rectangle {
    id: welcome
    objectName: "welcomeScreen"
    required property var theme
    required property var projects
    signal openRequested(url file)
    color: theme.panelDeep

    ColumnLayout {
        width: Math.min(880, parent.width - 112)
        anchors.top: parent.top; anchors.topMargin: 74
        anchors.bottom: parent.bottom; anchors.bottomMargin: 40
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 21

        Text {
            text: "最近项目"
            color: welcome.theme.foreground
            font.pixelSize: 27; font.weight: Font.DemiBold
        }
        Text {
            visible: history.count === 0
            text: "暂无最近项目"
            color: welcome.theme.muted
        }
        ListView {
            id: history
            objectName: "recentProjectsList"
            Layout.fillWidth: true; Layout.fillHeight: true
            clip: true
            model: welcome.projects
            ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

            delegate: ItemDelegate {
                id: entry
                objectName: "recentProjectEntry"
                required property var modelData
                width: history.width - 18
                height: 62
                leftPadding: 14; rightPadding: 14
                hoverEnabled: true
                Accessible.name: modelData.name
                Accessible.description: modelData.path
                onClicked: welcome.openRequested(modelData.url)
                Keys.onReturnPressed: welcome.openRequested(modelData.url)
                contentItem: Item {
                    Column {
                        width: parent.width
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Text {
                            width: parent.width
                            textFormat: Text.PlainText; text: entry.modelData.name
                            elide: Text.ElideRight
                            color: welcome.theme.foreground; font.pixelSize: 15; font.weight: Font.DemiBold
                        }
                        Text {
                            width: parent.width
                            textFormat: Text.PlainText; text: entry.modelData.path
                            elide: Text.ElideMiddle
                            color: welcome.theme.muted; font.pixelSize: 12
                        }
                    }
                }
                background: Rectangle {
                    radius: 5
                    color: entry.down ? welcome.theme.pressed : entry.hovered || entry.visualFocus
                        ? welcome.theme.raised : "transparent"
                    border.color: entry.visualFocus ? welcome.theme.accent : "transparent"
                    Rectangle {
                        anchors.bottom: parent.bottom; width: parent.width; height: 1
                        visible: !entry.hovered && !entry.visualFocus
                        color: welcome.theme.stroke
                    }
                }
            }
        }
    }
}
