import QtQuick
import QtQuick.Controls.Basic

/** The list at the side: which torrents to show, and how many there are of each kind. */
ListView {
    id: filters

    required property Engine engine
    readonly property var names: [qsTr("All"), qsTr("Downloading"), qsTr("Seeding"), qsTr("Completed"), qsTr("Running"), qsTr("Stopped"), qsTr("Active"), qsTr("Checking"), qsTr("Errored")]
    readonly property var glyphs: ["filter-all", "downloading", "upload", "checked-completed", "torrent-start", "torrent-stop", "filter-active", "force-recheck", "error"]

    model: names.length
    interactive: contentHeight > height
    boundsBehavior: Flickable.StopAtBounds
    spacing: 2
    currentIndex: engine.torrents.filter
    activeFocusOnTab: true
    keyNavigationEnabled: false
    Keys.onUpPressed: engine.torrents.filter = Math.max(0, currentIndex - 1)
    Keys.onDownPressed: engine.torrents.filter = Math.min(count - 1, currentIndex + 1)

    delegate: AbstractButton {
        id: item

        required property int index
        readonly property bool chosen: ListView.isCurrentItem

        width: ListView.view.width
        height: Look.row + 2
        focusPolicy: Qt.NoFocus
        Accessible.name: filters.names[index]
        onClicked: filters.engine.torrents.filter = index

        background: Rectangle {
            radius: Look.radius
            color: item.chosen ? Look.marked : item.down ? Look.pressed : item.hovered ? Look.hover : "transparent"
            border.width: item.chosen && filters.activeFocus && !Look.mac ? 1 : 0
            border.color: Look.accent

            Rectangle {
                visible: item.chosen && Look.name === "fluent"
                width: 3
                height: 16
                radius: 1.5
                anchors.verticalCenter: parent.verticalCenter
                color: Look.accent
            }
        }
        contentItem: Item {
            Glyph {
                id: glyph
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                name: filters.glyphs[item.index]
                color: Look.mac ? (Look.dark ? Qt.lighter(Look.accent, 1.6) : Look.accent) : Look.text
            }
            Text {
                anchors { left: glyph.right; leftMargin: 10; right: count.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: filters.names[item.index]
                color: Look.text
                font.pixelSize: Look.textSize
                elide: Text.ElideRight
            }
            Text {
                id: count
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                text: filters.engine.counts[item.index]
                color: Look.dim
                font.pixelSize: Look.textSize - 1
            }
        }
    }
}
