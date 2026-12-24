import QtQuick
import QtQuick.Dialogs

/** Brings the torrents of an installed qBittorrent here. */
LookDialog {
    id: root

    required property Engine engine
    property string from
    property var there: ({})
    readonly property bool any: there.folder !== undefined

    signal again

    function look() { there = engine.otherProgram(from) }

    title: qsTr("Take over from qBittorrent")
    accept: qsTr("Take over and start again")
    ready: any && (torrents.checked || categories.checked || feeds.checked || rules.checked || settings.checked)
    width: 480
    onAboutToShow: { from = ""; look() }
    check: () => engine.takeOver({ from: from, torrents: torrents.checked, start: start.checked, categories: categories.checked, feeds: feeds.checked, rules: rules.checked, settings: settings.checked })
    onAccepted: again()

    Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
        color: root.any ? Look.dim : Look.text
        font.pixelSize: Look.textSize - 1
        text: root.any ? qsTr("Found in %1").arg(root.there.folder) : qsTr("No qBittorrent was found in the usual place.")
    }
    LookCheck { id: torrents; objectName: "takeTorrents"; enabled: !!root.there.torrents; checked: enabled; text: (root.there.torrents ?? 0) >= 0 ? qsTr("Torrents: %1").arg(root.there.torrents ?? 0) : qsTr("Torrents") }
    LookCheck { id: start; objectName: "takeStart"; x: Look.mirrored ? 0 : 26; width: parent.width - 26; enabled: torrents.checked; text: qsTr("Start those that ran there; else all of them wait") }
    LookCheck { id: categories; enabled: !!root.there.categories; checked: enabled; text: qsTr("Categories: %1").arg(root.there.categories ?? 0) }
    LookCheck { id: feeds; enabled: !!root.there.feeds; checked: enabled; text: qsTr("Feeds: %1").arg(root.there.feeds ?? 0) }
    LookCheck { id: rules; enabled: !!root.there.rules; checked: enabled; text: qsTr("Rules for downloading: %1").arg(root.there.rules ?? 0) }
    LookCheck { id: settings; enabled: !!root.there.settings; text: qsTr("Settings, except those of its window and of the web interface") }
    Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.Wrap
        color: Look.text
        font.pixelSize: Look.textSize - 1
        text: qsTr("Quit qBittorrent first, and do not let both programs work on the same torrents afterwards: they would write into the same files. Nothing is changed in qBittorrent itself.")
    }
    LookButton { text: qsTr("Another folder…"); onClicked: folder.open() }
    FolderDialog { id: folder; onAccepted: { root.from = Paths.local(selectedFolder); root.look() } }
}
