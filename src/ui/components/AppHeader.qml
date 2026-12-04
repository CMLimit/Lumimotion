import QtQuick
import QtQuick.Layouts

Rectangle {
    id: header
    required property var theme
    required property var controller
    property bool exportAvailable: false
    signal newRequested()
    signal openRequested()
    signal saveRequested()
    signal saveAsRequested()
    signal importRequested()
    signal shortcutsRequested()
    signal closeProjectRequested()
    signal settingsRequested()
    signal projectSettingsRequested()
    signal recoveryRequested()
    signal packageRequested()
    signal exportRequested()
    height: 58
    color: header.theme.frame
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: header.theme.stroke }
    RowLayout {
        anchors.fill: parent; anchors.leftMargin: 20; anchors.rightMargin: 18; spacing: 10
        Canvas {
            Layout.preferredWidth: 30
            Layout.preferredHeight: 30
            onPaint: {
                const ctx = getContext("2d")
                ctx.resetTransform()
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = header.theme.accent
                ctx.fillStyle = header.theme.accent
                ctx.lineWidth = 2.2
                ctx.lineCap = "round"
                ctx.lineJoin = "round"
                ctx.beginPath()
                ctx.moveTo(4, 6)
                ctx.lineTo(4, 24)
                ctx.lineTo(11, 24)
                ctx.bezierCurveTo(19, 24, 13, 8, 24, 8)
                ctx.stroke()
                ctx.save()
                ctx.translate(25, 8)
                ctx.rotate(Math.PI / 4)
                ctx.fillRect(-2.5, -2.5, 5, 5)
                ctx.restore()
            }
        }
        Text {
            text: "LUMIMOTION"
            color: header.theme.foreground
            font.family: header.theme.displayFont
            font.weight: Font.DemiBold
            font.pixelSize: 17
            font.letterSpacing: 0.75
        }
        Rectangle { width: 1; height: 24; color: header.theme.stroke; Layout.leftMargin: 8; Layout.rightMargin: 8 }
        ActionButton {
            id: fileButton
            objectName: "fileMenuButton"; theme: header.theme; text: "文件"
            onClicked: fileMenu.popup(fileButton, 0, fileButton.height)
            StyledMenu {
                id: fileMenu; theme: header.theme
                StyledMenuItem { objectName: "newProjectMenuItem"; theme: header.theme; text: "新建\tCtrl+N"; onTriggered: header.newRequested() }
                StyledMenuItem { objectName: "openProjectMenuItem"; theme: header.theme; text: "打开…\tCtrl+O"; onTriggered: header.openRequested() }
                StyledMenuItem { theme: header.theme; text: "保存\tCtrl+S"; enabled: header.controller.hasOpenProject; onTriggered: header.saveRequested() }
                StyledMenuItem { theme: header.theme; text: "另存为…\tCtrl+Shift+S"; enabled: header.controller.hasOpenProject; onTriggered: header.saveAsRequested() }
                StyledMenuItem { objectName: "packageProjectMenuItem"; theme: header.theme; text: "打包工程与素材…"; enabled: header.controller.hasOpenProject && !header.controller.packaging; onTriggered: header.packageRequested() }
                StyledMenuItem { theme: header.theme; text: "导入素材…\tCtrl+I"; enabled: header.controller.hasOpenProject; onTriggered: header.importRequested() }
                StyledMenuItem {
                    objectName: "exportProjectMenuItem"; theme: header.theme; text: "导出…\tCtrl+M"
                    enabled: header.enabled && header.exportAvailable && header.controller.hasOpenProject
                    onTriggered: header.exportRequested()
                }
                StyledMenuItem { objectName: "closeProjectMenuItem"; theme: header.theme; text: "关闭项目\tCtrl+W"; enabled: header.controller.hasOpenProject; onTriggered: header.closeProjectRequested() }
            }
        }
        ActionButton {
            id: projectButton
            objectName: "projectMenuButton"; theme: header.theme; text: "项目"
            enabled: header.controller.hasOpenProject
            onClicked: projectMenu.popup(projectButton, 0, projectButton.height)
            StyledMenu {
                id: projectMenu; theme: header.theme
                StyledMenuItem { objectName: "openProjectSettings"; theme: header.theme; text: "项目属性…  Ctrl+Alt+Shift+K"; onTriggered: header.projectSettingsRequested() }
            }
        }
        Item { Layout.fillWidth: true }
        ColumnLayout {
            visible: header.controller.hasOpenProject
            Layout.maximumWidth: 260
            Layout.minimumWidth: 96
            spacing: 1
            Text {
                Layout.fillWidth: true
                textFormat: Text.PlainText
                text: header.controller.projectName
                color: header.theme.foreground
                elide: Text.ElideMiddle
                font.weight: Font.DemiBold
            }
            RowLayout {
                spacing: 6
                Rectangle {
                    width: 6; height: 6; radius: 3
                    color: header.controller.dirty ? header.theme.playhead : header.theme.accent
                }
                Text {
                    text: header.controller.dirty ? "有未保存更改" : "已保存"
                    color: header.theme.muted
                    font.pixelSize: 11
                }
            }
        }
        Rectangle { width: 1; height: 24; color: header.theme.stroke; Layout.leftMargin: 8; visible: header.controller.hasOpenProject }
        ActionButton { theme: header.theme; text: "设置"; onClicked: header.settingsRequested() }
        ActionButton { objectName: "showKeyboardShortcuts"; theme: header.theme; text: "快捷键"; onClicked: header.shortcutsRequested() }
        ActionButton { theme: header.theme; text: "恢复版本"; onClicked: header.recoveryRequested() }
        ActionButton { objectName: "exportVideo"; theme: header.theme; text: "导出"; primary: true; visible: header.exportAvailable && header.controller.hasOpenProject; onClicked: header.exportRequested() }
    }
}
