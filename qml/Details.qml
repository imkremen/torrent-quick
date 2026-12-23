import QtQuick

/** What is known about the chosen torrent. */
Item {
    id: details

    required property Engine engine
    property var torrent: ({})

    function refresh() {
        torrent = engine.details(engine.selection.currentRow)
    }

    Component.onCompleted: refresh()
    Connections {
        target: details.engine
        function onUpdated() { details.refresh() }
    }
    Connections {
        target: details.engine.selection
        function onChanged() { details.refresh() }
    }

    Rectangle { anchors.fill: parent; color: Look.window }
    Rectangle { width: parent.width; height: 1; color: Look.line }

    Text {
        id: title
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16; topMargin: 12 }
        text: details.engine.selection.count > 1 ? qsTr("%1 torrents selected; the last one:  %2").arg(details.engine.selection.count).arg(details.torrent.name ?? "") : details.torrent.name ?? ""
        textFormat: Text.PlainText
        color: Look.text
        font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
        elide: Text.ElideRight
    }
    Rectangle {
        id: track
        anchors { left: title.left; right: title.right; top: title.bottom; topMargin: 10 }
        height: 4
        radius: 2
        color: Look.tint(Look.text, 0.14)

        Rectangle {
            width: parent.width * (details.torrent.progress ?? 0)
            height: 4
            radius: 2
            color: Look.accent
        }
    }
    Grid {
        anchors { left: title.left; right: title.right; top: track.bottom; topMargin: 12 }
        columns: Math.max(1, Math.floor(width / 250))
        rowSpacing: 8

        Repeater {
            model: details.torrent.fields ?? []

            Row {
                required property var modelData
                width: 250
                spacing: 8
                Text { width: 78; text: modelData[0]; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                Text { width: 156; text: modelData[1]; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
            }
        }
    }
}
