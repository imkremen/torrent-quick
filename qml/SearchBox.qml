import QtQuick

LookField {
    leftPadding: Look.mirrored ? 10 : 32
    rightPadding: Look.mirrored ? 32 : 10
    // With nothing to clear it closes the window it is in.
    Keys.onEscapePressed: event => { event.accepted = text.length > 0; clear() }
    Keys.onReturnPressed: {} // what is looked for is shown already
    Keys.onEnterPressed: {}

    Glyph { anchors { left: parent.left; leftMargin: 9; verticalCenter: parent.verticalCenter } name: "edit-find"; color: Look.dim }
}
