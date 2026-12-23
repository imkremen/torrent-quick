import QtQuick
import QtQuick.Controls.Basic

AbstractButton {
    id: button

    required property string glyph

    implicitWidth: Look.control + 4
    implicitHeight: Look.control
    opacity: enabled ? 1 : 0.38
    focusPolicy: Qt.TabFocus
    Accessible.name: text

    background: Rectangle {
        radius: Look.buttonRadius
        color: button.down ? Look.pressed : button.hovered ? Look.hover : "transparent"
        border.width: button.visualFocus ? 2 : 0
        border.color: Look.accent
    }
    contentItem: Item {
        Glyph { anchors.centerIn: parent; name: button.glyph; size: 20 }
    }

    ToolTip.visible: hovered
    ToolTip.delay: 700
    ToolTip.text: text
}
