import QtQuick
import QtQuick.Controls

Button {
    id: tool
    required property var theme
    property bool primary: false
    property bool outlined: false
    implicitWidth: Math.max(44, contentItem.implicitWidth + 24)
    implicitHeight: 40
    font.pixelSize: 14
    padding: 8
    hoverEnabled: true
    contentItem: Text {
        textFormat: Text.PlainText
        text: tool.text
        color: !tool.enabled ? tool.theme.disabled : tool.primary ? tool.theme.accentInk : tool.theme.foreground
        font: tool.font
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: tool.theme.controlRadius
        border.color: tool.visualFocus ? tool.theme.accent : tool.outlined ? tool.theme.stroke : "transparent"
        color: tool.primary && tool.enabled
            ? (tool.down ? Qt.darker(tool.theme.accent, 1.12) : tool.hovered ? Qt.lighter(tool.theme.accent, 1.1) : tool.theme.accent)
            : (tool.down ? tool.theme.pressed : tool.hovered ? tool.theme.hover : tool.outlined ? tool.theme.raised : "transparent")
    }
}
