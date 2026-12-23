import QtQuick
import QtQuick.Controls.Basic

MenuItem {
    id: item

    implicitHeight: visible ? Look.row : 0
    implicitWidth: 200
    leftPadding: checkable ? 30 : 12
    font.pixelSize: Look.textSize

    contentItem: Text {
        text: item.text
        font: item.font
        color: item.highlighted && Look.fullSelection ? Look.accentInk : Look.text
        opacity: item.enabled ? 1 : 0.38
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Glyph {
        x: 8
        anchors.verticalCenter: parent.verticalCenter
        visible: item.checked
        name: "checked-completed"
        color: item.highlighted && Look.fullSelection ? Look.accentInk : Look.text
    }
    arrow: null
    background: Rectangle {
        radius: Look.radius
        color: !item.highlighted ? "transparent" : Look.fullSelection ? Look.accent : Look.hover
    }
}
