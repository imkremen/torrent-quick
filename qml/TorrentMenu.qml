import QtQuick
import QtQuick.Controls.Basic

/** What can be done with the selected torrents. */
LookMenu {
    id: root

    required property Engine engine
    readonly property bool one: engine.list.selection.count === 1
    /** As they are when the menu opens. */
    property var now: ({ tags: {} })

    // As texts, which change only with the names: new entries every second would swallow clicks.
    readonly property string categoryNames: JSON.stringify(engine.list.categories.map(one => one.name))
    readonly property string tagNames: JSON.stringify(engine.list.tags.map(one => one.name).slice(1))

    /** Something that needs a question first: remove, recheck, rename, move, limits, export, category, tag. */
    signal asked(what: string)

    onAboutToShow: now = engine.list.optionsOfSelected()

    component Option: LookMenuItem {
        property string name
        ticks: true
        tick: root.now?.[name] ?? 0
        onTriggered: root.engine.list.setOption(name, tick !== 2)
    }

    LookMenuItem { text: qsTr("Start"); onTriggered: root.engine.list.startSelected() }
    LookMenuItem { text: qsTr("Start without waiting"); onTriggered: root.engine.list.act(TorrentList.ForceStart) }
    LookMenuItem { text: qsTr("Stop"); onTriggered: root.engine.list.stopSelected() }
    LookMenuItem { text: qsTr("Remove…"); onTriggered: root.asked("remove") }
    LookSeparator {}
    LookMenuItem { text: qsTr("Open the folder"); onTriggered: root.engine.list.openFolder() }
    LookMenuItem { text: qsTr("Move the files…"); onTriggered: root.asked("move") }
    LookMenuItem { text: qsTr("Rename…"); enabled: root.one; onTriggered: root.asked("rename") }
    LookMenuItem { text: qsTr("Options and limits…"); onTriggered: root.asked("limits") }
    LookSeparator {}
    LookMenu {
        id: categories
        objectName: "categoryMenu"
        title: qsTr("Category")
        LookMenuItem { text: qsTr("New…"); ticks: true; onTriggered: root.asked("category") }
        LookSeparator {}
        Repeater {
            model: JSON.parse(root.categoryNames)
            LookMenuItem {
                required property string modelData
                text: modelData || qsTr("None")
                ticks: true
                tick: root.now?.category === modelData ? 2 : 0
                onTriggered: root.engine.list.setCategory(modelData)
            }
        }
    }
    LookMenu {
        id: tags
        objectName: "tagMenu"
        title: qsTr("Tags")
        LookMenuItem { text: qsTr("New…"); ticks: true; onTriggered: root.asked("tag") }
        LookSeparator { visible: root.engine.list.tags.length > 1; height: visible ? implicitHeight : 0 }
        Repeater {
            model: JSON.parse(root.tagNames)
            LookMenuItem {
                required property string modelData
                text: modelData
                ticks: true
                tick: root.now?.tags?.[modelData] ?? 0
                onTriggered: root.engine.list.setTag(modelData, tick !== 2)
            }
        }
    }
    LookMenu {
        title: qsTr("Download")
        Option { name: "sequential"; text: qsTr("In the order of the file") }
        Option { name: "firstLast"; text: qsTr("Beginning and end of files first") }
        Option { name: "superSeeding"; text: qsTr("Super seeding") }
        Option { name: "managed"; text: qsTr("Folder follows the category") }
        LookSeparator {}
        LookMenuItem { text: qsTr("First in the queue"); ticks: true; enabled: root.now?.queueing ?? false; onTriggered: root.engine.list.act(TorrentList.QueueTop) }
        LookMenuItem { text: qsTr("Earlier in the queue"); ticks: true; enabled: root.now?.queueing ?? false; onTriggered: root.engine.list.act(TorrentList.QueueUp) }
        LookMenuItem { text: qsTr("Later in the queue"); ticks: true; enabled: root.now?.queueing ?? false; onTriggered: root.engine.list.act(TorrentList.QueueDown) }
        LookMenuItem { text: qsTr("Last in the queue"); ticks: true; enabled: root.now?.queueing ?? false; onTriggered: root.engine.list.act(TorrentList.QueueBottom) }
    }
    LookSeparator {}
    LookMenuItem { text: qsTr("Check the files again"); enabled: root.now?.metadata ?? false; onTriggered: root.asked("recheck") }
    LookMenuItem { text: qsTr("Ask the trackers again"); onTriggered: root.engine.list.act(TorrentList.Reannounce) }
    LookSeparator {}
    LookMenu {
        title: qsTr("Copy")
        LookMenuItem { text: qsTr("Name"); onTriggered: root.engine.list.copy("name") }
        LookMenuItem { text: qsTr("Hash"); onTriggered: root.engine.list.copy("hash") }
        LookMenuItem { text: qsTr("Magnet link"); onTriggered: root.engine.list.copy("magnet") }
    }
    LookMenuItem { text: qsTr("Save the torrent file…"); enabled: root.now?.metadata ?? false; onTriggered: root.asked("export") }
}
