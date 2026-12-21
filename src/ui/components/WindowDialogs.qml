import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs

Item {
    id: dialogs
    required property var owner
    required property var controller
    required property var theme
    function openFile() { openDialog.open() }
    function saveFile() { saveDialog.open() }
    function showError() { errorDialog.open() }
    function showUnsaved() { unsavedDialog.open() }
    function showSettings() { settingsDialog.open() }
    function showProjectSettings() { projectSettingsDialog.open() }
    function showNewProject() { newProjectDialog.open() }
    function showRecovery() { recoveryDialog.entries = controller.recoveryEntries(); recoveryDialog.open() }

    Connections {
        target: dialogs.controller
        function onAutoSaveFailed() { errorDialog.open() }
        function onEditRejected(message) {
            rejectedLabel.text = message
            rejectedDialog.open()
        }
    }

    ProjectSettingsDialog {
        id: projectSettingsDialog; objectName: "projectSettingsDialog"; theme: dialogs.theme; controller: dialogs.controller
        parent: dialogs.owner.contentItem; anchors.centerIn: parent
    }
    ProjectSettingsDialog {
        id: newProjectDialog; objectName: "newProjectDialog"; theme: dialogs.theme; controller: dialogs.controller
        parent: dialogs.owner.contentItem; anchors.centerIn: parent
        creating: true
        onCreationRequested: (width, height, fps, durationMs) => dialogs.owner.requestCreation(width, height, fps, durationMs)
    }

    StyledDialog {
        id: rejectedDialog
        theme: dialogs.theme
        parent: dialogs.owner.contentItem
        anchors.centerIn: parent
        modal: true
        width: 380
        title: "无法完成编辑"
        standardButtons: Dialog.Ok
        contentItem: Text {
            id: rejectedLabel
            textFormat: Text.PlainText
            color: dialogs.theme.foreground
            wrapMode: Text.Wrap
        }
    }
    FileDialog {
        id: openDialog; title: "打开工程"; nameFilters: ["动画工程 (*.luma)"]
        fileMode: FileDialog.OpenFile
        onAccepted: dialogs.owner.requestOpen(selectedFile)
    }
    FileDialog {
        id: saveDialog; objectName: "saveProjectDialog"; title: "保存工程"; nameFilters: ["动画工程 (*.luma)"]
        fileMode: FileDialog.SaveFile; defaultSuffix: "luma"
        function saveSelection(file) {
            if (dialogs.controller.saveAs(file)) dialogs.owner.runPending()
            else errorDialog.open()
        }
        onAccepted: saveSelection(selectedFile)
        onRejected: dialogs.owner.clearPending()
    }
    StyledDialog {
        id: unsavedDialog; objectName: "unsavedDialog"; theme: dialogs.theme; parent: dialogs.owner.contentItem; anchors.centerIn: parent; modal: true
        title: "保存更改？"; width: 390
        onRejected: dialogs.owner.clearPending()
        contentItem: ColumnLayout {
            spacing: 20
            Text { text: "当前工程有尚未保存的更改。"; color: dialogs.theme.foreground; Layout.fillWidth: true; wrapMode: Text.Wrap }
            RowLayout {
                Item { Layout.fillWidth: true }
                ActionButton { objectName: "cancelUnsavedAction"; theme: dialogs.theme; text: "取消"; onClicked: unsavedDialog.reject() }
                ActionButton { theme: dialogs.theme; text: "不保存"; outlined: true; onClicked: { unsavedDialog.close(); dialogs.owner.runPending() } }
                ActionButton { theme: dialogs.theme; text: "保存"; primary: true; onClicked: { unsavedDialog.close(); dialogs.owner.saveCurrent() } }
            }
        }
    }
    StyledDialog {
        id: errorDialog; theme: dialogs.theme; parent: dialogs.owner.contentItem; anchors.centerIn: parent; modal: true
        title: "无法完成操作"; standardButtons: Dialog.Ok; width: 390
        contentItem: Text { textFormat: Text.PlainText; text: dialogs.controller.lastError; color: dialogs.theme.foreground; wrapMode: Text.Wrap }
    }
    StyledDialog {
        id: recoveryDialog; theme: dialogs.theme; parent: dialogs.owner.contentItem; anchors.centerIn: parent; modal: true
        title: "恢复自动保存版本"; width: 460; height: 360
        property var entries: []
        contentItem: ColumnLayout {
            Text { text: "恢复后将作为未保存的新工程打开。"; color: dialogs.theme.muted; Layout.fillWidth: true; wrapMode: Text.Wrap }
            ListView {
                id: recoveryList; Layout.fillWidth: true; Layout.fillHeight: true; clip: true; model: recoveryDialog.entries
                delegate: ItemDelegate {
                    required property var modelData
                    width: recoveryList.width; text: modelData.label
                    onClicked: { dialogs.owner.pendingRecovery = modelData.path; recoveryDialog.close(); dialogs.owner.requestAction("recover") }
                }
                Text { anchors.centerIn: parent; visible: recoveryList.count === 0; text: "暂无自动保存版本"; color: dialogs.theme.muted }
            }
            ActionButton { theme: dialogs.theme; text: "关闭"; outlined: true; Layout.alignment: Qt.AlignRight; onClicked: recoveryDialog.close() }
        }
    }
    StyledDialog {
        id: settingsDialog; theme: dialogs.theme; parent: dialogs.owner.contentItem; anchors.centerIn: parent; modal: true
        title: "自动保存设置"; width: 410
        onAboutToShow: { autoSaveToggle.checked = dialogs.controller.autoSaveEnabled; autoSaveMinutes.value = dialogs.controller.autoSaveMinutes }
        contentItem: ColumnLayout {
            spacing: 16
            CheckBox {
                id: autoSaveToggle; objectName: "autoSaveToggle"; text: "启用自动保存"; checked: true
                contentItem: Text { text: autoSaveToggle.text; color: dialogs.theme.foreground; verticalAlignment: Text.AlignVCenter; leftPadding: autoSaveToggle.indicator.width + autoSaveToggle.spacing }
            }
            RowLayout {
                Text { text: "保存间隔（分钟）"; color: dialogs.theme.foreground }
                Item { Layout.fillWidth: true }
                SpinBox { id: autoSaveMinutes; objectName: "autoSaveMinutes"; from: 1; to: 60; value: 2; editable: true }
            }
            Text { text: "自动保存版本单独保存，不会覆盖手动保存的工程。"; color: dialogs.theme.muted; wrapMode: Text.Wrap; Layout.fillWidth: true }
            RowLayout {
                Item { Layout.fillWidth: true }
                ActionButton { theme: dialogs.theme; text: "取消"; onClicked: settingsDialog.close() }
                ActionButton { theme: dialogs.theme; primary: true; objectName: "applyAutoSave"; text: "应用"; onClicked: { dialogs.controller.configureAutoSave(autoSaveToggle.checked, autoSaveMinutes.value); settingsDialog.close() } }
            }
        }
    }
}

