import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: button

    /** The one that does what the dialog is for. */
    property bool main: false

    implicitWidth: Math.max(100, label.implicitWidth + 28)
    implicitHeight: Look.control
    opacity: enabled ? 1 : 0.45
    focusPolicy: Qt.StrongFocus
    Keys.onReturnPressed: click()
    Keys.onEnterPressed: click()

    background: Rectangle {
        radius: Look.buttonRadius
        color: button.main ? Look.accent : Look.field
        border.color: button.main ? "transparent" : Look.outline

        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: button.down ? Look.pressed : button.hovered ? Look.hover : "transparent"
            border { width: button.visualFocus || (button.activeFocus && Look.keys) ? 2 : 0; color: Look.text }
        }
    }
    contentItem: Text {
        textFormat: Text.PlainText
        id: label
        text: button.text
        color: button.main ? Look.accentInk : Look.text
        font.pixelSize: Look.textSize
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }
}
