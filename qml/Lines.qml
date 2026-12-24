import QtQuick
import QtQuick.Controls.Basic

/** The trackers, peers or web seeds of a torrent. */
Item {
    id: root

    required property Engine engine
    /** trackers, peers or webSeeds */
    required property string kind
    readonly property var all: ({
        trackers: [
            { title: qsTr("Address"), width: 340 }, { title: qsTr("Tier"), width: 56, numeric: true }, { title: qsTr("Status"), width: 170 },
            { title: qsTr("Peers"), width: 70, numeric: true }, { title: qsTr("Seeds"), width: 70, numeric: true }, { title: qsTr("Leeches"), width: 80, numeric: true },
            { title: qsTr("Times downloaded"), width: 130, numeric: true }, { title: qsTr("Message"), width: 240 },
            { title: qsTr("Next announce"), width: 120, numeric: true }, { title: qsTr("Earliest announce"), width: 130, numeric: true }
        ],
        peers: [
            { title: qsTr("Address"), width: 170 }, { title: qsTr("Port"), width: 64, numeric: true }, { title: qsTr("Connection"), width: 90 }, { title: qsTr("Flags"), width: 90 },
            { title: qsTr("Client"), width: 190 }, { title: qsTr("Done"), width: 70, numeric: true }, { title: qsTr("Down"), width: 100, numeric: true }, { title: qsTr("Up"), width: 100, numeric: true },
            { title: qsTr("Downloaded"), width: 100, numeric: true }, { title: qsTr("Uploaded"), width: 100, numeric: true }, { title: qsTr("Useful to us"), width: 96, numeric: true }, { title: qsTr("Files"), width: 260 }
        ],
        webSeeds: [{ title: qsTr("Address"), width: 700 }]
    })
    // Fixed lines (DHT and the like) can be looked at only.
    readonly property var ids: table.chosenLines.filter(one => !one.fixed).map(one => one.id)

    function add() { adding.open() }

    // Each kind has columns of its own, and so an order of its own.
    property var orders: ({})
    property string kindBefore: kind
    onKindChanged: {
        orders[kindBefore] = [table.by, table.descending]
        kindBefore = kind
        const [by, descending] = orders[kind] ?? [0, false]
        table.by = by
        table.descending = descending
        table.chosen = []
        table.toStart()
    }

    InfoTable {
        id: table
        objectName: "lines"
        anchors { fill: parent; rightMargin: 40 }
        columns: root.all[root.kind]
        by: 0
        lines: root.engine.list.lines
        empty: ({ trackers: qsTr("No trackers"), peers: qsTr("Nobody is connected"), webSeeds: qsTr("No web seeds") })[root.kind]
        onMenuWanted: actions.openAt(table.markOfCurrent)
        Keys.onDeletePressed: if (root.ids.length > 0) sure.open()
    }
    Column {
        anchors { right: parent.right; rightMargin: 8; top: parent.top }
        ToolAction { objectName: "addLine"; scale: 0.85; glyph: "list-add"; text: ({ trackers: qsTr("Add trackers"), peers: qsTr("Add peers"), webSeeds: qsTr("Add web seeds") })[root.kind]; onClicked: adding.open() }
        ToolAction { objectName: "removeLine"; scale: 0.85; glyph: "list-remove"; enabled: root.ids.length > 0; text: root.kind === "peers" ? qsTr("Ban for good") : qsTr("Remove"); onClicked: sure.open() }
    }

    LookMenu {
        id: actions
        objectName: "linesMenu"
        LookMenuItem { text: ({ trackers: qsTr("Add trackers…"), peers: qsTr("Add peers…"), webSeeds: qsTr("Add web seeds…") })[root.kind]; onTriggered: adding.open() }
        LookMenuItem {
            visible: root.kind === "trackers"
            text: qsTr("Edit all trackers…")
            onTriggered: editing.open()
        }
        LookMenuItem { visible: root.kind === "trackers"; enabled: root.ids.length > 0; text: qsTr("Announce now"); onTriggered: root.engine.list.askTrackers(root.ids) }
        LookMenuItem { enabled: root.ids.length > 0; text: qsTr("Copy the address"); onTriggered: root.engine.copyText(root.ids.join("\n")) }
        LookSeparator {}
        LookMenuItem { enabled: root.ids.length > 0; text: root.kind === "peers" ? qsTr("Ban for good…") : qsTr("Remove…"); onTriggered: sure.open() }
    }

    LookDialog {
        id: adding
        objectName: "addLines"
        title: ({ trackers: qsTr("Add trackers to %1 torrent(s)"), peers: qsTr("Add peers to %1 torrent(s)"), webSeeds: qsTr("Add web seeds to %1 torrent(s)") })[root.kind].arg(root.engine.list.selection.count)
        accept: qsTr("Add")
        ready: fresh.text.trim().length > 0
        check: () => root.engine.list.addLines(root.kind, fresh.text)
        onOpened: fresh.start()
        onAccepted: fresh.text = ""
        LookArea {
            id: fresh
            objectName: "newLines"
            width: parent.width
            placeholderText: root.kind === "trackers" ? qsTr("Addresses, one on a line. An empty line begins the next tier.") : root.kind === "peers" ? qsTr("Address:port, one on a line, as 192.0.2.7:6881 or [2001:db8::1]:6881") : qsTr("Addresses, one on a line")
        }
    }
    LookDialog {
        id: editing
        objectName: "editTrackers"
        title: qsTr("Trackers")
        width: 560
        accept: qsTr("Save")
        check: () => root.engine.list.setTrackersText(whole.text)
        onAboutToShow: whole.text = root.engine.list.trackersText()
        onOpened: whole.area.forceActiveFocus()
        LookArea { id: whole; width: parent.width; height: 220; placeholderText: qsTr("One on a line. An empty line begins the next tier.") }
    }
    LookDialog {
        id: sure
        objectName: "removeLines"
        property var ids: []
        title: root.kind === "peers" ? qsTr("Ban %1 address(es) from all torrents?").arg(ids.length) : qsTr("Remove %1 line(s)?").arg(ids.length)
        accept: root.kind === "peers" ? qsTr("Ban") : qsTr("Remove")
        // The list goes on changing under the question.
        onAboutToShow: ids = root.ids
        onAccepted: {
            root.engine.list.removeLines(root.kind, ids)
            table.chosen = []
        }
    }
}
