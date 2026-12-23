import QtQuick

LookField {
    leftPadding: 32
    Keys.onEscapePressed: clear()

    Glyph { x: 9; anchors.verticalCenter: parent.verticalCenter; name: "edit-find"; color: Look.dim }
}
