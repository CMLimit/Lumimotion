import QtQuick

Text {
    required property var theme
    color: theme.foreground
    font.pixelSize: theme.headingSize
    font.weight: Font.DemiBold
}
