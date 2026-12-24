import QtQuick
import QtQuick.Controls.Basic

/** What the engine has written down, and which addresses were kept out. */
LookDialog {
    id: root

    required property Engine engine
    property string kind: "messages"
    property var lines: []
    property var shownLevels: [0, 1, 2, 3]
    readonly property var levels: [qsTr("Usual"), qsTr("Notes"), qsTr("Warnings"), qsTr("Errors")]

    function read() { lines = visible ? engine.journal(kind) : [] }

    title: qsTr("Log")
    accept: qsTr("Close")
    refuse: ""
    width: Math.min(980, (Overlay.overlay?.width ?? 980) - 30)
    onAboutToShow: Qt.callLater(read)
    onKindChanged: read()
    Connections { target: root.engine; enabled: root.visible; function onJournalChanged() { root.read() } }

    Row {
        width: parent.width
        spacing: 8
        LookChoice { objectName: "journalKind"; width: 190; choices: [{ value: "messages", text: qsTr("Messages") }, { value: "peers", text: qsTr("Peers kept out") }]; value: root.kind; Accessible.name: qsTr("What to show"); onChosen: value => root.kind = value }
        SearchBox { id: words; objectName: "journalSearch"; width: Math.min(220, parent.width - 206 - copy.width - (which.visible ? which.width + 8 : 0)); placeholderText: qsTr("Search") }
        LookButton {
            id: which
            visible: root.kind === "messages"
            text: qsTr("Kinds…")
            onClicked: menu.popup(which, 0, height)
            LookMenu {
                id: menu
                Repeater {
                    model: root.levels
                    LookMenuItem {
                        required property int index
                        required property string modelData
                        text: modelData
                        ticks: true
                        tick: root.shownLevels.includes(index) ? 2 : 0
                        onTriggered: root.shownLevels = tick ? root.shownLevels.filter(one => one !== index) : root.shownLevels.concat([index])
                    }
                }
            }
        }
        LookButton { id: copy; text: qsTr("Copy"); onClicked: root.engine.copyText((table.chosen.length > 0 ? table.chosenLines : table.ordered).map(one => one.cells.join("\t")).join("\n")) }
    }
    Rectangle {
        width: parent.width
        height: Math.min(440, (root.Overlay.overlay?.height ?? 720) - 232)
        color: Look.list
        radius: Look.radius
        border.color: Look.line
        InfoTable {
            id: table
            objectName: "journalLines"
            anchors { fill: parent; margins: 1 }
            columns: root.kind === "messages" ? [{ title: qsTr("Time"), width: 150 }, { title: qsTr("Kind"), width: 120 }, { title: qsTr("Message"), width: Math.max(500, width - 290) }]
                : [{ title: qsTr("Time"), width: 150 }, { title: qsTr("Address"), width: 260 }, { title: qsTr("Why"), width: Math.max(300, width - 430) }]
            by: 0
            descending: true
            lines: {
                const text = words.text.toLowerCase()
                return root.lines.filter(one => (root.kind !== "messages" || root.shownLevels.includes(one.level)) && (!text || one.cells.join(" ").toLowerCase().includes(text)))
            }
            empty: qsTr("Nothing here")
        }
    }
}
