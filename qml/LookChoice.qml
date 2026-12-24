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
    onClicked: { menu.popupUnder(choice); menu.currentIndex = at }
    Keys.onPressed: event => {
        const to = ({ [Qt.Key_Up]: at - 1, [Qt.Key_Down]: at + 1, [Qt.Key_Home]: 0, [Qt.Key_End]: choices.length - 1 })[event.key]
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || (event.modifiers & Qt.AltModifier && event.key === Qt.Key_Down))
            click()
        else if (to === undefined)
            return
        else if (to !== at && to >= 0 && to < choices.length)
            pick(choices[to].value)
        event.accepted = true
    }

    background: Rectangle {
        radius: Look.buttonRadius
        color: choice.down ? Look.pressed : Look.field
        readonly property bool marked: choice.visualFocus || (choice.activeFocus && Look.keys)
        border { width: marked ? 2 : 1; color: marked ? Look.accent : Look.outline }
    }
    contentItem: Text {
        leftPadding: Look.mirrored ? 26 : 10
        rightPadding: Look.mirrored ? 10 : 26
        horizontalAlignment: Text.AlignLeft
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
