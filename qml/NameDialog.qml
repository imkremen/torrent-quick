import QtQuick
import QtQuick.Dialogs

/** Asks for the name of a torrent, a category or a tag. */
LookDialog {
    id: dialog

    required property Engine engine
    /** rename, category, editCategory or tag */
    property string job
    /** What is made is given to the selected torrents too. */
    property bool give: false
    readonly property bool withFolder: job === "category" || job === "editCategory"

    function ask(what: string, before: string, forSelected: bool) {
        job = what
        give = forSelected
        name.text = before
        folder.text = what === "editCategory" ? engine.categoryFolder(before) : ""
        open()
    }

    title: ({ rename: qsTr("Rename the torrent"), category: qsTr("New category"), editCategory: qsTr("Category"), tag: qsTr("New tag") })[job] ?? ""
    accept: job === "rename" || job === "editCategory" ? qsTr("Save") : qsTr("Make")
    ready: name.text.trim().length > 0
    onOpened: {
        const first = job === "editCategory" ? folder : name
        first.forceActiveFocus()
        first.selectAll()
    }
    check: () => {
        const text = name.text.trim()
        if (job === "rename") {
            engine.rename(text)
            return ""
        }
        const wrong = withFolder ? engine.putCategory(text, folder.text.trim()) : engine.addTag(text)
        if (!wrong && give)
            withFolder ? engine.setCategory(text) : engine.setTag(text, true)
        return wrong
    }

    LookField {
        id: name
        objectName: "name"
        width: parent.width
        readOnly: dialog.job === "editCategory"
        opacity: readOnly ? 0.6 : 1
        Accessible.name: qsTr("Name")
        placeholderText: qsTr("Name")
        onAccepted: if (dialog.ready) dialog.accept_()
    }
    Item {
        width: parent.width
        height: Look.control
        visible: dialog.withFolder
        LookField {
            id: folder
            objectName: "categoryFolder"
            anchors { left: parent.left; right: choose.left; rightMargin: 8 }
            Accessible.name: qsTr("Folder")
            placeholderText: qsTr("Folder; empty for the usual one")
            onAccepted: if (dialog.ready) dialog.accept_()
        }
        LookButton {
            id: choose
            anchors.right: parent.right
            text: qsTr("Choose…")
            onClicked: folders.open()
        }
    }
    FolderDialog {
        id: folders
        onAccepted: folder.text = dialog.engine.localPath(selectedFolder)
    }
}
