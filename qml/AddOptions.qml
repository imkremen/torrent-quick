import QtQuick

/** How a torrent is to be added. What is left "as usual" is not part of the options. */
Column {
    id: root

    required property Engine engine
    /** Everything can be left as usual: for folders that are watched and for rules, which last longer than today's settings. */
    property bool usual: false
    readonly property bool sound: limits.sound && [down, up].every(one => one.text.trim() === "" || Number(one.text) >= 0)
    property var tags: []
    property var recent: []

    function put(options: var) {
        const has = name => options[name] !== undefined && options[name] !== null
        const pick = (line, name) => line.value = has(name) ? options[name] : undefined
        pick(managed, "managed"); pick(start, "start"); pick(top, "top"); pick(stopAt, "stopAt"); pick(layoutLine, "layout"); pick(unfinished, "unfinished")
        folder.text = options.folder ?? ""
        unfinishedFolder.text = options.unfinishedFolder ?? ""
        category.value = options.category ?? ""
        tags = Array.from(options.tags ?? [])
        trust.checked = options.trust ?? false
        sequential.checked = options.sequential ?? false
        firstLast.checked = options.firstLast ?? false
        down.text = Rate.shown(options.downLimit) || ""
        up.text = Rate.shown(options.upLimit) || ""
        limits.put(options.limits ?? {})
        if (!usual)
            followCategory()
    }
    function take(): var {
        const options = {
            folder: folder.text.trim(), category: category.value, tags: tags, trust: trust.checked, sequential: sequential.checked, firstLast: firstLast.checked, limits: limits.value,
            managed: managed.value, start: start.value, top: top.value, stopAt: stopAt.value, layout: layoutLine.value, unfinished: unfinished.value, unfinishedFolder: unfinishedFolder.text.trim()
        }
        if (Number(down.text) > 0)
            options.downLimit = Math.round(Rate.read(Number(down.text)))
        if (Number(up.text) > 0)
            options.upLimit = Math.round(Rate.read(Number(up.text)))
        for (const name in options) {
            if (options[name] === undefined)
                delete options[name]
        }
        return options
    }
    function followCategory() {
        if (usual || !managed.value)
            return
        const folders = engine.adding.foldersOf(category.value, true)
        folder.text = folders.folder ?? ""
        unfinished.value = folders.unfinished
        unfinishedFolder.text = folders.unfinishedFolder ?? ""
    }

    readonly property var maybe: usual ? [{ value: undefined, text: qsTr("As usual") }] : []

    spacing: 8

    ChoiceLine {
        id: managed
        objectName: "managed"
        name: qsTr("Folder")
        choices: root.maybe.concat([{ value: false, text: qsTr("the one below") }, { value: true, text: qsTr("the one of the category") }])
        onChosen: root.followCategory()
    }
    FolderLine { id: folder; field.objectName: "newFolder"; name: qsTr("Folder"); recent: root.recent; enabled: managed.value !== true; placeholderText: qsTr("The usual one") }
    ChoiceLine {
        id: unfinished
        enabled: managed.value !== true
        name: qsTr("Until finished")
        choices: root.maybe.concat([{ value: false, text: qsTr("in the same folder") }, { value: true, text: qsTr("in another folder") }])
    }
    FolderLine { id: unfinishedFolder; name: qsTr("Folder until finished"); visible: unfinished.value === true; enabled: managed.value !== true; placeholderText: qsTr("The usual one") }
    ChoiceLine {
        id: category
        objectName: "newCategory"
        name: qsTr("Category")
        choices: root.engine.list.categories.map(one => ({ value: one.name, text: one.name || qsTr("None") }))
        onChosen: root.followCategory()
    }
    Item {
        width: parent.width
        height: Look.control
        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter; text: qsTr("Tags"); color: Look.text; font.pixelSize: Look.textSize }
        LookButton {
            id: tagButton
            anchors { left: parent.left; leftMargin: 178; right: parent.right }
            text: root.tags.join(", ") || qsTr("None")
            onClicked: tagMenu.popup(tagButton, 0, height)
        }
        LookMenu {
            id: tagMenu
            LookMenuItem { enabled: false; text: qsTr("There are no tags yet"); visible: root.engine.list.tags.length < 2 }
            Repeater {
                // As a text, which changes only with the names: new entries every second would swallow clicks.
                readonly property string names: JSON.stringify(root.engine.list.tags.slice(1).map(one => one.name))
                model: JSON.parse(names)
                LookMenuItem {
                    required property string modelData
                    text: modelData
                    ticks: true
                    tick: root.tags.includes(modelData) ? 2 : 0
                    onTriggered: root.tags = tick ? root.tags.filter(one => one !== modelData) : root.tags.concat([modelData])
                }
            }
        }
    }
    ChoiceLine { id: start; objectName: "newStart"; name: qsTr("Start"); choices: root.maybe.concat([{ value: true, text: qsTr("at once") }, { value: false, text: qsTr("later, by hand") }]) }
    ChoiceLine { id: stopAt; name: qsTr("Stop again"); choices: root.maybe.concat([{ value: "never", text: qsTr("never") }, { value: "known", text: qsTr("when the files are known") }, { value: "checked", text: qsTr("when the files are checked") }]) }
    ChoiceLine { id: top; name: qsTr("In the queue"); choices: root.maybe.concat([{ value: false, text: qsTr("last") }, { value: true, text: qsTr("first") }]) }
    ChoiceLine { id: layoutLine; name: qsTr("Folder of the torrent"); choices: root.maybe.concat([{ value: "asIs", text: qsTr("as the torrent has it") }, { value: "always", text: qsTr("always make one") }, { value: "never", text: qsTr("never make one") }]) }
    LookCheck { id: sequential; text: qsTr("Download in the order of the file") }
    LookCheck { id: firstLast; text: qsTr("Download beginning and end of files first") }
    LookCheck { id: trust; text: qsTr("The files are complete already, do not check them") }

    // Seldom needed, so it does not take room.
    LookButton { text: more.visible ? qsTr("Fewer options") : qsTr("Limits…"); onClicked: more.visible = !more.visible }
    Column {
        id: more
        visible: false
        width: parent.width
        spacing: 8
        SettingsLine { id: down; objectName: "addDown"; name: qsTr("Download, at most"); hint: Rate.words(qsTr("KiB/s; empty means no limit")) }
        SettingsLine { id: up; name: qsTr("Upload, at most"); hint: Rate.words(qsTr("KiB/s; empty means no limit")) }
        ShareLimits { id: limits; width: parent.width }
    }
}
