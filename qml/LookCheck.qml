import QtQuick
import QtQuick.Controls.Basic

CheckBox {
    id: check

    padding: 0
    spacing: 10
    font.pixelSize: Look.textSize
    indicator: Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: 18
        height: 18
        radius: 4
        color: check.checked ? Look.accent : Look.field
        border { width: check.visualFocus ? 2 : check.checked ? 0 : 1; color: check.visualFocus ? Look.text : Look.outline }
        Glyph { anchors.centerIn: parent; visible: check.checked; size: 14; name: "checked-completed"; color: Look.accentInk }
    }
    contentItem: Text {
        leftPadding: 28
        text: check.text
        color: Look.text
        font: check.font
        verticalAlignment: Text.AlignVCenter
    }
}
