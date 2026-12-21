import QtQuick

Item {
    id: editor
    required property Item shape
    required property var theme
    required property int maximumLength
    signal committed(string text)
    signal canceled()
    property bool editing: false
    property string acceptedText: ""
    x: shape.x; y: shape.y
    transform: Rotation {
        origin.x: editor.shape.width * editor.shape.modelData.anchorRelativeX
        origin.y: editor.shape.height * editor.shape.modelData.anchorRelativeY
        angle: editor.shape.artworkAngle
    }

    function start(text, position, created) {
        acceptedText = text
        input.text = text
        editing = true
        input.forceActiveFocus()
        if (created) input.selectAll()
        else {
            const local = input.mapFromItem(parent, position.x, position.y)
            input.cursorPosition = input.positionAt(local.x, local.y)
        }
    }

    function commit() {
        if (editing) input.commitValue()
    }

    TextEdit {
        id: input
        objectName: "canvasTextInput"
        readonly property bool isPropertyInput: true
        readonly property real viewScale: editor.shape.textSceneScale
        font: editor.shape.layoutFont
        color: editor.shape.fillColor
        selectionColor: editor.theme.accent
        selectedTextColor: editor.theme.accentInk
        textFormat: TextEdit.PlainText
        selectByMouse: true
        wrapMode: editor.shape.modelData.autoTextBounds ? TextEdit.NoWrap : TextEdit.Wrap
        width: editor.shape.modelData.autoTextBounds ? Math.max(24, implicitWidth + 4) : editor.shape.referenceWidth
        height: Math.max(font.pixelSize, contentHeight)
        transform: Scale { xScale: input.viewScale; yScale: input.viewScale }
        function commitValue() {
            if (!editor.editing) return
            editor.editing = false
            editor.committed(text)
        }
        onTextChanged: {
            if (!editor.editing) return
            if (length <= editor.maximumLength) editor.acceptedText = text
            else {
                const caret = Math.min(cursorPosition, editor.acceptedText.length)
                text = editor.acceptedText
                cursorPosition = caret
            }
        }
        onActiveFocusChanged: if (!activeFocus) commitValue()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape) {
                editor.editing = false
                editor.canceled()
                event.accepted = true
            } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                       && (event.modifiers & Qt.ControlModifier)) {
                Qt.inputMethod.commit()
                commitValue()
                event.accepted = true
            }
        }
        Rectangle {
            anchors.fill: parent
            anchors.margins: -3 / Math.max(0.1, input.viewScale)
            color: "transparent"
            border.color: editor.theme.accent
            border.width: 1 / Math.max(0.1, input.viewScale)
            visible: input.activeFocus
        }
    }
}
