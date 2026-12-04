import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts

StyledDialog {
    id: dialog
    required property var controller
    required property var job
    required property var viewport
    required property var mediaTools
    title: "导出"
    width: 440; modal: true
    parent: Overlay.overlay; anchors.centerIn: parent
    closePolicy: job && job.busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    property bool started: false
    readonly property bool exportingVideo: format.currentIndex === 0
    readonly property bool exportingSequence: format.currentIndex === 2

    function showOptions() {
        const scale = Math.min(1, 4096 / Math.max(controller.projectWidth, controller.projectHeight))
        const multiple = exportingVideo ? 2 : 1
        pixelWidth.value = Math.max(multiple, Math.round(controller.projectWidth * scale / multiple) * multiple)
        pixelHeight.value = Math.max(multiple, Math.round(controller.projectHeight * scale / multiple) * multiple)
        frameRate.value = controller.fps
        started = false
        open()
    }

    contentItem: ColumnLayout {
        spacing: 10
        GridLayout {
            columns: 2; columnSpacing: 14; rowSpacing: 6
            Layout.fillWidth: true
            enabled: !dialog.job || !dialog.job.busy
            Text { text: "格式"; color: dialog.theme.foreground }
            ComboBox {
                id: format; objectName: "exportFormat"
                model: ["MP4 视频", "PNG 当前帧", "PNG 序列"]; Layout.fillWidth: true
                onActivated: if (dialog.exportingVideo) {
                    pixelWidth.value = Math.ceil(pixelWidth.value / 2) * 2
                    pixelHeight.value = Math.ceil(pixelHeight.value / 2) * 2
                }
            }
            Text { text: "宽度（像素）"; color: dialog.theme.foreground }
            SpinBox { id: pixelWidth; from: dialog.exportingVideo ? 2 : 1; to: 4096; stepSize: from; editable: true; Layout.fillWidth: true }
            Text { text: "高度（像素）"; color: dialog.theme.foreground }
            SpinBox { id: pixelHeight; from: dialog.exportingVideo ? 2 : 1; to: 4096; stepSize: from; editable: true; Layout.fillWidth: true }
            Text { text: "帧率"; color: dialog.theme.foreground; visible: dialog.exportingVideo || dialog.exportingSequence }
            SpinBox { id: frameRate; from: 1; to: 120; editable: true; Layout.fillWidth: true; visible: dialog.exportingVideo || dialog.exportingSequence }
            Text { text: "质量"; color: dialog.theme.foreground; visible: dialog.exportingVideo }
            ComboBox { id: quality; model: ["较小文件", "标准", "高质量"]; currentIndex: 1; Layout.fillWidth: true; visible: dialog.exportingVideo }
            Text { text: "H.264 编码"; color: dialog.theme.foreground; visible: dialog.exportingVideo }
            ComboBox { id: mode; model: ["自动", "CPU", "硬件加速"]; Layout.fillWidth: true; visible: dialog.exportingVideo }
        }
        ProgressBar { Layout.fillWidth: true; visible: dialog.job && dialog.job.busy; value: dialog.job ? dialog.job.progress : 0 }
        Text {
            Layout.fillWidth: true; visible: dialog.started
            text: dialog.job ? dialog.job.status : ""
            textFormat: Text.PlainText; wrapMode: Text.Wrap
            color: dialog.theme.foreground
        }
        RowLayout {
            Layout.alignment: Qt.AlignRight
            ActionButton {
                theme: dialog.theme
                text: dialog.job && dialog.job.busy ? "取消导出" : "关闭"
                onClicked: { if (dialog.job && dialog.job.busy) dialog.job.cancel(); else dialog.close() }
            }
            ActionButton {
                theme: dialog.theme; text: "选择输出位置"; primary: true
                enabled: dialog.job && !dialog.job.busy
                onClicked: {
                    const selectOutput = () => {
                        if (dialog.exportingSequence) sequenceFolder.open()
                        else target.open()
                    }
                    if (dialog.exportingVideo || dialog.job.imageExportUsesVideo(!dialog.exportingSequence))
                        dialog.mediaTools.requireTools(selectOutput)
                    else selectOutput()
                }
            }
        }
    }
    FileDialog {
        id: target
        title: dialog.exportingVideo ? "保存 MP4 视频" : "保存当前帧 PNG"
        fileMode: FileDialog.SaveFile
        nameFilters: dialog.exportingVideo ? ["MP4 视频 (*.mp4)"] : ["PNG 图片 (*.png)"]
        defaultSuffix: dialog.exportingVideo ? "mp4" : "png"
        onAccepted: {
            dialog.started = true
            if (dialog.exportingVideo)
                dialog.job.start(dialog.viewport, selectedFile, pixelWidth.value, pixelHeight.value,
                                 frameRate.value, quality.currentIndex, ["auto", "cpu", "gpu"][mode.currentIndex])
            else dialog.job.startPng(dialog.viewport, selectedFile, pixelWidth.value, pixelHeight.value)
        }
    }
    FolderDialog {
        id: sequenceFolder; title: "选择存放 PNG 序列的目录"
        onAccepted: {
            dialog.started = true
            dialog.job.startPngSequence(dialog.viewport, selectedFolder, pixelWidth.value, pixelHeight.value, frameRate.value)
        }
    }
}
