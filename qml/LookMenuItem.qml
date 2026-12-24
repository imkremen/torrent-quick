import QtQuick
import QtQuick.Controls.Basic

MenuItem {
    id: item

    readonly property color ink: highlighted && Look.fullSelection ? Look.accentInk : Look.text
    /** For entries that stand for several things at once: 0 none has it, 1 some, 2 all. */
    property int tick: checked ? 2 : 0
    /** Leaves room for the sign also when there is none. */
    property bool ticks: checkable

    implicitHeight: visible ? Look.row : 0
    activeFocusOnTab: visible || activeFocus // else the arrows stop at entries that are not there
    implicitWidth: Math.ceil(implicitContentWidth) + leftPadding + rightPadding
    leftPadding: ticks ? 30 : 12
    rightPadding: 12
    font.pixelSize: Look.textSize
    Accessible.checkable: ticks
    Accessible.checked: tick === 2

    contentItem: Text {
        text: item.text
        textFormat: Text.PlainText
        font: item.font
        color: item.ink
        opacity: item.enabled ? 1 : 0.38
        rightPadding: item.subMenu ? 20 : 0
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: Glyph {
        x: 8
        anchors.verticalCenter: parent.verticalCenter
        visible: item.tick > 0
        name: item.tick === 1 ? "partly" : "checked-completed"
        color: item.ink
    }
    arrow: Glyph {
        x: item.width - width - 10
        anchors.verticalCenter: parent.verticalCenter
        visible: item.subMenu !== null
        size: 12
        name: "chevron-right"
        color: item.ink
        opacity: item.enabled ? 1 : 0.38
    }
    background: Rectangle {
        radius: Look.radius
        color: !item.highlighted ? "transparent" : Look.fullSelection ? Look.accent : Look.hover
    }
}
