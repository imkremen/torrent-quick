import QtQuick

/** The box of a check mark: empty, partly or wholly ticked. */
Rectangle {
    id: tick

    property int value: 0 // 0 none, 1 some, 2 all
    property bool focused: false

    implicitWidth: 18
    implicitHeight: 18
    radius: 4
    color: value ? Look.accent : Look.field
    border { width: focused ? 2 : value ? 0 : 1; color: focused ? Look.text : Look.outline }

    Glyph { anchors.centerIn: parent; visible: tick.value === 2; size: 14; name: "checked-completed"; color: Look.accentInk }
    Rectangle { anchors.centerIn: parent; visible: tick.value === 1; width: 8; height: 2; radius: 1; color: Look.accentInk }
}
