import QtQuick
import QtQuick.Controls

Menu {
    id: menu
    required property var theme
    topPadding: 4; bottomPadding: 4
    delegate: StyledMenuItem { theme: menu.theme }
    background: Rectangle {
        implicitWidth: 200
        color: menu.theme.raised
        border.color: menu.theme.stroke
        radius: menu.theme.controlRadius
    }
}
