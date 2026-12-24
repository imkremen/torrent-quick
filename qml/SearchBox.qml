import QtQuick

LookField {
    leftPadding: 32
    // With nothing to clear it closes the window it is in.
    Keys.onEscapePressed: event => { event.accepted = text.length > 0; clear() }
    Keys.onReturnPressed: {} // what is looked for is shown already
    Keys.onEnterPressed: {}

    Glyph { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "edit-find"; color: Look.dim }
}
