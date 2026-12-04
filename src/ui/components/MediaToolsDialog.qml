import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LumiMotion.Native 1.0

StyledDialog {
    id: dialog
    objectName: "mediaToolsDialog"
    title: "安装音视频支持"
    width: 460; modal: true; focus: true
    parent: Overlay.overlay; anchors.centerIn: parent
    closePolicy: installer.busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    property var pending: null
    property bool resume: false

    function requireTools(action) {
        if (installer.available()) { action(); return }
        installer.clearError()
        pending = action
        resume = false
        open()
    }

    onClosed: {
        const action = pending
        pending = null
        if (resume && action) Qt.callLater(action)
        resume = false
    }

    MediaToolsInstaller {
        id: installer
        onCompleted: {
            if (!dialog.visible) return
            dialog.resume = true
            dialog.close()
        }
    }
    contentItem: ColumnLayout {
        spacing: 12
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap
            color: dialog.theme.foreground
            text: "当前操作需要 ffmpeg 和 ffprobe。确认后，LumiMotion 将从 Gyan.dev 或其 GitHub 镜像下载约 35 MB 的 FFmpeg，并安装到当前用户的 LumiMotion 数据目录。"
        }
        ProgressBar { Layout.fillWidth: true; visible: installer.busy; from: 0; to: 100; value: installer.progress }
        Text {
            Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText
            visible: installer.busy || installer.error.length > 0
            text: installer.busy ? (installer.progress < 96 ? "正在下载 FFmpeg… " + Math.floor(installer.progress / 0.95) + "%"
                                                          : "正在校验和安装 FFmpeg…") : installer.error
            color: installer.busy ? dialog.theme.foreground : dialog.theme.danger
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton {
                objectName: "cancelMediaToolsInstall"
                theme: dialog.theme; text: "取消"
                onClicked: { installer.cancel(); dialog.close() }
            }
            ActionButton {
                objectName: "confirmMediaToolsInstall"
                theme: dialog.theme; text: installer.error.length ? "重试下载" : "下载并安装"; primary: true
                enabled: !installer.busy
                onClicked: installer.install()
            }
        }
    }
}
