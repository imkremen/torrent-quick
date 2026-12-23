import QtQuick
import QtQuick.Controls.Basic

/** One of several, chosen from a menu. */
AbstractButton {
    id: choice

    /** Maps of "value" and "text". */
    required property var choices
    property var value
    readonly property int at: choices.findIndex(one => one.value === value)

    signal chosen(value: var)

    function pick(next: var) {
        value = next
        chosen(next)
    }

    implicitWidth: 200
    implicitHeight: Look.control
    focusPolicy: Qt.StrongFocus
    opacity: enabled ? 1 : 0.45
    text: choices[at]?.text ?? ""
    Accessible.role: Accessible.ComboBox
    onClicked: menu.popup(choice, 0, height)
    Keys.onUpPressed: if (at > 0) pick(choices[at - 1].value)
    Keys.onDownPressed: if (at < choices.length - 1) pick(choices[at + 1].value)

    background: Rectangle {
        radius: Look.buttonRadius
        color: choice.down ? Look.pressed : Look.field
        border { width: choice.visualFocus ? 2 : 1; color: choice.visualFocus ? Look.accent : Look.outline }
    }
    contentItem: Text {
        leftPadding: 10
        rightPadding: 26
        text: choice.text
        textFormat: Text.PlainText
        color: Look.text
        font.pixelSize: Look.textSize
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    Glyph { anchors { right: parent.right; rightMargin: 9; verticalCenter: parent.verticalCenter } size: 11; name: "chevron"; color: Look.dim }

    LookMenu {
        id: menu
        width: Math.max(choice.width, 210)
        Repeater {
            model: choice.choices
            LookMenuItem {
                required property var modelData
                text: modelData.text
                ticks: true
                tick: choice.value === modelData.value ? 2 : 0
                onTriggered: choice.pick(modelData.value)
            }
        }
    }
}
