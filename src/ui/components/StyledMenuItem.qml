import QtQuick
import QtQuick.Controls

MenuItem {
    id: item
    required property var theme
    property bool destructive: false
    implicitWidth: 220; implicitHeight: 40
    contentItem: Text {
        textFormat: Text.PlainText; text: item.text; font: item.font
        leftPadding: 12; rightPadding: 24
        verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight
        color: !item.enabled ? item.theme.disabled : item.destructive ? item.theme.danger : item.theme.foreground
    }
    arrow: Text {
        x: parent.width - width - 12; anchors.verticalCenter: parent.verticalCenter
        text: "›"; color: item.theme.foreground; font.pixelSize: 18; visible: !!item.subMenu
    }
    background: Rectangle {
        implicitWidth: 220; implicitHeight: 40; radius: 4
        color: item.highlighted ? item.theme.hover : "transparent"
    }
}
