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

    SectionLabel { theme: controls.theme; text: "图层合成" }
    RowLayout {
        Layout.fillWidth: true
        Text { text: "混合模式"; color: controls.theme.muted }
        ComboBox {
            objectName: "layerBlendMode"
            Layout.fillWidth: true; Layout.minimumWidth: 0
            model: ["正常", "正片叠底", "滤色", "叠加"]
            currentIndex: controls.clip?.blendMode ?? 0
            onActivated: index => controls.controller.setLayerBlendMode(controls.clip.id, index)
            Accessible.name: "混合模式"
        }
    }
    RowLayout {
        Layout.fillWidth: true
        Text { text: "蒙版源"; color: controls.theme.muted }
        ComboBox {
            id: picker
            objectName: "layerMattePicker"
            Layout.fillWidth: true; Layout.minimumWidth: 0
            textRole: "name"; valueRole: "id"
            model: {
                const revision = controls.controller.projectRevision
                return controls.visible ? controls.controller.layerMatteOptions(controls.clip.id) : []
            }
            currentIndex: model.length ? Math.max(0, indexOfValue(controls.clip?.matteId ?? "")) : -1
            onActivated: index => controls.controller.setLayerMatte(
                controls.clip.id, valueAt(index), controls.clip.matteInverted, controls.clip.matteFeather)
            Accessible.name: "图层蒙版源"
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
        objectName: "layerMatteInvert"
        visible: !!controls.clip?.matteId
        text: "反相蒙版"
        checked: controls.clip?.matteInverted ?? false
        onToggled: controls.controller.setLayerMatte(
            controls.clip.id, controls.clip.matteId, checked, controls.clip.matteFeather)
    }
    PropertyField {
        theme: controls.theme; controller: controls.controller
        targetId: controls.clip?.id ?? ""; fieldObjectName: "layerMatteFeather"
        visible: !!controls.clip?.matteId
        label: "羽化 px"; minimum: 0; maximum: 96
        value: controls.clip?.matteFeather ?? 0
        onEdited: value => controls.controller.setLayerMatte(
            controls.clip.id, controls.clip.matteId, controls.clip.matteInverted, value)
    }
}
