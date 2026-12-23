import QtQuick

/** What this program is and what it stands on. */
LookDialog {
    id: root

    required property Engine engine

    title: qsTr("Torrents %1").arg(Application.version)
    accept: qsTr("Close")
    refuse: ""
    width: 460
    Text {
        width: parent.width
        wrapMode: Text.Wrap
        textFormat: Text.StyledText
        linkColor: Look.accent
        color: Look.text
        font.pixelSize: Look.textSize
        text: qsTr("A window in Qt Quick over the unchanged engine of <a href=\"https://www.qbittorrent.org/\">qBittorrent</a>, which is the work of its many authors. This program is not made by them.")
        onLinkActivated: link => Qt.openUrlExternally(link)
    }
    Text { width: parent.width; wrapMode: Text.Wrap; color: Look.dim; font.pixelSize: Look.textSize - 1; text: root.opened ? root.engine.madeOf() : "" }
    Text { width: parent.width; wrapMode: Text.Wrap; color: Look.dim; font.pixelSize: Look.textSize - 1; text: qsTr("Free software under the GNU General Public License, version 3 or later. There is no warranty.") }
}
