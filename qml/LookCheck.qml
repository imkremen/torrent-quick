import QtQuick
import QtQuick.Controls.Basic

CheckBox {
    id: check

    // Never wider than what it stands in; a longer text goes on below.
    width: parent?.width > 0 && !(parent instanceof Row) ? Math.min(implicitWidth, parent.width) : implicitWidth
    x: Look.mirrored && parent instanceof Column ? parent.width - width : 0 // a column leaves its things at the left
    padding: 0
    spacing: 10
    font.pixelSize: Look.textSize
    indicator: Tick {
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        value: check.checked ? 2 : 0
        focused: check.visualFocus || (check.activeFocus && Look.keys)
    }
    contentItem: Text {
        textFormat: Text.PlainText
        leftPadding: Look.mirrored ? 0 : 28
        rightPadding: Look.mirrored ? 28 : 0
        text: check.text
        color: Look.text
        font: check.font
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
    }
}
