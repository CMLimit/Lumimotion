import QtQuick

Text {
    required property var theme
    color: theme.muted
    font.pixelSize: 12
    font.weight: Font.Medium
}
