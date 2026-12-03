import QtQuick
import QtQuick.Controls

ActionButton {
    id: button
    required property var controller
    required property var clip
    required property string trackName
    required property string trackLabel
    readonly property int frame: controller.currentFrame
    readonly property bool keyHere: {
        const revision = controller.projectRevision
        return !!clip && visible && controller.hasPropertyKey(clip.id, trackName, frame)
    }
    readonly property bool frameInClip: !!clip
        && frame >= Math.ceil(clip.startMs * controller.fps / 1000)
        && frame < Math.ceil(clip.endMs * controller.fps / 1000)
    enabled: frameInClip && !clip.locked
    text: (keyHere ? "删除" : "添加") + trackLabel + "关键帧"
    Accessible.name: text
    ToolTip.visible: hovered
    ToolTip.text: text
    onClicked: controller.togglePropertyKey(clip.id, trackName, frame)

    contentItem: Item {
        Rectangle {
            anchors.centerIn: parent
            width: 13; height: 13; rotation: 45; radius: 1
            border.width: 2
            border.color: !button.enabled ? button.theme.disabled : button.keyHere ? button.theme.playhead : button.theme.muted
            color: button.keyHere ? border.color : "transparent"
            antialiasing: true
        }
    }
}
