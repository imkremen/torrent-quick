import QtQuick
import QtQuick.Controls.Basic

/** News of sites: the feeds at the side, their articles, and the one that is read. */
FocusScope {
    id: root

    required property Engine engine
    required property Memory memory
    readonly property Feeds feeds: engine.feeds
    property string filter
    /** "" is everything. */
    property string path
    property bool onlyUnread: false
    property var closed: []
    property var articles: []
    property var article: null
    readonly property var item: feeds?.items.find(one => one.path === path) ?? null
    readonly property string folder: !item ? "" : item.folder ? item.path : item.path.split("\\").slice(0, -1).join("\\")
    readonly property var lines: (feeds?.items ?? []).filter(one => !closed.some(folder => one.path.startsWith(folder + "\\")))

    signal wanted(sources: var, ask: bool)
    signal failed(what: string)
    signal sure(title: string, accept: string, does: var)

    function read() {
        articles = feeds && visible ? feeds.articles(path, onlyUnread) : []
    }
    function choose(where: string, unreadOnly: bool) {
        path = where
        onlyUnread = unreadOnly
        read()
    }
    function tell(problem: string) {
        if (problem)
            failed(problem)
    }
    function show(id: string) {
        const found = feeds.article(id)
        article = found.title === undefined ? null : Object.assign({ id: id }, found)
        if (article)
            feeds.markRead([id])
    }
    /** Takes the torrents of the chosen articles; what has none opens its page. */
    function take(ids: var) {
        const found = ids.map(id => feeds.article(id))
        const torrents = found.filter(one => one.torrent).map(one => one.torrent)
        if (torrents.length > 0)
            wanted(torrents, true)
        else if (found.length === 1 && found[0].link)
            Qt.openUrlExternally(found[0].link)
        else
            failed(qsTr("There is no torrent in this article"))
        feeds.markRead(ids)
    }
    function readerHeight(): int { return Math.round(reader.SplitView.preferredHeight) }
    function askForRules() { rules.open() }

    onVisibleChanged: read()
    onFeedsChanged: read()
    Component.onCompleted: closed = memory.value("closedFeeds", [])
    onClosedChanged: memory.setValue("closedFeeds", closed)
    Connections {
        target: root.feeds
        function onArticlesChanged() { root.read() }
        function onPictured(id, text) { if (root.article?.id === id) root.article = Object.assign({}, root.article, { text: text, pictures: 0 }) }
    }

    ListView {
        id: side
        objectName: "feedList"
        anchors { left: parent.left; top: parent.top; bottom: buttons.top; margins: 8 }
        width: 190
        clip: true
        spacing: 2
        boundsBehavior: Flickable.StopAtBounds
        activeFocusOnTab: true
        currentIndex: root.onlyUnread ? 1 : root.path === "" ? 0 : root.lines.findIndex(one => one.path === root.path) + 2
        model: root.lines.length + 2
        ScrollBar.vertical: Bar {}
        function go(at: int) {
            if (at >= 0 && at < count)
                root.choose(at < 2 ? "" : root.lines[at - 2].path, at === 1)
        }
        Keys.onUpPressed: go(currentIndex - 1)
        Keys.onDownPressed: go(currentIndex + 1)
        Keys.onDeletePressed: feedMenu.remove()
        Keys.onPressed: event => {
            const one = currentIndex < 2 ? null : root.lines[currentIndex - 2]
            const shut = root.closed.includes(one?.path)
            if (Look.menuKey(event))
                feedMenu.openAt(currentItem)
            else if (event.key === Qt.Key_Home)
                go(0)
            else if (event.key === Qt.Key_End)
                go(count - 1)
            else if (event.key === Qt.Key_F2 && one)
                feedMenu.rename()
            else if (event.key === Look.forth && one?.folder)
                shut ? root.closed = root.closed.filter(path => path !== one.path) : go(currentIndex + 1)
            else if (event.key === Look.back && one?.folder && !shut)
                root.closed = root.closed.concat([one.path])
            else if (event.key === Look.back && one?.path.includes("\\"))
                root.choose(one.path.slice(0, one.path.lastIndexOf("\\")), false)
            else
                return
            event.accepted = true
        }
        delegate: AbstractButton {
            id: line
            required property int index
            readonly property var one: index < 2 ? null : root.lines[index - 2] ?? null
            readonly property bool chosen: ListView.isCurrentItem
            readonly property int unread: one ? one.unread : root.feeds?.unread ?? 0
            readonly property bool shut: root.closed.includes(one?.path)
            width: ListView.view.width
            height: Look.row + 2
            text: index === 0 ? qsTr("All feeds") : index === 1 ? qsTr("Unread") : one?.name ?? ""
            focusPolicy: Qt.NoFocus
            Accessible.role: Accessible.TreeItem
            onClicked: { side.forceActiveFocus(); side.go(index) }
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: { side.go(line.index); feedMenu.popup() } }
            background: Rectangle {
                radius: Look.radius
                color: line.chosen ? Look.marked : line.hovered ? Look.hover : "transparent"
                border { width: line.chosen && side.activeFocus && Look.keys ? 2 : 0; color: Look.accent }
            }
            contentItem: Item {
                AbstractButton {
                    id: fold
                    visible: line.one?.folder ?? false
                    anchors { left: parent.left; leftMargin: (line.one?.depth ?? 0) * 14 }
                    width: 16
                    height: parent.height
                    focusPolicy: Qt.NoFocus
                    Accessible.name: line.shut ? qsTr("Open") : qsTr("Close")
                    onClicked: root.closed = line.shut ? root.closed.filter(path => path !== line.one.path) : root.closed.concat([line.one.path])
                    contentItem: Item { Glyph { anchors.centerIn: parent; size: 10; name: line.shut ? "chevron-right" : "chevron" } }
                }
                Glyph {
                    id: sign
                    anchors { left: parent.left; leftMargin: 16 + (line.one?.depth ?? 0) * 14; verticalCenter: parent.verticalCenter }
                    visible: !icon.visible
                    size: 16
                    name: line.one?.folder ? "directory" : line.one?.wrong ? "error" : line.one?.loading ? "force-recheck" : "rss"
                    color: line.one?.wrong ? Look.states[7] : Look.text
                }
                Image {
                    id: icon
                    anchors.fill: sign
                    visible: !!line.one?.icon && !line.one.wrong && !line.one.loading && status === Image.Ready
                    source: line.one?.icon ?? ""
                    sourceSize: Qt.size(32, 32)
                }
                Text {
                    anchors { left: sign.right; leftMargin: 8; right: count.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                    text: line.text
                    textFormat: Text.PlainText
                    color: Look.text
                    font { pixelSize: Look.textSize; weight: line.unread > 0 ? Font.DemiBold : Font.Normal }
                    horizontalAlignment: Text.AlignLeft
                    elide: Text.ElideRight
                }
                Text { textFormat: Text.PlainText; id: count; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: line.unread || ""; color: Look.dim; font.pixelSize: Look.textSize - 1 }
            }
        }
    }
    Row {
        id: buttons
        anchors { left: parent.left; bottom: parent.bottom; margins: 8 }
        spacing: 2
        ToolAction { glyph: "list-add"; text: qsTr("New feed"); onClicked: editing.ask(null) }
        ToolAction { glyph: "directory"; text: qsTr("New folder"); onClicked: naming.ask("", qsTr("New folder"), name => root.feeds.addFolder((root.folder ? root.folder + "\\" : "") + name)) }
        ToolAction { glyph: "force-recheck"; text: qsTr("Fetch all"); onClicked: root.feeds.refresh("") }
        ToolAction { objectName: "rulesButton"; glyph: "settings"; text: qsTr("Rules for downloading…"); onClicked: rules.open() }
    }

    Rectangle {
        anchors { left: side.right; leftMargin: 8; right: parent.right; top: parent.top; topMargin: 8; bottom: parent.bottom }
        color: Look.line
        topLeftRadius: Look.mac ? 0 : Look.radius + 4
        SplitView {
            anchors { fill: parent; leftMargin: 1; topMargin: 1 }
            orientation: Qt.Vertical
            handle: LookHandle { panel: reader; least: 100 }
            Rectangle {
                SplitView.fillHeight: true
                SplitView.minimumHeight: 120
                color: Look.list
                InfoTable {
                    id: table
                    objectName: "articles"
                    anchors.fill: parent
                    columns: [{ title: qsTr("Title"), width: Math.max(260, width - 340) }, { title: qsTr("Date"), width: 150, numeric: true }, { title: qsTr("Feed"), width: 160 }]
                    by: 1
                    descending: true
                    lines: {
                        const words = root.filter.toLowerCase().split(/\s+/)
                        return root.articles.filter(one => words.every(word => one.cells[0].toLowerCase().includes(word)))
                    }
                    empty: (root.feeds?.items.length ?? 0) === 0 ? qsTr("Add the address of a feed with +") : qsTr("No articles")
                    onCurrentChanged: if (current >= 0 && chosen.length === 1) root.show(chosen[0])
                    onChosenChanged: if (chosen.length === 1) root.show(chosen[0])
                    onOpened: id => root.take([id])
                    onMenuWanted: if (chosen.length > 0) articleMenu.openAt(table.markOfCurrent)
                }
            }
            Rectangle {
                id: reader
                visible: !!root.article
                SplitView.preferredHeight: root.memory.value("articleHeight", 230)
                SplitView.minimumHeight: 100
                color: Look.window
                Item {
                    id: top
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
                    height: Math.max(Look.control + 14, title.height + written.height + 11)
                    Text { id: title; anchors { left: parent.left; right: does.left; rightMargin: 10 } text: root.article?.title ?? ""; horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText; color: Look.text; font { pixelSize: Look.textSize + 1; weight: Font.DemiBold } wrapMode: Text.Wrap; maximumLineCount: 3; elide: Text.ElideRight }
                    Text { id: written; anchors { left: parent.left; right: does.left; rightMargin: 10; top: title.bottom; topMargin: 3 } wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight; text: [root.article?.date, root.article?.author].filter(one => one).join("  ·  "); horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText; color: Look.dim; font.pixelSize: Look.textSize - 1 }
                    Row {
                        id: does
                        anchors.right: parent.right
                        spacing: 8
                        LookButton { visible: (root.article?.pictures ?? 0) > 0; text: qsTr("Show pictures"); onClicked: root.feeds.askForPictures(root.article.id) }
                        LookButton { visible: !!root.article?.link; text: qsTr("Open the page"); onClicked: Qt.openUrlExternally(root.article.link) }
                        LookButton { objectName: "takeArticle"; main: true; visible: !!root.article?.torrent; text: qsTr("Download"); onClicked: root.take([root.article.id]) }
                    }
                }
                Flickable {
                    id: page
                    anchors { left: parent.left; right: parent.right; top: top.bottom; bottom: parent.bottom; leftMargin: 12 }
                    contentHeight: words.height + 12
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: Bar {}
                    activeFocusOnTab: contentHeight > height || links.all.length > 0 || activeFocus
                    Keys.onPressed: event => {
                        if (Look.menuKey(event) || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                            links.openAt(top)
                        else
                            Look.scroll(page, event)
                    }
                    Rectangle { parent: page; z: 2; anchors.fill: parent; visible: page.activeFocus && Look.keys; color: "transparent"; radius: Look.radius; border { width: 2; color: Look.accent } }
                    // Links in the text are for the mouse; this menu has them for the keyboard.
                    LookMenu {
                        id: links
                        objectName: "articleLinks"
                        readonly property var all: {
                            const found = []
                            const plain = text => text.replace(/<[^>]*>/g, "").replace(/&amp;/g, "&").trim();
                            (root.article?.text ?? "").replace(/<a\s[^>]*href="([^"]+)"[^>]*>([^]*?)<\/a>/gi, (whole, to, text) => found.push({ to: plain(to), text: plain(text) || to }))
                            return found
                        }
                        Repeater {
                            model: links.all
                            LookMenuItem { required property var modelData; text: modelData.text; onTriggered: words.linkActivated(modelData.to) }
                        }
                    }
                    TextEdit {
                        id: words
                        anchors.left: parent.left
                        objectName: "articleText"
                        width: page.width - 24
                        readOnly: true
                        selectByMouse: true
                        text: "<style>a { color: %1 }</style>".arg(Look.accent) + (root.article?.text ?? "")
                        textFormat: TextEdit.RichText
                        wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                        color: Look.text
                        selectionColor: Look.accent
                        selectedTextColor: Look.accentInk
                        font.pixelSize: Look.textSize
                        onLinkActivated: link => { if (/^https?:/i.test(link)) Qt.openUrlExternally(link); else if (/^magnet:/i.test(link)) root.wanted([link], true) }
                        HoverHandler { cursorShape: words.hoveredLink ? Qt.PointingHandCursor : Qt.IBeamCursor }
                    }
                }
            }
        }
    }

    LookMenu {
        id: articleMenu
        objectName: "articleMenu"
        LookMenuItem { text: qsTr("Download"); onTriggered: root.take(table.chosen) }
        LookMenuItem { text: qsTr("Open the page"); onTriggered: table.chosen.map(id => root.feeds.article(id).link).filter(one => one).forEach(one => Qt.openUrlExternally(one)) }
        LookMenuItem { text: qsTr("Mark as read"); onTriggered: root.feeds.markRead(table.chosen) }
    }
    LookMenu {
        id: feedMenu
        objectName: "feedMenu"
        function remove() {
            if (root.item)
                root.sure(root.item.folder ? qsTr("Remove the folder “%1” and all feeds in it?").arg(root.item.name) : qsTr("Remove the feed “%1”?").arg(root.item.name), qsTr("Remove"), () => { const gone = root.path; root.choose("", false); root.feeds.remove(gone) })
        }
        LookMenuItem { text: qsTr("Fetch now"); onTriggered: root.feeds.refresh(root.path) }
        LookMenuItem { text: qsTr("Mark all as read"); onTriggered: root.feeds.markAllRead(root.path) }
        LookSeparator {}
        LookMenuItem { text: qsTr("New feed…"); onTriggered: editing.ask(null) }
        LookMenuItem { visible: !!root.item && !root.item.folder; text: qsTr("Address and pace…"); onTriggered: editing.ask(root.item) }
        LookMenuItem { visible: !!root.item && !root.item.folder; text: qsTr("Copy the address"); onTriggered: root.engine.copyText(root.item.url) }
        function rename() { renameItem.triggered() }
        LookMenuItem {
            id: renameItem
            visible: !!root.item
            text: qsTr("Rename…")
            onTriggered: {
                const [old, above] = [root.path, root.path.split("\\").slice(0, -1).join("\\")]
                naming.ask(root.item.name, qsTr("Rename"), name => {
                    const next = (above ? above + "\\" : "") + name
                    const problem = root.feeds.move(old, next)
                    if (!problem)
                        root.path = next
                    return problem
                })
            }
        }
        LookMenu {
            id: moveMenu
            title: qsTr("Move into")
            enabled: !!root.item
            LookMenuItem { text: qsTr("the top"); onTriggered: moveMenu.move("") }
            Repeater {
                model: (root.feeds?.items ?? []).filter(one => one.folder && one.path !== root.path && !one.path.startsWith(root.path + "\\"))
                LookMenuItem { required property var modelData; text: modelData.path.split("\\").join(" / "); onTriggered: moveMenu.move(modelData.path) }
            }
            function move(folder: string) {
                const next = (folder ? folder + "\\" : "") + root.item.name
                const problem = root.feeds.move(root.path, next)
                root.tell(problem)
                if (!problem)
                    root.path = next
            }
        }
        LookMenuItem { visible: !!root.item; text: qsTr("Remove…"); onTriggered: feedMenu.remove() }
    }

    LookDialog {
        id: naming
        objectName: "feedName"
        property var does
        function ask(now: string, what: string, action: var) {
            title = what
            label.text = now
            does = action
            open()
            label.selectAll()
            label.forceActiveFocus()
        }
        accept: qsTr("Save")
        ready: !!label.text.trim() && !label.text.includes("\\")
        check: () => does(label.text.trim())
        LookField { id: label; objectName: "feedLabel"; width: parent.width; spoken: qsTr("Name"); Keys.onReturnPressed: if (naming.ready) naming.accept_() }
    }
    LookDialog {
        id: editing
        objectName: "feedDialog"
        property var old: null
        function ask(item: var) {
            old = item
            address.text = item?.url ?? ""
            pace.text = item?.minutes || ""
            open()
            address.field.forceActiveFocus()
        }
        title: old ? old.name : qsTr("New feed")
        accept: old ? qsTr("Save") : qsTr("Add")
        width: 520
        ready: !!address.text.trim() && (pace.text === "" || Number(pace.text) >= 0)
        check: () => old ? root.feeds.setFeed(old.path, address.text.trim(), Number(pace.text)) : root.feeds.addFeed(address.text.trim(), root.folder, Number(pace.text))
        NameLine { id: address; name: qsTr("Address"); field.objectName: "feedAddress"; placeholderText: "https://…/rss.xml" }
        SettingsLine { id: pace; name: qsTr("Fetch every"); hint: qsTr("minutes; empty means as in the settings") }
    }
    RulesWindow { id: rules; objectName: "rulesWindow"; engine: root.engine; onFailed: what => root.failed(what); onSure: (title, accept, does) => root.sure(title, accept, does) }
}
