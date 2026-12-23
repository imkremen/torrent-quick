import QtQuick
import QtQuick.Controls.Basic

/** Pieces and everything known about a torrent. */
Flickable {
    id: root

    required property Engine engine
    required property var torrent

    contentWidth: width
    contentHeight: inside.height + 12
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: Bar {}

    component Pieces: Row {
        id: row
        property alias title: name.text
        property alias values: bar.values
        spacing: 8
        height: visible ? 14 : 0
        Text { id: name; width: 96; anchors.verticalCenter: parent.verticalCenter; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
        PieceBar { id: bar; width: row.width - name.width - 8; height: 14; color: Look.accent; loading: Look.states[4]; ground: Look.tint(Look.text, 0.1); Accessible.name: name.text; Accessible.role: Accessible.Graphic }
    }

    Column {
        id: inside
        width: root.width - 14
        spacing: 8

        Pieces { objectName: "pieces"; width: parent.width; title: qsTr("Downloaded"); values: root.engine.pieces; visible: values.length > 0 }
        Pieces { width: parent.width; title: qsTr("Others have"); values: root.engine.spread; visible: values.length > 0 }
        Grid {
            width: parent.width
            columns: Math.max(1, Math.floor(width / 270))
            rowSpacing: 7

            Repeater {
                model: root.torrent.fields ?? []

                Row {
                    required property var modelData
                    width: 270
                    spacing: 8
                    Text { width: 112; text: modelData[0]; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                    Text { width: 140; text: modelData[1]; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                }
            }
        }
        Repeater {
            model: root.torrent.wide ?? []

            Row {
                required property var modelData
                width: inside.width
                spacing: 8
                Text { width: 112; text: modelData[0]; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                TextEdit {
                    Accessible.name: modelData[0]
                    width: parent.width - 120
                    text: modelData[1]
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    color: Look.text
                    selectionColor: Look.accent
                    selectedTextColor: Look.accentInk
                    font.pixelSize: Look.textSize - 1
                    wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                }
            }
        }
    }
}
