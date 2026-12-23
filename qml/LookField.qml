import QtQuick
import QtQuick.Controls.Basic

/** A line to type into, as the system draws it. */
TextField {
    id: field

    implicitWidth: 240
    implicitHeight: Look.control
    leftPadding: 10
    rightPadding: 10
    verticalAlignment: TextInput.AlignVCenter
    color: Look.text
    placeholderTextColor: Look.dim
    selectionColor: Look.accent
    selectedTextColor: Look.accentInk
    font.pixelSize: Look.textSize
    selectByMouse: true

    background: Rectangle {
        radius: Look.buttonRadius
        color: Look.field
        border.width: field.activeFocus && Look.name !== "fluent" ? 2 : 1
        border.color: field.activeFocus && Look.name !== "fluent" ? Look.accent : Look.line

        // Windows marks a field with a line at its foot.
        Rectangle {
            visible: Look.name === "fluent"
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 2; rightMargin: 2 }
            height: field.activeFocus ? 2 : 1
            color: field.activeFocus ? Look.accent : Look.outline
        }
    }
}
