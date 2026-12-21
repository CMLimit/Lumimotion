import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: editor
    required property var theme
    required property var controller
    readonly property bool visibleDialog: numbers.visible || colors.visible
    property string layerId: ""
    property string trackName: ""
    property int frame: -1
    property real time: -1

    function edit(id, name, label, targetFrame, exactTime) {
        const key = controller.propertyKeyValue(id, name, targetFrame, exactTime)
        if (key.x === undefined && key.color === undefined) return
        layerId = id
        trackName = name
        frame = targetFrame
        time = exactTime
        if (key.color !== undefined) {
            colors.showAlpha = key.alpha
            colors.openColor(key.color, "编辑关键帧 · " + label)
        } else {
            numbers.title = "编辑关键帧 · " + label
            numbers.vector = key.vector
            numbers.invalid = false
            first.text = String(key.x)
            second.text = String(key.y)
            numbers.open()
            first.forceActiveFocus()
            first.selectAll()
        }
    }

    ColorPickerDialog {
        id: colors
        parent: Overlay.overlay; anchors.centerIn: parent
        theme: editor.theme
        onColorChosen: color => editor.controller.setPropertyKeyColor(editor.layerId, editor.trackName,
                                                                      editor.frame, editor.time, color)
    }
    StyledDialog {
        id: numbers
        objectName: "keyframeValueDialog"
        property bool vector: false
        property bool invalid: false
        theme: editor.theme
        parent: Overlay.overlay; anchors.centerIn: parent
        modal: true; width: 340
        function apply() {
            if (!first.text.trim() || (vector && !second.text.trim())
                || !editor.controller.setPropertyKeyValue(editor.layerId, editor.trackName, editor.frame, editor.time,
                                                          Qt.point(Number(first.text), vector ? Number(second.text) : 0))) {
                invalid = true
                return
            }
            close()
        }
        contentItem: ColumnLayout {
            Label {
                text: !numbers.vector ? "数值" : editor.trackName === "scale" ? "宽度" : "X"
                color: editor.theme.foreground
            }
            TextField {
                id: first
                objectName: "keyframeValueFirst"
                Layout.fillWidth: true; selectByMouse: true
                onAccepted: numbers.apply()
            }
            Label {
                visible: numbers.vector
                text: editor.trackName === "scale" ? "高度" : "Y"
                color: editor.theme.foreground
            }
            TextField {
                id: second
                visible: numbers.vector
                Layout.fillWidth: true; selectByMouse: true
                onAccepted: numbers.apply()
            }
            Label { visible: numbers.invalid; text: "数值超出范围，或此关键帧已无法编辑"; color: editor.theme.danger }
        }
        footer: RowLayout {
            spacing: 8
            Item { Layout.fillWidth: true }
            ActionButton { theme: editor.theme; text: "取消"; onClicked: numbers.close() }
            ActionButton { theme: editor.theme; text: "应用"; onClicked: numbers.apply() }
        }
    }
}
