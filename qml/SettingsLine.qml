import QtQuick

/** A name, a field for a number, and what the number means. */
Item {
    id: line

    property string name
    property string hint
    property alias text: field.text
    property alias field: field

    width: parent?.width ?? 0
    /** There is no room beside the field for what the number means. */
    readonly property bool narrow: !!hint && width - 178 - field.width - 10 < 170
    implicitHeight: Math.max(Look.control, title.implicitHeight) + (narrow ? note.height + 4 : 0)

    Text {
        id: title
        anchors.left: parent.left
        textFormat: Text.PlainText
        height: Math.max(Look.control, implicitHeight)
        verticalAlignment: Text.AlignVCenter
        width: 170
        text: line.name
        color: Look.text
        font.pixelSize: Look.textSize
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }
    LookField {
        id: field
        anchors { left: parent.left; leftMargin: 178 }
        y: (title.height - height) / 2
        width: 92
        horizontalAlignment: Text.AlignRight
        spoken: line.name
        onActiveFocusChanged: if (activeFocus) selectAll()
    }
    Text {
        textFormat: Text.PlainText
        id: note
        readonly property real before: line.narrow ? 178 : 188 + field.width
        anchors { left: parent.left; leftMargin: before }
        y: line.narrow ? title.height + 4 : (title.height - height) / 2
        width: line.width - before
        text: Look.lineOf(line.hint)
        color: Look.dim
        font.pixelSize: Look.textSize - 1
        wrapMode: Text.Wrap
    }
}
