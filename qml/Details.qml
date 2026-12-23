import QtQuick
import QtQuick.Controls.Basic

/** What is known about the chosen torrent. */
Item {
    id: details

    required property Engine engine
    property var torrent: ({})
    property bool showFiles: false
    property var heights: ({ about: 170, files: 300 })

    function refresh() {
        torrent = engine.details(engine.selection.currentRow)
    }

    component Tab: AbstractButton {
        id: tab

        implicitWidth: name.implicitWidth + 20
        implicitHeight: 26
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.PageTab
        background: Rectangle {
            radius: Look.buttonRadius
            color: tab.checked ? Look.marked : tab.hovered ? Look.hover : "transparent"
            border { width: tab.visualFocus ? 2 : 0; color: Look.accent }
        }
        contentItem: Text {
            id: name
            text: tab.text
            color: tab.checked ? Look.text : Look.dim
            font.pixelSize: Look.textSize - 1
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Files are looked up only while somebody sees them.
    Binding { target: details.engine; property: "followFiles"; value: details.visible && details.showFiles }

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
        anchors { left: parent.left; right: tabs.left; top: parent.top; margins: 16; topMargin: 12 }
        text: details.engine.selection.count > 1 ? qsTr("%1 torrents selected; the last one:  %2").arg(details.engine.selection.count).arg(details.torrent.name ?? "") : details.torrent.name ?? ""
        textFormat: Text.PlainText
        color: Look.text
        font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
        elide: Text.ElideRight
    }
    Rectangle {
        id: track
        anchors { left: title.left; right: parent.right; rightMargin: 16; top: title.bottom; topMargin: 10 }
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
    Row {
        id: tabs
        anchors { right: parent.right; rightMargin: 16; top: parent.top; topMargin: 8 }
        spacing: 2
        Tab { text: qsTr("About"); checked: !details.showFiles; onClicked: details.showFiles = false }
        Tab { objectName: "filesTab"; text: qsTr("Files"); checked: details.showFiles; onClicked: details.showFiles = true }
    }
    Files {
        anchors { left: parent.left; right: parent.right; top: track.bottom; topMargin: 8; bottom: parent.bottom; bottomMargin: 4 }
        visible: details.showFiles
        engine: details.engine
    }
    Grid {
        visible: !details.showFiles
        anchors { left: title.left; right: track.right; top: track.bottom; topMargin: 12 }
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
