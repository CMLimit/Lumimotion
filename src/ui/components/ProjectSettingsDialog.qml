import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

StyledDialog {
    id: dialog
    required property var controller
    property bool creating: false
    signal creationRequested(int canvasWidth, int canvasHeight, int fps, int durationMs)
    title: creating ? "新建项目" : "项目属性"; width: 420; modal: true
    property string message: ""
    onAboutToShow: {
        const settings = creating ? controller.defaultProjectSettings() : {
            width: controller.projectWidth, height: controller.projectHeight,
            fps: controller.fps, durationMs: controller.durationMs
        }
        widthInput.value = settings.width
        heightInput.value = settings.height
        fpsInput.value = settings.fps
        durationInput.text = (settings.durationMs / 1000).toFixed(3)
        message = ""
    }
    contentItem: ColumnLayout {
        spacing: 14
        RowLayout {
            Text { text: "画布宽度（像素）"; color: dialog.theme.foreground; Layout.fillWidth: true }
            SpinBox { id: widthInput; objectName: "projectWidth"; from: 1; to: 8192; editable: true }
        }
        RowLayout {
            Text { text: "画布高度（像素）"; color: dialog.theme.foreground; Layout.fillWidth: true }
            SpinBox { id: heightInput; objectName: "projectHeight"; from: 1; to: 8192; editable: true }
        }
        RowLayout {
            Text { text: "帧率（FPS）"; color: dialog.theme.foreground; Layout.fillWidth: true }
            SpinBox { id: fpsInput; objectName: "projectFps"; from: 1; to: 120; editable: true }
        }
        RowLayout {
            Text { text: "项目时长（秒）"; color: dialog.theme.foreground; Layout.fillWidth: true }
            TextField {
                id: durationInput; objectName: "projectDuration"; Layout.preferredWidth: 140
                color: dialog.theme.foreground; selectByMouse: true
                validator: DoubleValidator { locale: "C"; bottom: 1; top: dialog.controller.maxProjectDurationMs / 1000; decimals: 3; notation: DoubleValidator.StandardNotation }
            }
        }
        Text { visible: !dialog.creating; text: "更改画布不会移动图层。缩短时长前，请先将图层调整到新时长内。"; color: dialog.theme.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
        Text { text: dialog.message; color: "#ffbdab"; wrapMode: Text.Wrap; Layout.fillWidth: true; visible: text.length > 0 }
        RowLayout {
            Item { Layout.fillWidth: true }
            ActionButton { theme: dialog.theme; text: "取消"; onClicked: dialog.close() }
            ActionButton {
                theme: dialog.theme; primary: true
                objectName: dialog.creating ? "createProject" : "applyProjectSettings"
                text: dialog.creating ? "创建" : "应用"
                onClicked: {
                    if (!durationInput.acceptableInput) {
                        dialog.message = "请输入 1 到 %1 秒的时长。".arg(dialog.controller.maxProjectDurationMs / 1000)
                        return
                    }
                    const duration = Math.round(Number(durationInput.text) * 1000)
                    if (dialog.creating) {
                        dialog.close()
                        dialog.creationRequested(widthInput.value, heightInput.value, fpsInput.value, duration)
                    } else if (dialog.controller.configureProject(widthInput.value, heightInput.value, fpsInput.value, duration)) dialog.close()
                    else dialog.message = dialog.controller.lastError
                }
            }
        }
    }
}
