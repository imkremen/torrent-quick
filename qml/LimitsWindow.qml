import QtQuick

/** What holds for the selected torrents only. */
LookDialog {
    id: root

    required property Engine engine
    property var before: ({})

    /** Only what somebody has changed is set, as the others may differ from torrent to torrent. */
    function changed(): var {
        const now = {
            folder: folder.text.trim(), unfinishedFolder: unfinishedFolder.text.trim(), managed: managed.value, comment: comment.text,
            downLimit: Math.round(Rate.read(Number(down.text))), upLimit: Math.round(Rate.read(Number(up.text))), dht: dht.value, pex: pex.value, lsd: lsd.value
        }
        const result = {}
        for (const name in now) {
            const same = before[name] === undefined ? now[name] === undefined || now[name] === "" || ((name === "downLimit" || name === "upLimit") && (name === "downLimit" ? down : up).text.trim() === "") : now[name] === before[name]
            if (!same)
                result[name] = now[name]
        }
        if (JSON.stringify(limits.value) !== limitsBefore)
            result.limits = limits.value
        return result
    }
    property string limitsBefore

    title: engine.list.selection.count > 1 ? qsTr("Options of %1 torrents").arg(engine.list.selection.count) : qsTr("Options of the torrent")
    accept: qsTr("Save")
    width: 520
    ready: limits.sound && [down, up].every(one => one.text.trim() === "" || Number(one.text) >= 0)
    check: () => engine.list.setLimits(changed())
    onAboutToShow: {
        const now = before = engine.list.limitsOfSelected()
        managed.value = now.managed
        folder.text = now.folder ?? ""
        unfinishedFolder.text = now.unfinishedFolder ?? ""
        down.text = Rate.shown(now.downLimit) ?? ""
        up.text = Rate.shown(now.upLimit) ?? ""
        dht.value = now.dht
        pex.value = now.pex
        lsd.value = now.lsd
        comment.text = now.comment ?? ""
        limits.put(now.limits ?? {})
        limitsBefore = JSON.stringify(limits.value)
    }

    readonly property var yesNo: [{ value: true, text: qsTr("on") }, { value: false, text: qsTr("off") }]
    function mixed(name: string, choices: var): var {
        return before[name] === undefined ? [{ value: undefined, text: qsTr("differs") }].concat(choices) : choices
    }

    ChoiceLine { id: managed; name: qsTr("Folder"); choices: root.mixed("managed", [{ value: false, text: qsTr("the one below") }, { value: true, text: qsTr("the one of the category") }]) }
    FolderLine { id: folder; name: qsTr("Folder"); enabled: !managed.value; placeholderText: qsTr("They differ") }
    FolderLine { id: unfinishedFolder; name: qsTr("Folder until finished"); enabled: !managed.value; placeholderText: qsTr("Until finished: the same folder") }
    SettingsLine { id: down; field.objectName: "torrentDown"; name: qsTr("Download, at most"); hint: Rate.words(root.before.downLimit === undefined ? qsTr("KiB/s; they differ") : qsTr("KiB/s; 0 means no limit")) }
    SettingsLine { id: up; name: qsTr("Upload, at most"); hint: Rate.words(root.before.upLimit === undefined ? qsTr("KiB/s; they differ") : qsTr("KiB/s; 0 means no limit")) }
    Heading { text: root.before.limits === undefined ? qsTr("Seeding (it differs; a change is for all)") : qsTr("Seeding") }
    ShareLimits { id: limits; width: parent.width }
    Heading { text: qsTr("Finding peers") }
    ChoiceLine { id: dht; enabled: !root.before.private; name: qsTr("DHT"); choices: root.mixed("dht", root.yesNo) }
    ChoiceLine { id: pex; enabled: !root.before.private; name: qsTr("PeX"); choices: root.mixed("pex", root.yesNo) }
    ChoiceLine { id: lsd; enabled: !root.before.private; name: qsTr("Local network"); choices: root.mixed("lsd", root.yesNo) }
    Heading { text: qsTr("Comment") }
    LookArea { id: comment; name: qsTr("Comment"); width: parent.width; height: 70 }
}
