import QtQuick
import QtQuick.Controls

MenuItem {
    id: item
    required property var theme
    property bool destructive: false
    property bool shown: true
    visible: shown
    implicitWidth: 264
    implicitHeight: shown ? 40 : 0
    height: implicitHeight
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
        radius: 4
        color: item.highlighted ? item.theme.hover : "transparent"
    }
}
