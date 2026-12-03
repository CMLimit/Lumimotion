import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

StyledDialog {
    id: picker
    objectName: "colorPicker"
    property color chosenColor: "#55dcc1"
    property real hue: 0
    property real saturation: 0
    property real brightness: 1
    property real alpha: 1
    signal colorChosen(color value)
    function openColor(value, caption) {
        title = caption
        chosenColor = value
        hue = value.hsvHue < 0 ? 0 : value.hsvHue
        saturation = value.hsvSaturation
        brightness = value.hsvValue
        alpha = value.a
        open()
    }
    function updateColor() { chosenColor = Qt.hsva(hue, saturation, brightness, alpha) }
    modal: true; width: 360
    contentItem: ColumnLayout {
        spacing: 12
        Item {
            id: paletteArea
            objectName: "colorPalette"
            Layout.fillWidth: true; Layout.preferredHeight: 190
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: Qt.hsva(picker.hue, 1, 1, 1) }
                }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
            Rectangle {
                x: picker.saturation * paletteArea.width - width / 2
                y: (1 - picker.brightness) * paletteArea.height - height / 2
                width: 18; height: 18; radius: 9; color: "transparent"; border.color: "white"; border.width: 2
            }
            MouseArea {
                anchors.fill: parent; cursorShape: Qt.CrossCursor
                function choose(mouse) {
                    picker.saturation = Math.max(0, Math.min(1, mouse.x / width))
                    picker.brightness = 1 - Math.max(0, Math.min(1, mouse.y / height))
                    picker.updateColor()
                }
                onPressed: mouse => { if (hexInput.activeFocus) { hexInput.commitValue(); hexInput.focus = false } choose(mouse) }
                onPositionChanged: mouse => { if (pressed) choose(mouse) }
            }
        }
        Item {
            id: hueArea; Layout.fillWidth: true; Layout.preferredHeight: 20
            Rectangle {
                anchors.fill: parent; radius: 4
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "red" }
                    GradientStop { position: 0.1667; color: "yellow" }
                    GradientStop { position: 0.3333; color: "lime" }
                    GradientStop { position: 0.5; color: "cyan" }
                    GradientStop { position: 0.6667; color: "blue" }
                    GradientStop { position: 0.8333; color: "magenta" }
                    GradientStop { position: 1; color: "red" }
                }
            }
            Rectangle { x: picker.hue * hueArea.width - width / 2; width: 12; height: parent.height; radius: 3; color: "transparent"; border.color: "white"; border.width: 2 }
            MouseArea {
                anchors.fill: parent; cursorShape: Qt.PointingHandCursor
                function choose(mouse) { picker.hue = Math.max(0, Math.min(1, mouse.x / width)); picker.updateColor() }
                onPressed: mouse => { if (hexInput.activeFocus) { hexInput.commitValue(); hexInput.focus = false } choose(mouse) }
                onPositionChanged: mouse => { if (pressed) choose(mouse) }
            }
        }
        RowLayout {
            Text { text: "颜色"; color: picker.theme.foreground }
            Rectangle { Layout.preferredWidth: 35; Layout.preferredHeight: 32; color: picker.chosenColor; radius: 4; border.color: "#8da19f" }
            TextField {
                id: hexInput; objectName: "colorHex"; Layout.fillWidth: true
                color: picker.theme.foreground; selectByMouse: true
                validator: RegularExpressionValidator { regularExpression: /^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$/ }
                Binding { target: hexInput; property: "text"; value: picker.chosenColor.toString(); when: !hexInput.activeFocus }
                function commitValue() {
                    if (!acceptableInput) return
                    picker.chosenColor = text
                    picker.hue = picker.chosenColor.hsvHue < 0 ? 0 : picker.chosenColor.hsvHue
                    picker.saturation = picker.chosenColor.hsvSaturation
                    picker.brightness = picker.chosenColor.hsvValue
                    picker.alpha = picker.chosenColor.a
                }
                onEditingFinished: commitValue()
            }
        }
        RowLayout {
            Item { Layout.fillWidth: true }
            ActionButton { theme: picker.theme; text: "取消"; onClicked: picker.close() }
            ActionButton { theme: picker.theme; primary: true; objectName: "acceptColor"; text: "确定"; onClicked: { if (hexInput.activeFocus) { hexInput.commitValue(); hexInput.focus = false } picker.colorChosen(picker.chosenColor); picker.close() } }
        }
    }
}
