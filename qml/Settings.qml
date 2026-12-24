import QtQuick
import QtQuick.Controls.Basic

/** All there is to set, by pages and with a search over them. Nothing is changed before the button is pressed. */
LookDialog {
    id: settings

    required property Engine engine
    required property Memory memory
    required property Desktop desktop
    property var all: []
    property var changed: ({})
    property int page: 0
    readonly property var pages: all.reduce((names, one) => names.includes(one.page) ? names : names.concat([one.page]), [])
    readonly property var byKey: all.reduce((table, one) => { table[one.key] = one; return table }, {})
    readonly property var shown: {
        const words = search.text.trim().toLowerCase().split(/\s+/).filter(one => one)
        if (words.length === 0)
            return all.filter(one => one.page === pages[page])
        return all.filter(one => {
            const text = [one.page, one.group, one.name, one.hint, one.key].join(" ").toLowerCase()
            return words.every(word => text.includes(word))
        })
    }

    // The window's own ones are kept by the window; the engine knows nothing of them.
    function own(): var {
        const line = (group, key, kind, name, usual, more) => Object.assign({ page: qsTr("Window"), group: group, key: "window." + key, kind: kind, name: name, value: memory.value(key, usual), hint: "" }, more)
        const choices = texts => texts.map((text, at) => ({ value: at, text: text }))
        const look = qsTr("Look"), start = qsTr("Start and end"), tray = qsTr("Icon beside the clock"), list = qsTr("List"), ask = qsTr("Questions")
        const click = choices([qsTr("starts or stops it"), qsTr("opens the file"), qsTr("opens its folder"), qsTr("opens its options"), qsTr("does nothing")])
        return [
            line(look, "language", "choice", qsTr("Language"), "", { choices: desktop.languages(), hint: qsTr("After the next start") }),
            line(look, "scheme", "choice", qsTr("Colours"), "", { choices: [{ value: "", text: qsTr("as the system") }, { value: "light", text: qsTr("light") }, { value: "dark", text: qsTr("dark") }] }),
            line(look, "scale", "choice", qsTr("Size of text and everything else"), 100, { choices: [80, 90, 100, 110, 125, 150, 175, 200].map(one => ({ value: one, text: one + " %" })), hint: qsTr("After the next start") }),
            line(look, "bits", "switch", qsTr("Speeds and their limits in bits, as those who sell connections count"), false, { hint: qsTr("Mbit/s in place of MiB/s; sizes stay in bytes") }),
            line(look, "titleSpeed", "switch", qsTr("Speeds in the title of the window"), false),
            line(look, "freeSpace", "switch", qsTr("Free room on the disk at the foot of the window"), false),
            line(look, "ownAddress", "switch", qsTr("Own address at the foot of the window"), false),
            line(look, "showFilters", "switch", qsTr("States, categories, tags and trackers at the side"), true),
            line(look, "showFeeds", "switch", qsTr("News of sites (RSS)"), true),
            line(look, "showSearch", "switch", qsTr("Search on sites"), true),
            line(list, "stripes", "switch", qsTr("Every second row in another shade"), true),
            line(list, "stateColours", "switch", qsTr("Colours for the states of torrents"), true),
            line(list, "hideZero", "choice", qsTr("Hide zeros"), 0, { choices: choices([qsTr("never"), qsTr("always"), qsTr("only of stopped torrents")]) }),
            line(list, "hideEmpty", "switch", qsTr("Hide states without a torrent at the side"), false),
            line(list, "clickUnfinished", "choice", qsTr("Double click on an unfinished torrent"), 0, { choices: click }),
            line(list, "clickFinished", "choice", qsTr("Double click on a finished torrent"), 2, { choices: click }),
            line(tray, "tray", "switch", qsTr("Icon beside the clock"), true),
            line(tray, "closeToTray", "switch", qsTr("Closing the window leaves the program running there"), true, { needs: "window.tray" }),
            line(tray, "minimizeToTray", "switch", qsTr("Minimizing the window hides it there"), false, { needs: "window.tray" }),
            line(tray, "notify", "switch", qsTr("Tell when a download has finished"), true, { needs: "window.tray" }),
            line(tray, "notifyAdded", "switch", qsTr("Tell of new torrents"), false, { needs: "window.tray" }),
            ...desktop.lines().map(one => Object.assign({}, one, { page: qsTr("Window"), group: start, key: "desktop." + one.key })),
            line(start, "startAs", "choice", qsTr("The window begins"), 0, { choices: choices([qsTr("as it was"), qsTr("minimized"), qsTr("hidden, with only the icon")]) }),
            line(ask, "askOptions", "switch", qsTr("Ask for folder, files and more before adding"), true),
            line(ask, "folderHistory", "number", qsTr("Earlier folders to offer there"), 8, { least: 0, most: 99 }),
            line(ask, "askRemove", "switch", qsTr("Ask before removing torrents"), true),
            line(ask, "askRecheck", "switch", qsTr("Ask before checking files again"), true),
            line(ask, "askTagRemoval", "switch", qsTr("Ask before removing a category or tag"), true),
            line(ask, "askQuit", "switch", qsTr("Ask before ending while torrents are active"), true),
            line(ask, "askDone", "switch", qsTr("Ask before ending when all is finished"), true)
        ]
    }
    function usable(one: var): bool {
        if (!one.needs)
            return true
        const other = byKey[one.needs]
        const now = one.needs in changed ? changed[one.needs] : other?.value
        return !!now && (!other || usable(other))
    }

    title: qsTr("Settings")
    accept: qsTr("Save")
    width: Math.min(860, (Overlay.overlay?.width ?? 860) - 30)
    check: () => {
        const theirs = {}, ours = {}, system = {}
        for (const key in changed)
            (key.startsWith("window.") ? ours : key.startsWith("desktop.") ? system : theirs)[key.replace(/^(window|desktop)\./, "")] = changed[key]
        const history = ours.folderHistory
        let problem = history !== undefined && !(Number.isInteger(history) && history >= 0 && history <= 99) ? qsTr("%1: a whole number from %2 to %3").arg(byKey["window.folderHistory"].name).arg(0).arg(99) : engine.change(theirs)
        if (!problem) {
            for (const key in ours)
                memory.setValue(key, ours[key])
        }
        for (const key in problem ? {} : system)
            problem = problem || desktop.change(key, system[key])
        return problem
    }
    onAboutToShow: {
        changed = {}
        search.text = ""
        all = own().concat(engine.settingLines())
    }
    onClosed: all = []

    LookField {
        id: search
        objectName: "settingSearch"
        width: parent.width
        placeholderText: qsTr("Search in the settings")
        spoken: placeholderText
        Keys.onReturnPressed: {} // what is looked for is shown already
        Keys.onEnterPressed: {}
    }
    Row {
        width: parent.width
        height: Math.min(470, (settings.Overlay.overlay?.height ?? 720) - 232)
        spacing: 14

        ListView {
            id: names
            objectName: "settingPages"
            width: 168
            height: parent.height
            model: settings.pages
            interactive: contentHeight > height
            clip: true
            activeFocusOnTab: true
            currentIndex: settings.page
            Keys.onUpPressed: settings.page = Math.max(0, settings.page - 1)
            Keys.onDownPressed: settings.page = Math.min(count - 1, settings.page + 1)
            Keys.onPressed: event => {
                if (event.key !== Qt.Key_Home && event.key !== Qt.Key_End)
                    return
                settings.page = event.key === Qt.Key_Home ? 0 : count - 1
                event.accepted = true
            }
            delegate: AbstractButton {
                id: name
                required property int index
                required property string modelData
                readonly property bool chosen: !search.text.trim() && settings.page === index
                width: ListView.view.width
                height: Look.row + 4
                text: modelData
                focusPolicy: Qt.NoFocus
                Accessible.role: Accessible.PageTab
                onClicked: { search.text = ""; settings.page = index }
                background: Rectangle {
                    radius: Look.radius
                    color: name.chosen ? Look.marked : name.hovered ? Look.hover : "transparent"
                    border { width: name.chosen && names.activeFocus && Look.keys ? 2 : 0; color: Look.accent }
                }
                contentItem: Text { textFormat: Text.PlainText; leftPadding: 10; rightPadding: 10; horizontalAlignment: Text.AlignLeft; text: name.text; color: Look.text; font { pixelSize: Look.textSize; weight: name.chosen ? Font.DemiBold : Font.Normal } verticalAlignment: Text.AlignVCenter; elide: Text.ElideRight }
            }
        }
        Rectangle { width: 1; height: parent.height; color: Look.line }
        ListView {
            id: lines
            objectName: "settingLines"
            width: parent.width - names.width - 29
            height: parent.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            cacheBuffer: 4000 // fields keep the focus while the list moves
            readonly property Item focused: Window.activeFocusItem
            onFocusedChanged: Look.reveal(this, focused)
            model: settings.shown
            ScrollBar.vertical: Bar {}
            delegate: Column {
                id: line
                required property int index
                required property var modelData
                readonly property var before: settings.shown[index - 1]
                readonly property string heading: (search.text.trim() ? modelData.page + " · " : "") + modelData.group
                transform: Translate { x: Look.mirrored ? 14 : 0 } // the list itself puts all its lines at the left
                width: ListView.view.width - 14
                spacing: 6
                bottomPadding: 8

                Heading { visible: !line.before || line.before.group !== line.modelData.group || line.before.page !== line.modelData.page; text: line.heading }
                SettingRow {
                    width: parent.width
                    setting: line.modelData
                    value: line.modelData.key in settings.changed ? settings.changed[line.modelData.key] : line.modelData.value
                    usable: settings.usable(line.modelData)
                    onEdited: (key, value) => {
                        const next = Object.assign({}, settings.changed, { [key]: value })
                        if (value === line.modelData.value)
                            delete next[key]
                        settings.changed = next
                    }
                    onActed: key => {
                        settings.problem = key.startsWith("desktop.") ? settings.desktop.change(key.slice(8), true) : settings.engine.actSetting(key)
                        const now = settings.engine.settingLines()
                        settings.all = settings.own().concat(now)
                    }
                }
            }
            Text {
                textFormat: Text.PlainText
                visible: lines.count === 0
                text: qsTr("Nothing found")
                color: Look.dim
                font.pixelSize: Look.textSize
            }
        }
    }
}
