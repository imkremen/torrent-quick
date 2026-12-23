import QtQuick

/** A name and a field beside it. */
Item {
    id: line

    property string name
    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property alias field: field
    property string hint

    signal edited

    width: parent?.width ?? 0
    implicitHeight: Look.control + (note.visible ? note.height + 4 : 0)
    opacity: enabled ? 1 : 0.45

    Text { height: Look.control; width: 170; verticalAlignment: Text.AlignVCenter; text: line.name; color: Look.text; font.pixelSize: Look.textSize; elide: Text.ElideRight }
    LookField {
        id: field
        anchors { left: parent.left; leftMargin: 178; right: parent.right }
        Accessible.name: line.name
        onTextEdited: line.edited()
    }
    Text { id: note; visible: !!line.hint; anchors { left: field.left; right: parent.right; top: field.bottom; topMargin: 4 } text: line.hint; color: Look.dim; font.pixelSize: Look.textSize - 1; wrapMode: Text.Wrap }
}
