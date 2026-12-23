import QtQuick

/** A name, a field for a number, and what the number means. */
Item {
    id: line

    property string name
    property string hint
    property alias text: field.text
    property alias field: field

    width: parent?.width ?? 0
    implicitHeight: Look.control

    Text {
        anchors.verticalCenter: parent.verticalCenter
        width: 170
        text: line.name
        color: Look.text
        font.pixelSize: Look.textSize
        elide: Text.ElideRight
    }
    LookField {
        id: field
        x: 178
        width: 92
        horizontalAlignment: Text.AlignRight
        Accessible.name: line.name
        onActiveFocusChanged: if (activeFocus) selectAll()
    }
    Text {
        anchors { left: field.right; leftMargin: 10; right: parent.right; verticalCenter: parent.verticalCenter }
        text: line.hint
        color: Look.dim
        font.pixelSize: Look.textSize - 1
        elide: Text.ElideRight
    }
}
