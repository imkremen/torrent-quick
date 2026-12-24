import QtQuick

/** A name and a choice beside it. */
Item {
    id: line

    property string name
    property alias choices: choice.choices
    property alias value: choice.value
    property alias choice: choice
    property int nameWidth: 170

    signal chosen(value: var)

    width: parent?.width ?? 0
    implicitHeight: Look.control
    opacity: enabled ? 1 : 0.45

    Text {
        textFormat: Text.PlainText
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        width: line.nameWidth
        text: line.name
        color: Look.text
        font.pixelSize: Look.textSize
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }
    LookChoice {
        id: choice
        anchors { left: parent.left; leftMargin: line.nameWidth + 8; right: parent.right }
        opacity: 1
        Accessible.name: line.name
        onChosen: value => line.chosen(value)
    }
}
