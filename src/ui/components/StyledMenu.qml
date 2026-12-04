import QtQuick
import QtQuick.Controls

Menu {
    id: menu
    required property var theme
    property bool included: true
    topPadding: 4; bottomPadding: 4
    delegate: StyledMenuItem {
        id: entry
        theme: menu.theme
        shown: entry.subMenu?.included ?? true
        objectName: entry.subMenu?.objectName ? entry.subMenu.objectName + "Trigger" : ""
    }
    background: Rectangle {
        implicitWidth: 264
        color: menu.theme.raised
        border.color: menu.theme.stroke
        radius: menu.theme.controlRadius
    }
}
