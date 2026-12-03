import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: controls
    required property var theme
    required property var controller
    required property var clip
    Layout.fillWidth: true
    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Text { text: "运动路径"; color: controls.theme.muted }
        ComboBox {
            id: picker
            objectName: "layerPathGuidePicker"
            Layout.fillWidth: true; Layout.minimumWidth: 0
            textRole: "name"; valueRole: "id"
            model: {
                const revision = controls.controller.projectRevision
                return controls.visible ? controls.controller.layerPathGuideOptions(controls.clip.id) : []
            }
            enabled: model.length > 1
            currentIndex: model.length ? Math.max(0, indexOfValue(controls.clip?.pathGuideId ?? "")) : -1
            onActivated: index => controls.controller.setLayerPathGuide(controls.clip.id, valueAt(index), controls.clip.orientToPath)
            Accessible.name: "运动路径"
            ToolTip.visible: hovered
            ToolTip.text: "选择可编辑的矢量路径，也可以使用已隐藏的路径图层"
            contentItem: Text {
                text: picker.displayText; textFormat: Text.PlainText; color: controls.theme.foreground
                leftPadding: 8; rightPadding: picker.indicator?.width ?? 16
                elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
            }
            delegate: ItemDelegate {
                required property var modelData
                required property int index
                width: picker.width
                highlighted: picker.highlightedIndex === index
                contentItem: Text {
                    text: modelData.name; textFormat: Text.PlainText; color: controls.theme.foreground
                    elide: Text.ElideRight; verticalAlignment: Text.AlignVCenter
                }
            }
        }
    }
    CheckBox {
        objectName: "orientToPath"; text: "沿切线旋转"
        visible: !!controls.clip?.pathGuideId
        checked: controls.clip?.orientToPath ?? false
        onToggled: controls.controller.setLayerPathGuide(controls.clip.id, controls.clip.pathGuideId, checked)
    }
}
