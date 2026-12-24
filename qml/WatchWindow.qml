import QtQuick
import QtQuick.Dialogs

/** Folders whose torrent files are added by themselves. */
LookDialog {
    id: root

    required property Engine engine
    property var folders: []

    function refresh() { folders = engine.adding.watched() }

    title: qsTr("Watched folders")
    accept: qsTr("Watch another folder…")
    refuse: qsTr("Close")
    width: 520
    check: () => {
        another.open()
        return " "
    }
    onAboutToShow: refresh()

    Text {
        textFormat: Text.PlainText
        width: parent.width
        wrapMode: Text.Wrap
        text: qsTr("Torrent files that appear in these folders are added by themselves and then renamed or removed.")
        color: Look.dim
        font.pixelSize: Look.textSize
    }
    Repeater {
        model: root.folders
        Item {
            id: line
            required property var modelData
            width: parent.width
            height: Look.control
            Text { anchors { left: parent.left; right: buttons.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: line.modelData.path; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize; elide: Text.ElideMiddle }
            Row {
                id: buttons
                anchors.right: parent.right
                spacing: 2
                ToolAction { glyph: "settings"; text: qsTr("Options"); onClicked: how.ask(line.modelData.path, line.modelData.options) }
                ToolAction { glyph: "list-remove"; text: qsTr("Watch no longer"); onClicked: { root.engine.adding.unwatch(line.modelData.path); root.refresh() } }
            }
        }
    }
    FolderDialog { id: another; onAccepted: how.ask(Paths.local(selectedFolder), {}) }
    LookDialog {
        id: how
        objectName: "watchOptions"
        property string path
        function ask(where: string, now: var) {
            path = where
            options.put(now)
            inside.checked = now.recursive ?? false
            open()
        }
        title: path
        accept: qsTr("Save")
        width: 520
        ready: options.sound
        check: () => root.engine.adding.watch(path, Object.assign(options.take(), { recursive: inside.checked }))
        onAccepted: root.refresh()
        LookCheck { id: inside; text: qsTr("Also in the folders inside") }
        AddOptions { id: options; engine: root.engine; usual: true; width: parent.width }
    }
}
