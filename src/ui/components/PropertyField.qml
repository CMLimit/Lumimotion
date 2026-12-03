import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

RowLayout {
    id: field
    required property var theme
    required property var controller
    required property string label
    required property string fieldObjectName
    property real value: 0
    property real minimum: -10000000
    property real maximum: 10000000
    property real dragIncrement: 1
    property int numberWidth: 104
    property bool editing: false
    property string targetId: ""
    onTargetIdChanged: { if (editing) { editing = false; input.focus = false } }
    signal edited(real value)
    Layout.fillWidth: true
    Text { text: field.label; color: field.theme.muted; Layout.fillWidth: true }
    Item {
        Layout.preferredWidth: field.numberWidth; Layout.preferredHeight: 38
        Text {
            anchors.fill: parent; visible: !field.editing
            text: Number(field.value).toFixed(1)
            color: field.enabled ? field.theme.accent : field.theme.muted
            font.underline: field.enabled
            verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignRight; rightPadding: 4
        }
        MouseArea {
            id: scrub
            objectName: field.fieldObjectName + "Scrub"
            anchors.fill: parent; enabled: field.enabled && !field.editing
            hoverEnabled: true; cursorShape: Qt.SizeHorCursor
            property point origin
            property real initialValue: 0
            property real distance: 0
            property bool dragging: false
            onPressed: mouse => {
                const position = mapToGlobal(mouse.x, mouse.y)
                origin = Qt.point(Math.round(position.x), Math.round(position.y))
                initialValue = field.value; distance = 0; dragging = false
            }
            onPositionChanged: mouse => {
                if (!pressed) return
                const current = mapToGlobal(mouse.x, mouse.y)
                const dx = Math.round(current.x - origin.x)
                if (dragging && dx === 0) return
                if (!dragging && Math.abs(dx) < 3) return
                if (!dragging) { dragging = true; field.controller.beginContinuousEdit() }
                distance += dx
                field.controller.cursorWarp.move(origin.x, origin.y)
                field.edited(Math.max(field.minimum, Math.min(field.maximum, initialValue + distance * field.dragIncrement)))
            }
            onReleased: {
                if (dragging) { field.controller.endContinuousEdit(); dragging = false }
                else { field.editing = true; input.text = Number(field.value).toFixed(1); input.forceActiveFocus(); input.selectAll() }
            }
            onCanceled: { if (dragging) field.controller.endContinuousEdit(); dragging = false }
            Component.onDestruction: { if (dragging) field.controller.endContinuousEdit() }
            ToolTip.visible: containsMouse && !pressed; ToolTip.text: "拖动调整，单击输入"
        }
        TextField {
            id: input
            readonly property bool isPropertyInput: true
            objectName: field.fieldObjectName
            anchors.fill: parent; visible: field.editing
            horizontalAlignment: Text.AlignRight
            color: field.theme.foreground; selectByMouse: true
            validator: DoubleValidator { notation: DoubleValidator.StandardNotation }
            background: Rectangle { radius: 4; color: field.theme.panelDeep; border.color: field.theme.accent }
            Binding { target: input; property: "text"; value: Number(field.value).toFixed(1); when: !field.editing }
            function commitValue() {
                if (!field.editing) return
                const parsed = Number(text)
                const valid = text.trim().length > 0 && Number.isFinite(parsed)
                field.editing = false
                if (valid) field.edited(Math.max(field.minimum, Math.min(field.maximum, parsed)))
                text = Number(field.value).toFixed(1)
            }
            onEditingFinished: commitValue()
            Keys.onEscapePressed: event => { field.editing = false; event.accepted = true }
        }
    }
}
