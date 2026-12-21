import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import LumiMotion.Native 1.0

Button {
    id: picker
    required property var theme
    property string family: ""
    property string layerText: ""
    property string targetId: ""
    signal familyChosen(string family)
    onTargetIdChanged: chooser.close()
    onEnabledChanged: if (!enabled) chooser.close()

    objectName: "textFont"
    text: family || "默认字体"
    Accessible.name: "选择字体"
    padding: 8
    implicitHeight: 34
    onClicked: {
        const anchor = picker.mapToItem(chooser.parent, picker.width, 0)
        chooser.x = Math.max(8, Math.min(chooser.parent.width - chooser.width - 8, anchor.x - chooser.width))
        const below = anchor.y + height + 4
        chooser.y = below + chooser.height <= chooser.parent.height - 8
            ? below : Math.max(8, anchor.y - chooser.height - 4)
        chooser.open()
    }
    background: Rectangle {
        color: picker.down || picker.hovered ? picker.theme.hover : picker.theme.panelDeep
        border.color: picker.visualFocus || chooser.visible ? picker.theme.accent : picker.theme.stroke
        radius: picker.theme.controlRadius
    }
    contentItem: RowLayout {
        spacing: 6
        Text {
            Layout.fillWidth: true
            text: picker.text
            textFormat: Text.PlainText
            elide: Text.ElideRight
            color: picker.enabled ? picker.theme.foreground : picker.theme.disabled
        }
        Text { text: "▾"; color: picker.theme.muted }
    }

    Popup {
        id: chooser
        objectName: "fontPickerPopup"
        parent: Overlay.overlay
        width: Math.min(500, Math.max(16, parent.width - 16))
        height: Math.min(424, Math.max(16, parent.height - 16))
        padding: 10
        modal: true
        dim: false
        focus: true
        readonly property real nameColumnWidth: Math.floor((availableWidth - 12) * 0.48)
        readonly property var families: FontCatalog.families
        readonly property int script: FontCatalog.sampleScript(picker.layerText)
        readonly property var options: {
            const query = search.text.trim().toLocaleLowerCase()
            const rows = []
            if ("默认字体".includes(query))
                rows.push({family: "", name: "默认字体", available: true})
            if (picker.family && !families.includes(picker.family) && picker.family.toLocaleLowerCase().includes(query))
                rows.push({family: picker.family, name: picker.family + "（未安装）", available: false})
            for (const name of families) {
                if (name.toLocaleLowerCase().includes(query)) rows.push({family: name, name, available: true})
            }
            return rows
        }
        function choose(row) {
            if (!row) return
            picker.familyChosen(row.family)
            close()
        }
        onAboutToShow: search.clear()
        onOpened: {
            list.currentIndex = Math.max(0, options.findIndex(row => row.family === picker.family))
            list.positionViewAtIndex(list.currentIndex, ListView.Contain)
            search.forceActiveFocus()
        }

        background: Rectangle {
            color: picker.theme.panel
            border.color: picker.theme.stroke
            radius: picker.theme.controlRadius
        }
        contentItem: ColumnLayout {
            spacing: 6
            TextField {
                id: search
                objectName: "fontSearch"
                Layout.fillWidth: true
                placeholderText: "搜索字体"
                placeholderTextColor: picker.theme.muted
                color: picker.theme.foreground
                selectByMouse: true
                onTextChanged: {
                    if (!chooser.visible) return
                    list.currentIndex = 0
                    list.positionViewAtBeginning()
                }
                Keys.onDownPressed: list.incrementCurrentIndex()
                Keys.onUpPressed: list.decrementCurrentIndex()
                onAccepted: chooser.choose(chooser.options[list.currentIndex])
                background: Rectangle {
                    radius: picker.theme.controlRadius; color: picker.theme.panelDeep
                    border.color: search.activeFocus ? picker.theme.accent : picker.theme.stroke
                }
            }
            Row {
                Layout.fillWidth: true
                spacing: 10
                Text { width: chooser.nameColumnWidth; leftPadding: 8; text: "字体名称"; color: picker.theme.muted }
                Text { text: "字体预览"; color: picker.theme.muted }
            }
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: picker.theme.stroke }
            ListView {
                id: list
                objectName: "fontPreviewList"
                Layout.fillWidth: true; Layout.fillHeight: true
                clip: true
                reuseItems: true
                highlightFollowsCurrentItem: true
                model: chooser.visible ? chooser.options : []
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                delegate: ItemDelegate {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property string previewFamily: modelData.family || FontCatalog.defaultFamily
                    readonly property string sample: modelData.available
                        ? FontCatalog.previewSample(previewFamily, chooser.script) : ""
                    width: Math.max(0, list.width - 10)
                    height: 38
                    padding: 0
                    hoverEnabled: true
                    highlighted: ListView.isCurrentItem
                    Accessible.name: modelData.name
                    onClicked: chooser.choose(modelData)
                    background: Rectangle {
                        radius: 4
                        color: row.highlighted ? picker.theme.selected : row.hovered ? picker.theme.hover : "transparent"
                    }
                    contentItem: RowLayout {
                        spacing: 10
                        Text {
                            objectName: "fontRowName"
                            Layout.preferredWidth: chooser.nameColumnWidth
                            leftPadding: 8
                            text: row.modelData.name
                            textFormat: Text.PlainText
                            elide: Text.ElideRight
                            color: row.modelData.family === picker.family ? picker.theme.accent : picker.theme.foreground
                            verticalAlignment: Text.AlignVCenter
                        }
                        Text {
                            objectName: "fontRowPreview"
                            Layout.fillWidth: true
                            text: row.sample || "—"
                            textFormat: Text.PlainText
                            font.family: row.sample ? row.previewFamily : picker.font.family
                            font.pixelSize: 22
                            color: row.sample ? picker.theme.foreground : picker.theme.disabled
                            elide: Text.ElideRight
                            horizontalAlignment: Text.AlignLeft
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
                Text {
                    anchors.centerIn: parent
                    text: "没有匹配的字体"
                    color: picker.theme.muted
                    visible: list.count === 0
                }
            }
        }
    }
}
