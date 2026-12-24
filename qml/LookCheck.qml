import QtQuick
import QtQuick.Controls.Basic

CheckBox {
    id: check

    // Never wider than what it stands in; a longer text goes on below.
    width: parent?.width > 0 && !(parent instanceof Row) ? Math.min(implicitWidth, parent.width - x) : implicitWidth
    padding: 0
    spacing: 10
    font.pixelSize: Look.textSize
    indicator: Tick {
        anchors.verticalCenter: parent.verticalCenter
        value: check.checked ? 2 : 0
        focused: check.visualFocus || (check.activeFocus && Look.keys)
    }
    contentItem: Text {
        textFormat: Text.PlainText
        leftPadding: 28
        text: check.text
        color: Look.text
        font: check.font
        wrapMode: Text.Wrap
        verticalAlignment: Text.AlignVCenter
    }
}
