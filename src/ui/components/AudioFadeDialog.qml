import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

StyledDialog {
    id: dialog
    objectName: "audioFadeDialog"
    required property var controller
    title: "音频渐入渐出"
    width: 380; modal: true
    parent: Overlay.overlay; anchors.centerIn: parent
    property string layerId: ""
    property int durationMs: 0
    readonly property bool validInput: fadeIn.acceptableInput && fadeOut.acceptableInput

    function openFor(layer) {
        layerId = layer.id
        durationMs = layer.endMs - layer.startMs
        fadeIn.text = String(layer.fadeInMs / 1000)
        fadeOut.text = String(layer.fadeOutMs / 1000)
        open()
    }
    onOpened: { fadeIn.forceActiveFocus(); fadeIn.selectAll() }
    onAccepted: controller.setAudioFades(layerId, Math.round(Number(fadeIn.text) * 1000), Math.round(Number(fadeOut.text) * 1000))
    contentItem: ColumnLayout {
        spacing: 10
        GridLayout {
            columns: 2; Layout.fillWidth: true
            Text { text: "渐入（秒）"; color: dialog.theme.foreground }
            TextField {
                id: fadeIn; objectName: "audioFadeInSeconds"; Layout.fillWidth: true
                selectByMouse: true; Accessible.name: "渐入秒数"
                validator: DoubleValidator { bottom: 0; top: 3600; decimals: 3; notation: DoubleValidator.StandardNotation; locale: "C" }
                onAccepted: if (dialog.validInput) dialog.accept()
            }
            Text { text: "渐出（秒）"; color: dialog.theme.foreground }
            TextField {
                id: fadeOut; objectName: "audioFadeOutSeconds"; Layout.fillWidth: true
                selectByMouse: true; Accessible.name: "渐出秒数"
                validator: DoubleValidator { bottom: 0; top: 3600; decimals: 3; notation: DoubleValidator.StandardNotation; locale: "C" }
                onAccepted: if (dialog.validInput) dialog.accept()
            }
        }
        Text {
            Layout.fillWidth: true
            visible: dialog.validInput && (Number(fadeIn.text) + Number(fadeOut.text)) * 1000 > dialog.durationMs
            text: "渐入和渐出会按比例缩短，以适应当前片段。"
            color: dialog.theme.muted; wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton { theme: dialog.theme; text: "取消"; onClicked: dialog.reject() }
            ActionButton { theme: dialog.theme; text: "确定"; primary: true; enabled: dialog.validInput; onClicked: dialog.accept() }
        }
    }
}
