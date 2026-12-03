import QtQuick
import QtQuick.Controls

Dialog {
    id: dialog
    required property var theme
    padding: 16
    background: Rectangle { color: dialog.theme.panel; radius: 10; border.color: dialog.theme.stroke }
    header: Rectangle {
        implicitHeight: 46
        color: dialog.theme.raised
        topLeftRadius: 10; topRightRadius: 10
        PanelTitle {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            anchors.leftMargin: 18
            text: dialog.title
            theme: dialog.theme
        }
    }
}
