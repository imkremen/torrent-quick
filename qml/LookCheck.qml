import QtQuick
import QtQuick.Controls.Basic

CheckBox {
    id: check

    padding: 0
    spacing: 10
    font.pixelSize: Look.textSize
    indicator: Tick {
        anchors.verticalCenter: parent.verticalCenter
        value: check.checked ? 2 : 0
        focused: check.visualFocus
    }
    contentItem: Text {
        leftPadding: 28
        text: check.text
        color: Look.text
        font: check.font
        verticalAlignment: Text.AlignVCenter
    }
}
