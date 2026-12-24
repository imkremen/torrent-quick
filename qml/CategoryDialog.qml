import QtQuick

/** Makes a category or changes one. */
LookDialog {
    id: root

    required property Engine engine
    property bool fresh: true
    /** A new one is given to the selected torrents too. */
    property bool give: false

    function ask(before: string, forSelected: bool, below: string) {
        fresh = !before
        give = forSelected
        name.text = before || (below ? below + "/" : "")
        const now = before ? engine.list.categoryOptions(before) : {}
        folder.text = now.folder ?? ""
        unfinished.value = now.unfinished
        unfinishedFolder.text = now.unfinishedFolder ?? ""
        limits.put(now.limits ?? {})
        open()
    }

    title: fresh ? qsTr("New category") : qsTr("Category")
    accept: fresh ? qsTr("Make") : qsTr("Save")
    width: 480
    ready: name.text.trim().length > 0 && limits.sound
    onOpened: (fresh ? name : folder.field).forceActiveFocus()
    check: () => {
        const options = { folder: folder.text.trim(), limits: limits.value }
        if (unfinished.value !== undefined)
            Object.assign(options, { unfinished: unfinished.value, unfinishedFolder: unfinishedFolder.text.trim() })
        const wrong = engine.list.putCategory(name.text.trim(), options)
        if (!wrong && give)
            engine.list.setCategory(name.text.trim())
        return wrong
    }

    LookField {
        id: name
        objectName: "categoryName"
        width: parent.width
        readOnly: !root.fresh
        opacity: readOnly ? 0.6 : 1
        spoken: qsTr("Name")
        placeholderText: qsTr("Name; with / for one inside another")
        onAccepted: if (root.ready) root.accept_()
    }
    FolderLine { id: folder; field.objectName: "categoryFolder"; name: qsTr("Folder"); placeholderText: qsTr("Folder; empty for the usual one") }
    ChoiceLine { id: unfinished; name: qsTr("Until finished"); choices: [{ value: undefined, text: qsTr("As usual") }, { value: false, text: qsTr("in the same folder") }, { value: true, text: qsTr("in another folder") }] }
    FolderLine { id: unfinishedFolder; name: qsTr("Folder until finished"); visible: unfinished.value === true; placeholderText: qsTr("The usual one") }
    Heading { text: qsTr("Seeding") }
    ShareLimits { id: limits; width: parent.width }
}
