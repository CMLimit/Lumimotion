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
    property bool showAlpha: false
    signal colorChosen(color value)
    function readColor(value) {
        chosenColor = value
        hue = value.hsvHue < 0 ? 0 : value.hsvHue
        saturation = value.hsvSaturation
        brightness = value.hsvValue
        alpha = value.a
    }
    function openColor(value, caption) {
        title = caption
        readColor(value)
        open()
    }
    function hexColor() {
        const channels = [chosenColor.r, chosenColor.g, chosenColor.b]
        if (showAlpha) channels.push(chosenColor.a)
        return "#" + channels.map(channel => Math.round(channel * 255).toString(16).padStart(2, "0")).join("")
    }
    function setChannel(index, value) {
        const channels = [chosenColor.r, chosenColor.g, chosenColor.b, chosenColor.a]
        channels[index] = value / 255
        readColor(Qt.rgba(channels[0], channels[1], channels[2], channels[3]))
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
            Layout.fillWidth: true
            visible: picker.showAlpha
            Text { text: "不透明度"; color: picker.theme.foreground }
            Slider {
                objectName: "colorOpacity"
                Layout.fillWidth: true
                from: 0; to: 100; stepSize: 1; value: picker.alpha * 100
                Accessible.name: "颜色不透明度"
                onMoved: {
                    picker.alpha = value / 100
                    const color = picker.chosenColor
                    picker.chosenColor = Qt.rgba(color.r, color.g, color.b, picker.alpha)
                }
            }
            Text {
                Layout.preferredWidth: 46
                horizontalAlignment: Text.AlignRight
                text: Math.round(picker.alpha * 100) + "%"
                color: picker.theme.foreground
            }
        }
        RowLayout {
            Text { text: "颜色"; color: picker.theme.foreground }
            Rectangle { Layout.preferredWidth: 35; Layout.preferredHeight: 32; color: picker.chosenColor; radius: 4; border.color: "#8da19f" }
            TextField {
                id: hexInput; objectName: "colorHex"; Layout.fillWidth: true
                color: picker.theme.foreground; selectByMouse: true
                validator: RegularExpressionValidator { regularExpression: picker.showAlpha ? /^#[0-9a-fA-F]{6}([0-9a-fA-F]{2})?$/ : /^#[0-9a-fA-F]{6}$/ }
                placeholderText: picker.showAlpha ? "#RRGGBBAA" : "#RRGGBB"
                Binding { target: hexInput; property: "text"; value: picker.hexColor(); when: !hexInput.activeFocus }
                function commitValue() {
                    if (!acceptableInput) return
                    const r = parseInt(text.slice(1, 3), 16) / 255
                    const g = parseInt(text.slice(3, 5), 16) / 255
                    const b = parseInt(text.slice(5, 7), 16) / 255
                    const alpha = text.length === 9 ? parseInt(text.slice(7), 16) / 255 : 1
                    picker.readColor(Qt.rgba(r, g, b, alpha))
                }
                onEditingFinished: commitValue()
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Repeater {
                id: channelFields
                model: picker.showAlpha ? ["R", "G", "B", "A"] : ["R", "G", "B"]
                delegate: ColumnLayout {
                    required property int index
                    required property string modelData
                    Layout.fillWidth: true
                    spacing: 2
                    function commitIfFocused() { if (channelInput.activeFocus) channelInput.commitValue() }
                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        color: picker.theme.muted; text: modelData
                    }
                    TextField {
                        id: channelInput
                        objectName: "colorChannel" + modelData
                        Layout.fillWidth: true; Layout.preferredWidth: 58
                        color: picker.theme.foreground; horizontalAlignment: TextInput.AlignHCenter
                        selectByMouse: true
                        Accessible.name: modelData + "（0–255）"
                        validator: IntValidator { bottom: 0; top: 255 }
                        readonly property int channel: Math.round([picker.chosenColor.r, picker.chosenColor.g,
                                                                       picker.chosenColor.b, picker.chosenColor.a][index] * 255)
                        text: channel
                        function commitValue() {
                            if (acceptableInput) picker.setChannel(index, parseInt(text, 10))
                            text = Qt.binding(() => channel)
                        }
                        onEditingFinished: commitValue()
                    }
                }
            }
        }
        RowLayout {
            Item { Layout.fillWidth: true }
            ActionButton { theme: picker.theme; text: "取消"; onClicked: picker.close() }
            ActionButton {
                theme: picker.theme; primary: true; objectName: "acceptColor"; text: "确定"
                onClicked: {
                    if (hexInput.activeFocus) { hexInput.commitValue(); hexInput.focus = false }
                    for (let i = 0; i < channelFields.count; ++i) channelFields.itemAt(i).commitIfFocused()
                    picker.colorChosen(picker.chosenColor)
                    picker.close()
                }
            }
        }
    }
}
