import QtQuick

/** Asks for the name of a torrent or a tag. */
LookDialog {
    id: dialog

    required property Engine engine
    /** rename or tag */
    property string job
    /** What is made is given to the selected torrents too. */
    property bool give: false

    function ask(what: string, before: string, forSelected: bool) {
        job = what
        give = forSelected
        name.text = before
        open()
    }

    title: job === "rename" ? qsTr("Rename the torrent") : qsTr("New tag")
    accept: job === "rename" ? qsTr("Save") : qsTr("Make")
    ready: name.text.trim().length > 0
    onOpened: {
        name.forceActiveFocus()
        name.selectAll()
    }
    check: () => {
        const text = name.text.trim()
        if (job === "rename") {
            engine.list.rename(text)
            return ""
        }
        const wrong = engine.list.addTag(text)
        if (!wrong && give)
            engine.list.setTag(text, true)
        return wrong
    }

    LookField {
        id: name
        objectName: "name"
        width: parent.width
        spoken: qsTr("Name")
        placeholderText: qsTr("Name")
        onAccepted: if (dialog.ready) dialog.accept_()
    }
}
