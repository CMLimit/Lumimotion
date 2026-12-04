import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Dialogs
import "components"

ApplicationWindow {
    id: root
    objectName: "editorWindow"
    width: 1440; height: 900; minimumWidth: 1050; minimumHeight: 680
    visible: true
    title: editor.hasOpenProject ? editor.projectName + (editor.dirty ? " •" : "") + " — LUMIMOTION" : "LUMIMOTION"
    color: appTheme.frame
    font.family: "Microsoft YaHei UI"
    font.pixelSize: 14

    Theme { id: appTheme }
    palette.window: appTheme.panel
    palette.windowText: appTheme.foreground
    palette.text: appTheme.foreground
    palette.buttonText: appTheme.foreground
    palette.button: appTheme.raised
    palette.base: appTheme.panelDeep
    palette.highlight: appTheme.accent
    palette.highlightedText: appTheme.accentInk
    property string pendingAction: ""
    property url pendingOpenUrl: ""
    property var pendingCreation: null
    property string pendingRecovery: ""
    property bool allowClose: false
    property string activeTool: "move"
    readonly property var exportJob: typeof videoExport === "undefined" ? null : videoExport
    readonly property bool exporting: !!exportJob && exportJob.busy
    readonly property bool layerShortcutsEnabled: editor.hasOpenProject && !exporting && !timeline.renaming && !timeline.reordering
        && !(activeFocusItem instanceof TextInput) && !(activeFocusItem instanceof TextEdit)
    readonly property var selectedLayer: editor.selectedLayerData ?? null

    function clearPending() {
        pendingAction = ""
        pendingOpenUrl = ""
        pendingCreation = null
        pendingRecovery = ""
    }
    function runPending() {
        const action = pendingAction
        const file = pendingOpenUrl
        const settings = pendingCreation
        const recovery = pendingRecovery
        clearPending()
        if (action === "new" && settings) {
            if (!editor.createProject(settings.width, settings.height, settings.fps, settings.durationMs)) dialogs.showError()
        } else if (action === "open") {
            if (!editor.openProject(file)) dialogs.showError()
        } else if (action === "close") editor.closeProject()
        else if (action === "quit") { allowClose = true; root.close() }
        else if (action === "recover") {
            if (!editor.restoreRecovery(recovery)) dialogs.showError()
        }
    }
    function requestCreation(width, height, fps, durationMs) {
        pendingCreation = {width: width, height: height, fps: fps, durationMs: durationMs}
        requestAction("new")
    }
    function requestOpen(file) {
        pendingOpenUrl = file
        requestAction("open")
    }
    function commitPropertyInput() {
        const input = activeFocusItem
        if (input && input.isPropertyInput) {
            Qt.inputMethod.commit()
            input.commitValue()
        }
    }
    function requestAction(action) {
        commitPropertyInput()
        pendingAction = action
        if (editor.dirty) dialogs.showUnsaved()
        else runPending()
    }
    function saveCurrent() {
        if (!editor.hasOpenProject) return
        commitPropertyInput()
        if (editor.currentPath.length === 0) dialogs.saveFile()
        else if (!editor.save()) dialogs.showError()
        else runPending()
    }
    function saveAsCurrent() {
        commitPropertyInput()
        clearPending()
        dialogs.saveFile()
    }
    onClosing: function(close) {
        if (editor.packaging) { close.accepted = false; return }
        if (root.exporting) { close.accepted = false; root.exportJob.cancel(); return }
        commitPropertyInput()
        if (editor.dirty && !allowClose) {
            close.accepted = false
            requestAction("quit")
        }
    }

    header: AppHeader {
        theme: appTheme; controller: editor
        exportAvailable: !!root.exportJob
        enabled: !root.exporting
        onNewRequested: dialogs.showNewProject()
        onOpenRequested: dialogs.openFile()
        onSaveRequested: { root.clearPending(); root.saveCurrent() }
        onSaveAsRequested: root.saveAsCurrent()
        onImportRequested: toolRail.openImport()
        onShortcutsRequested: keyboardBindings.showHelp()
        onCloseProjectRequested: root.requestAction("close")
        onSettingsRequested: dialogs.showSettings()
        onProjectSettingsRequested: dialogs.showProjectSettings()
        onRecoveryRequested: dialogs.showRecovery()
        onPackageRequested: { root.commitPropertyInput(); packageFolder.open() }
        onExportRequested: exportDialog.showOptions()
    }

    WelcomeScreen {
        anchors.fill: parent
        visible: !editor.hasOpenProject
        theme: appTheme; projects: editor.recentProjects
        onOpenRequested: file => root.requestOpen(file)
    }
    RowLayout {
        id: workspace
        objectName: "editorWorkspace"
        anchors.fill: parent; spacing: 0
        visible: editor.hasOpenProject
        enabled: visible
        focus: visible
        ToolRail {
            id: toolRail
            theme: appTheme; controller: editor; activeTool: root.activeTool; toolHints: keyboardBindings.toolHints
            mediaTools: mediaToolsDialog
            onToolSelected: tool => { root.activeTool = tool }
            onMediaError: dialogs.showError()
        }
        ColumnLayout {
            Layout.fillWidth: true; Layout.fillHeight: true; spacing: 0

            RowLayout {
                Layout.fillWidth: true; Layout.fillHeight: true; Layout.minimumHeight: 260; spacing: 1

                AssetPanel { theme: appTheme; controller: editor; mediaTools: mediaToolsDialog; onMediaError: dialogs.showError() }

                PreviewPanel {
                    id: previewPanel
                    theme: appTheme; controller: editor; activeTool: root.activeTool; renderJob: root.exportJob
                    spaceShortcutEnabled: root.layerShortcutsEnabled
                    onMoveToolRequested: root.activeTool = "move"
                    onMediaError: dialogs.showError()
                    onLayerContextRequested: (id, position) => timeline.openCanvasLayerMenu(id, position)
                    onImportRequested: toolRail.openImport()
                }

                InspectorPanel {
                    id: inspector; theme: appTheme; controller: editor; selectedLayer: root.selectedLayer
                    mediaTools: mediaToolsDialog
                    hasCanvasSelection: previewPanel.hasCanvasSelection
                    canApplySelectionMask: previewPanel.canApplySelectionMask
                    onApplySelectionMaskRequested: clipId => previewPanel.applySelectionMask(clipId)
                    onMediaError: dialogs.showError()
                    onAudioFadesRequested: layer => timeline.showAudioFades(layer)
                }
            }

            EditToolbar { id: editToolbar; theme: appTheme; controller: editor; selectedLayer: root.selectedLayer }

            TimelinePanel {
                id: timeline; theme: appTheme; controller: editor
                keyframeEditingEnabled: !root.exporting
                hasCanvasSelection: previewPanel.hasCanvasSelection
                onInspectLayerRequested: (layer, action) => inspector.openLayerAction(layer, action)
                onCanvasLayerAction: (id, action) => previewPanel.runLayerAction(id, action)
                onAddBeatRequested: {
                    previewPanel.endEraser()
                    editor.addBeatMarker()
                }
                onMediaError: dialogs.showError()
            }
        }
    }

    EditorShortcuts {
        id: keyboardBindings
        host: root; controller: editor; preview: previewPanel; timelinePanel: timeline
        tools: toolRail; toolbar: editToolbar; windowDialogs: dialogs; renderDialog: exportDialog; theme: appTheme
    }

    WindowDialogs { id: dialogs; owner: root; controller: editor; theme: appTheme }
    ExportDialog {
        id: exportDialog; theme: appTheme; controller: editor; job: root.exportJob
        viewport: previewPanel.outputCanvas; mediaTools: mediaToolsDialog
    }
    MediaToolsDialog { id: mediaToolsDialog; theme: appTheme }
    FolderDialog {
        id: packageFolder
        title: "选择存放工程包的目录"
        onAccepted: {
            editor.packageProject(selectedFolder)
            packageProgress.open()
        }
    }
    StyledDialog {
        id: packageProgress
        theme: appTheme; title: "打包工程与素材"; width: 480; modal: true
        parent: Overlay.overlay; anchors.centerIn: parent
        closePolicy: editor.packaging ? Popup.NoAutoClose : Popup.CloseOnEscape
        contentItem: ColumnLayout {
            spacing: 12
            Text { text: editor.packageStatus; color: appTheme.foreground; Layout.fillWidth: true; wrapMode: Text.Wrap; textFormat: Text.PlainText }
            ProgressBar { Layout.fillWidth: true; visible: editor.packaging; indeterminate: true }
            Text {
                Layout.fillWidth: true; visible: editor.packagedProjectPath.length > 0
                text: editor.packagedProjectPath; color: appTheme.muted; wrapMode: Text.WrapAnywhere; textFormat: Text.PlainText
            }
            ActionButton {
                Layout.alignment: Qt.AlignRight; theme: appTheme; text: "关闭"; enabled: !editor.packaging
                onClicked: packageProgress.close()
            }
        }
    }
    Connections {
        target: editor
        function onProjectReplaced() { root.activeTool = "move" }
    }

}
