import QtQuick
import QtQuick.Controls.Basic

/** The list at the side: which torrents to show, by state, category, tag and tracker, and how many there are of each kind. */
ListView {
    id: filters

    required property Engine engine
    readonly property var names: [qsTr("All"), qsTr("Downloading"), qsTr("Seeding"), qsTr("Completed"), qsTr("Running"), qsTr("Stopped"), qsTr("Active"), qsTr("Checking"), qsTr("Errored")]
    readonly property var glyphs: ["filter-all", "downloading", "upload", "checked-completed", "torrent-start", "torrent-stop", "filter-active", "force-recheck", "error"]
    /** Which trackers are listed: troubles only when there are some. Counts change every second, this hardly ever. */
    readonly property string trackers: engine.list.trackers.length <= 4 ? "" : engine.list.trackers.map((one, at) => at < 1 || at > 3 || one.count > 0 || engine.list.torrents.tracker === one.filter ? at : -1).filter(at => at >= 0).join()
    // Groups with nothing but "none" are not worth a line.
    readonly property var lines: {
        const group = (kind, count) => Array.from({ length: count > 1 ? count : 0 }, (one, at) => ({ kind: kind, at: at }))
        const heading = kind => [{ kind: "heading", at: kind }]
        return shownStates.split(",").map(at => ({ kind: "state", at: Number(at) })).concat(heading("category"), group("category", engine.list.categories.length), heading("tag"), group("tag", engine.list.tags.length)
            , trackers ? heading("tracker").concat(trackers.split(",").map(at => ({ kind: "tracker", at: Number(at) }))) : [])
    }

    /** States without a torrent take no line, but for "All" and the chosen one. */
    property bool hideEmpty: false
    readonly property string shownStates: names.map((name, at) => !hideEmpty || at === 0 || engine.list.counts[at] > 0 || engine.list.torrents.filter === at ? at : -1).filter(at => at >= 0).join()

    signal wanted(what: string, name: string)

    /** The entry of the engine a line stands for; lists may be shorter for a moment. */
    function groupOf(line: var): var {
        return ({ category: engine.list.categories, tag: engine.list.tags, tracker: engine.list.trackers })[line?.kind]?.[line.at]
    }
    function filtersOf(kind: string): var {
        return (engine.list.torrents[kind] ?? "").split("\n").filter(one => one)
    }
    /** Shows only what the line stands for; for a group that is chosen already, everything again. With Ctrl a group comes to the others or goes, with Shift all up to it come. */
    function choose(index: int, modifiers: int) {
        const from = currentIndex
        currentIndex = index
        const line = lines[index]
        if (line.kind === "state")
            engine.list.torrents.filter = line.at
        else if (line.kind !== "heading")
            engine.list.torrents[line.kind] = togetherWith(line, index, from, modifiers).join("\n")
    }
    function togetherWith(line: var, index: int, from: int, modifiers: int): var {
        const one = groupOf(line).filter, now = filtersOf(line.kind)
        if (modifiers & Qt.ShiftModifier && lines[from]?.kind === line.kind)
            return lines.slice(Math.min(from, index), Math.max(from, index) + 1).map(each => groupOf(each).filter)
        if (modifiers & Qt.ControlModifier)
            return now.includes(one) ? now.filter(each => each !== one) : now.concat(one)
        return now.length === 1 && now[0] === one ? [] : [one]
    }

    /** The line that torrents are being carried over, or -1: a category, none, or a tag. */
    property int over: -1
    function lineAt(place: point): int {
        if (!visible || place.x < 0 || place.x > width || place.y < 0 || place.y > height)
            return -1
        // Near an edge the list goes on.
        const by = place.y < 24 ? -10 : place.y > height - 24 ? 10 : 0
        if (by && interactive)
            contentY = Math.max(originY, Math.min(originY + contentHeight - height, contentY + by))
        const index = indexAt(place.x, place.y + contentY)
        return index >= 0 && (lines[index].kind === "category" || (lines[index].kind === "tag" && groupOf(lines[index]).name)) ? index : -1
    }
    function drop() {
        const line = lines[over], group = groupOf(line)
        over = -1
        if (line?.kind === "category")
            engine.list.setCategory(group.name)
        else if (group)
            engine.list.setTag(group.name, true)
    }
    function step(by: int) {
        let next = currentIndex + by
        // Headings with a + are stopped at, for the key that does the same.
        if (lines[next]?.kind === "heading" && lines[next].at === "tracker")
            next += by
        if (next < 0 || next >= count)
            return
        currentIndex = next
        if (lines[next].kind === "state")
            engine.list.torrents.filter = lines[next].at
    }

    model: Rows { count: filters.lines.length }
    interactive: contentHeight > height
    clip: interactive
    boundsBehavior: Flickable.StopAtBounds
    spacing: 2
    currentIndex: 0
    activeFocusOnTab: true
    keyNavigationEnabled: false
    highlightFollowsCurrentItem: true
    ScrollBar.vertical: Bar {}
    Keys.onUpPressed: step(-1)
    Keys.onDownPressed: step(1)
    Keys.onPressed: event => {
        const line = lines[currentIndex]
        if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
            step((event.key === Qt.Key_Home ? 0 : count - 1) - currentIndex)
        } else if (Look.menuKey(event) || event.key === Qt.Key_Delete) {
            if (line?.kind !== "category" && line?.kind !== "tag" && line?.kind !== "heading")
                return
            actions.category = line.kind === "category" || line.at === "category"
            actions.name = groupOf(line)?.name ?? ""
            if (event.key !== Qt.Key_Delete)
                actions.openAt(currentItem)
            else if (actions.name)
                wanted(actions.category ? "removeCategory" : "removeTag", actions.name)
        } else if ([Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].includes(event.key) && line) {
            if (line.kind === "heading")
                wanted(line.at, "")
            else
                choose(currentIndex, event.modifiers)
        } else {
            return
        }
        event.accepted = true
    }

    delegate: AbstractButton {
        id: item

        required property int index
        readonly property var line: filters.lines[index]
        readonly property string kind: line?.kind ?? ""
        readonly property bool heading: kind === "heading"
        readonly property var group: filters.groupOf(line)
        readonly property string name: group?.name ?? ""
        readonly property int number: (kind === "state" ? filters.engine.list.counts[line.at] : group?.count) ?? 0
        readonly property bool chosen: kind === "state" ? filters.engine.list.torrents.filter === line.at : !!group && filters.filtersOf(kind).includes(group.filter)
        readonly property var none: ({ category: [qsTr("No category")], tag: [qsTr("No tag")], tracker: [qsTr("No tracker"), qsTr("With an error"), qsTr("Not reached"), qsTr("With a warning")] })

        width: ListView.view.width - (filters.interactive ? 12 : 0) // beside the scroll bar
        height: Look.row + 2
        focusPolicy: Qt.NoFocus
        text: heading ? ({ category: qsTr("Categories"), tag: qsTr("Tags"), tracker: qsTr("Trackers") })[line.at]
            : kind === "state" ? filters.names[line.at] : name || (none[kind]?.[line.at] ?? "")
        Accessible.name: text
        Accessible.role: heading ? Accessible.Heading : Accessible.Button
        onClicked: if (!heading) filters.choose(index, Hands.modifiers())

        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: item.kind === "category" || item.kind === "tag"
            onTapped: {
                actions.category = item.kind === "category"
                actions.name = item.name
                actions.popup()
            }
        }

        background: Rectangle {
            radius: Look.radius
            color: item.heading ? "transparent" : item.chosen ? Look.marked : item.down ? Look.pressed : item.hovered ? Look.hover : "transparent"
            border.width: filters.over === item.index || (item.ListView.isCurrentItem && filters.activeFocus && Look.keys) ? 2 : 0
            border.color: Look.accent

            Rectangle {
                visible: item.chosen && Look.name === "fluent"
                width: 3
                height: 16
                radius: 1.5
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                color: Look.accent
            }
        }
        contentItem: Item {
            Glyph {
                id: glyph
                anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
                visible: !item.heading
                name: item.kind === "state" ? filters.glyphs[item.line.at] : ({ category: "directory", tag: "tag", tracker: item.line?.at > 0 && item.line.at < 4 ? "error" : "link" })[item.kind] ?? ""
                color: Look.mac ? (Look.dark ? Qt.lighter(Look.accent, 1.6) : Look.accent) : Look.text
            }
            Text {
                anchors { left: item.heading ? parent.left : glyph.right; leftMargin: item.heading ? 12 : 10; right: count.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: item.text
                textFormat: Text.PlainText
                color: item.heading || (item.group && !item.name) ? Look.dim : Look.text
                font { pixelSize: item.heading ? Look.textSize - 1 : Look.textSize; weight: item.heading ? Font.DemiBold : Font.Normal }
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                id: count
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                text: item.heading ? "" : item.number
                color: Look.dim
                font.pixelSize: Look.textSize - 1
            }
            ToolAction {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                visible: item.heading && item.line.at !== "tracker"
                enabled: filters.engine.ready
                focusPolicy: Qt.NoFocus // the line itself does it
                scale: 0.85
                glyph: "list-add"
                text: item.line?.at === "category" ? qsTr("New category") : qsTr("New tag")
                onClicked: filters.wanted(item.line?.at === "category" ? "category" : "tag", "")
            }
        }
    }

    LookMenu {
        id: actions
        objectName: "groupMenu"
        property bool category
        property string name
        LookMenuItem { text: actions.category ? qsTr("New category…") : qsTr("New tag…"); onTriggered: filters.wanted(actions.category ? "category" : "tag", "") }
        LookMenuItem { visible: actions.category; enabled: actions.name; text: qsTr("New one inside…"); onTriggered: filters.wanted("subcategory", actions.name) }
        LookMenuItem { visible: actions.category; enabled: actions.name; text: qsTr("Folder and limits…"); onTriggered: filters.wanted("editCategory", actions.name) }
        LookMenuItem { enabled: actions.name; text: qsTr("Remove"); onTriggered: filters.wanted(actions.category ? "removeCategory" : "removeTag", actions.name) }
    }
}
