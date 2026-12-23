import QtQuick
import QtQuick.Controls.Basic

/** The list at the side: which torrents to show, by state, category and tag, and how many there are of each kind. */
ListView {
    id: filters

    required property Engine engine
    readonly property var names: [qsTr("All"), qsTr("Downloading"), qsTr("Seeding"), qsTr("Completed"), qsTr("Running"), qsTr("Stopped"), qsTr("Active"), qsTr("Checking"), qsTr("Errored")]
    readonly property var glyphs: ["filter-all", "downloading", "upload", "checked-completed", "torrent-start", "torrent-stop", "filter-active", "force-recheck", "error"]
    // Below the states: a heading, the categories, a heading, the tags. "None" is shown only beside others.
    readonly property int categories: engine.categories.length > 1 ? engine.categories.length : 0
    readonly property int tags: engine.tags.length > 1 ? engine.tags.length : 0
    readonly property int tagHeading: names.length + 1 + categories

    signal wanted(what: string, name: string)

    function isHeading(index: int): bool {
        return index === names.length || index === tagHeading
    }
    /** Shows only what the line stands for; for a category or tag that is chosen already, everything again. */
    function choose(index: int) {
        currentIndex = index
        const torrents = engine.torrents
        if (index < names.length) {
            torrents.filter = index
        } else if (index < tagHeading) {
            const wanted = "=" + engine.categories[index - names.length - 1].name
            torrents.category = torrents.category === wanted ? "" : wanted
        } else {
            const wanted = "=" + engine.tags[index - tagHeading - 1].name
            torrents.tag = torrents.tag === wanted ? "" : wanted
        }
    }
    function step(by: int) {
        let next = currentIndex + by
        if (isHeading(next))
            next += by
        if (next < 0 || next >= count)
            return
        currentIndex = next
        if (next < names.length)
            engine.torrents.filter = next
    }

    model: tagHeading + 1 + tags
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
    Keys.onSpacePressed: choose(currentIndex)
    Keys.onReturnPressed: choose(currentIndex)

    delegate: AbstractButton {
        id: item

        required property int index
        readonly property bool heading: filters.isHeading(index)
        readonly property bool category: index > filters.names.length && index < filters.tagHeading
        readonly property bool tag: index > filters.tagHeading
        // Counts change every second, so a line looks its own up instead of being made anew. Lists may be shorter for a moment.
        readonly property var group: category ? filters.engine.categories[index - filters.names.length - 1] : tag ? filters.engine.tags[index - filters.tagHeading - 1] : undefined
        readonly property string name: group?.name ?? ""
        readonly property int number: (category || tag ? group?.count : filters.engine.counts[index]) ?? 0
        readonly property bool chosen: heading ? false : category ? filters.engine.torrents.category === "=" + name
            : tag ? filters.engine.torrents.tag === "=" + name : filters.engine.torrents.filter === index

        width: ListView.view.width - (filters.interactive ? 12 : 0) // beside the scroll bar
        height: Look.row + 2
        focusPolicy: Qt.NoFocus
        text: heading ? (index === filters.names.length ? qsTr("Categories") : qsTr("Tags"))
            : category ? name || qsTr("No category") : tag ? name || qsTr("No tag") : filters.names[index] ?? ""
        Accessible.name: text
        Accessible.role: heading ? Accessible.Heading : Accessible.Button
        onClicked: if (!heading) filters.choose(index)

        TapHandler {
            acceptedButtons: Qt.RightButton
            enabled: item.category || item.tag
            onTapped: {
                actions.category = item.category
                actions.name = item.name
                actions.popup()
            }
        }

        background: Rectangle {
            radius: Look.radius
            color: item.heading ? "transparent" : item.chosen ? Look.marked : item.down ? Look.pressed : item.hovered ? Look.hover : "transparent"
            border.width: item.ListView.isCurrentItem && filters.activeFocus && !Look.mac ? 1 : 0
            border.color: Look.accent

            Rectangle {
                visible: item.chosen && Look.name === "fluent"
                width: 3
                height: 16
                radius: 1.5
                anchors.verticalCenter: parent.verticalCenter
                color: Look.accent
            }
        }
        contentItem: Item {
            Glyph {
                id: glyph
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                visible: !item.heading
                name: item.heading ? "" : item.category ? "directory" : item.tag ? "tag" : filters.glyphs[item.index] ?? ""
                color: Look.mac ? (Look.dark ? Qt.lighter(Look.accent, 1.6) : Look.accent) : Look.text
            }
            Text {
                anchors { left: item.heading ? parent.left : glyph.right; leftMargin: item.heading ? 12 : 10; right: count.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                text: item.text
                textFormat: Text.PlainText
                color: item.heading || (item.group && !item.name) ? Look.dim : Look.text
                font { pixelSize: item.heading ? Look.textSize - 1 : Look.textSize; weight: item.heading ? Font.DemiBold : Font.Normal }
                elide: Text.ElideRight
            }
            Text {
                id: count
                anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
                text: item.heading ? "" : item.number
                color: Look.dim
                font.pixelSize: Look.textSize - 1
            }
            ToolAction {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                visible: item.heading
                enabled: filters.engine.ready
                scale: 0.85
                glyph: "list-add"
                text: item.index === filters.names.length ? qsTr("New category") : qsTr("New tag")
                onClicked: filters.wanted(item.index === filters.names.length ? "category" : "tag", "")
            }
        }
    }

    LookMenu {
        id: actions
        objectName: "groupMenu"
        property bool category
        property string name
        LookMenuItem { text: actions.category ? qsTr("New category…") : qsTr("New tag…"); onTriggered: filters.wanted(actions.category ? "category" : "tag", "") }
        LookMenuItem { visible: actions.category; enabled: actions.name; text: qsTr("Change the folder…"); onTriggered: filters.wanted("editCategory", actions.name) }
        LookMenuItem { enabled: actions.name; text: qsTr("Remove"); onTriggered: actions.category ? filters.engine.removeCategory(actions.name) : filters.engine.removeTag(actions.name) }
    }
}
