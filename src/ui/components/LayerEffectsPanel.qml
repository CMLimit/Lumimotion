import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: stack
    required property var theme
    required property var controller
    required property var clip
    readonly property var effects: clip?.layerEffects ?? []
    property var effectIds: []
    Layout.fillWidth: true
    spacing: 8

    function syncIds() {
        const ids = effects.map(effect => effect.id)
        if (ids.length !== effectIds.length || ids.some((id, index) => id !== effectIds[index]))
            effectIds = ids
    }
    onEffectsChanged: syncIds()
    Component.onCompleted: syncIds()
    function value(property) {
        const revision = controller.projectRevision
        return clip ? (controller.propertyAtFrame(clip.id, property, controller.currentFrame).x ?? 0) : 0
    }
    function color(property) {
        const rgb = value(property)
        return Qt.rgba(((rgb >> 16) & 255) / 255, ((rgb >> 8) & 255) / 255, (rgb & 255) / 255, 1)
    }

    SectionLabel { theme: stack.theme; text: "片段效果" }
    RowLayout {
        Layout.fillWidth: true
        ComboBox {
            id: effectTypes
            objectName: "layerEffectType"
            Layout.fillWidth: true; Layout.minimumWidth: 0
            model: stack.controller.layerEffectCatalog()
            textRole: "label"; valueRole: "type"
            Accessible.name: "效果类型"
        }
        ActionButton {
            objectName: "addLayerEffect"
            theme: stack.theme; text: "添加"
            enabled: stack.effects.length < stack.controller.maxLayerEffects
            onClicked: stack.controller.addLayerEffect(stack.clip.id, effectTypes.currentValue)
        }
    }
    RowLayout {
        Layout.fillWidth: true
        visible: stack.effects.length > 0 || stack.controller.hasCopiedLayerEffects
        ActionButton {
            theme: stack.theme; text: "复制全部"; Layout.fillWidth: true
            enabled: stack.effects.length > 0
            onClicked: stack.controller.copyLayerEffects(stack.clip.id, "")
        }
        ActionButton {
            objectName: "pasteLayerEffects"
            theme: stack.theme; text: "粘贴效果"; Layout.fillWidth: true
            enabled: stack.controller.hasCopiedLayerEffects && stack.effects.length < stack.controller.maxLayerEffects
            onClicked: if (!stack.controller.pasteLayerEffects(stack.clip.id)) effectError.open()
            ToolTip { id: effectError; text: "无法粘贴，片段的效果或工程关键帧已达上限"; timeout: 2500 }
        }
    }
    Repeater {
        model: stack.effectIds
        delegate: ColumnLayout {
            id: card
            required property int index
            required property string modelData
            readonly property var effect: stack.effects.find(item => item.id === modelData)
            property var fields: []
            Layout.fillWidth: true
            spacing: 5
            function syncFields() {
                const updated = effect?.parameters ?? []
                if (updated.length !== fields.length || updated.some((field, i) => field.property !== fields[i].property))
                    fields = updated
            }
            onEffectChanged: syncFields()
            Component.onCompleted: syncFields()
            Rectangle { Layout.fillWidth: true; implicitHeight: 1; color: stack.theme.stroke }
            RowLayout {
                Layout.fillWidth: true
                CheckBox {
                    objectName: "layerEffectEnabled-" + card.modelData
                    text: card.effect?.label ?? ""
                    checked: card.effect?.enabled ?? false
                    Layout.fillWidth: true
                    onToggled: stack.controller.setLayerEffectEnabled(stack.clip.id, card.modelData, checked)
                    Accessible.name: "启用" + text
                }
                ActionButton {
                    objectName: "layerEffectMenu-" + card.modelData
                    theme: stack.theme; text: "⋯"; Layout.preferredWidth: 38
                    Accessible.name: (card.effect?.label ?? "") + "的操作"
                    onClicked: actions.popup()
                    StyledMenu {
                        id: actions
                        theme: stack.theme
                        StyledMenuItem {
                            theme: stack.theme; text: "上移"
                            enabled: card.index > 0
                            onTriggered: stack.controller.moveLayerEffect(stack.clip.id, card.modelData, -1)
                        }
                        StyledMenuItem {
                            theme: stack.theme; text: "下移"
                            enabled: card.index < stack.effects.length - 1
                            onTriggered: stack.controller.moveLayerEffect(stack.clip.id, card.modelData, 1)
                        }
                        StyledMenuItem { theme: stack.theme; text: "复制效果"; onTriggered: stack.controller.copyLayerEffects(stack.clip.id, card.modelData) }
                        StyledMenuItem {
                            theme: stack.theme; text: "创建副本"; enabled: stack.effects.length < stack.controller.maxLayerEffects
                            onTriggered: stack.controller.duplicateLayerEffect(stack.clip.id, card.modelData)
                        }
                        StyledMenuItem { theme: stack.theme; text: "删除效果"; onTriggered: stack.controller.removeLayerEffect(stack.clip.id, card.modelData) }
                    }
                }
            }
            Repeater {
                model: card.fields
                delegate: Loader {
                    id: field
                    required property var modelData
                    Layout.fillWidth: true
                    sourceComponent: modelData.color ? colorField : numericField
                    Component {
                        id: numericField
                        PropertyField {
                            theme: stack.theme; controller: stack.controller
                            label: field.modelData.label; fieldObjectName: field.modelData.property
                            targetId: stack.clip?.id ?? ""; numberWidth: 76
                            minimum: field.modelData.minimum; maximum: field.modelData.maximum
                            value: stack.value(field.modelData.property)
                            onEdited: number => stack.controller.editAnimatedProperty(targetId, field.modelData.property, number, 0)
                            EffectKey { fieldData: field.modelData }
                        }
                    }
                    Component {
                        id: colorField
                        RowLayout {
                            Text { text: field.modelData.label; color: stack.theme.muted; Layout.fillWidth: true }
                            Button {
                                implicitWidth: 76; implicitHeight: 32
                                Accessible.name: "发光颜色"
                                background: Rectangle { radius: 4; color: stack.color(field.modelData.property); border.color: stack.theme.stroke }
                                onClicked: {
                                    colors.targetId = stack.clip.id
                                    colors.propertyName = field.modelData.property
                                    colors.openColor(stack.color(field.modelData.property), "发光颜色")
                                }
                            }
                            EffectKey { fieldData: field.modelData }
                        }
                    }
                }
            }
        }
    }
    component EffectKey: KeyframeButton {
        required property var fieldData
        objectName: "effectKey-" + fieldData.property
        theme: stack.theme; controller: stack.controller; clip: stack.clip
        trackName: fieldData.property; trackLabel: fieldData.label
        Layout.preferredWidth: 40; Layout.minimumHeight: 36
    }
    ColorPickerDialog {
        id: colors
        theme: stack.theme; parent: Overlay.overlay; anchors.centerIn: parent
        property string targetId: ""
        property string propertyName: ""
        onColorChosen: color => stack.controller.setLayerEffectColor(targetId, propertyName, color)
    }
}
