import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    LayoutMirroring.enabled: Look.mirrored
    LayoutMirroring.childrenInherit: true

    required property Engine engine
    required property Memory memory
    property string look
    property string scheme
    /** The system draws the ground of the window itself. */
    property bool backdrop: false
    /** There is an icon beside the clock to bring a hidden window back with. */
    property bool canHide: false
    /** It came with the computer, so nobody waits for a window. */
    property bool hidden: false
    required property Desktop desktop
    /** Is there a place for icons beside the clock at all? */
    property bool trayThere: false
    /** The program ends, so closing must not hide. */
    property bool leaving: false

    /** torrents, feeds or search */
    property string view: "torrents"
    function tell(what: string) { problem.texts = problem.texts.concat([what]) }
    /** From feeds and searches. */
    function takeFrom(sources: var, ask: bool) {
        if (ask)
            take(sources)
        else
            sources.forEach(one => engine.adding.add(one))
    }

    function askToAdd() { adding.open() }
    function askForFiles() { files.open() }
    function askForSettings() { settings.open() }

    /** New torrents, from wherever: asks how to add them, unless somebody does not want to be asked. */
    function take(sources: var) { takeWith(sources, {}) }
    /** options are those of the command line; nothing that is typed, pasted or dropped can set them. */
    function takeWith(sources: var, given: var) {
        const all = Array.from(sources).map(one => String(one).trim()).filter(one => one)
        if (all.length === 0)
            return
        if (engine.locked) {
            held = held.concat([{ sources: all, options: given }])
            return
        }
        const options = Object.assign({}, given)
        const asks = options.ask ?? memory.value("askOptions", true)
        delete options.ask
        if (asks)
            fresh.ask(all, options)
        else
            all.forEach(one => engine.adding.add(one, options))
    }
    /** Came while the window was locked. */
    property var held: []
    Connections {
        target: window.engine.adding
        function onAlreadyHere(name) { question.ask("", qsTr("“%1” is here already. Add the trackers of the new source to it?").arg(name), qsTr("Add trackers"), () => window.engine.adding.mergeTrackers()) }
        function onMoreInside(id, name, count) { question.ask("", qsTr("“%1” holds %2 torrent file(s). Add them too?").arg(name).arg(count), qsTr("Add"), () => window.engine.adding.addInside(id)) }
    }
    Connections {
        target: window.engine
        function onLockedChanged() {
            if (!window.engine.locked) {
                const waiting = window.held
                window.held = []
                waiting.forEach(one => window.takeWith(one.sources, one.options))
            }
        }
        function onAllDone(action) {
            if (window.memory.value("askDone", true)) {
                window.show()
                window.raise()
                finishing.ask(action)
            } else {
                window.finishWith(action)
            }
        }
    }
    function finishWith(action: string) {
        engine.finishWith(action)
        // Before the computer goes off all has to be written, so the engine does it last.
        if (["exit", "shutdown", "reboot"].includes(action))
            quit()
    }
    function lockNow() {
        if (!engine.hasPassword()) {
            password.open()
            return
        }
        engine.lock()
        if (canHide)
            hide()
    }

    /** What is set for the window itself; bindings follow it. */
    function kept(name: string, usual: var): var {
        return memory.revision >= 0 ? memory.value(name, usual) : usual
    }
    /** A question with a yes. "never" is the setting that keeps it from being asked again. */
    function askFirst(setting: string, title: string, accept: string, does: var) {
        if (setting && !memory.value(setting, true))
            does()
        else
            question.ask(setting, title, accept, does)
    }
    function removeSelected() {
        if (memory.value("askRemove", true))
            sure.open()
        else
            engine.list.removeSelected(false)
    }
    function doubleClicked() {
        const finished = [1, 2].includes(engine.list.selection.currentRow >= 0 ? engine.list.torrents.stateOf(engine.list.selection.currentRow) : -1)
        const action = finished ? memory.value("clickFinished", 2) : memory.value("clickUnfinished", 0)
        if (action === 0)
            engine.list.torrents.stateOf(engine.list.selection.currentRow) === 3 || engine.list.torrents.stateOf(engine.list.selection.currentRow) === 2 ? engine.list.startSelected() : engine.list.stopSelected()
        else if (action === 1)
            engine.list.openContent()
        else if (action === 2)
            engine.list.openFolder()
        else if (action === 3)
            limiting.open()
    }
    /** Ends the program, whatever closing the window means. */
    function quit() {
        remember()
        leaving = true
        Qt.quit()
    }
    function askToQuit() {
        const active = engine.list.counts[6] ?? 0
        if (active > 0 && memory.value("askQuit", true)) {
            show()
            raise()
            question.ask("askQuit", qsTr("End now? %1 torrent(s) are active.").arg(active), qsTr("End"), quit)
        } else {
            quit()
        }
    }

    /** Keeps how the window looks for the next start. */
    function remember() {
        memory.setValue("table", table.layout())
        memory.setValue("details", { page: details.page, height: Math.round(details.SplitView.preferredHeight), period: details.speedPeriod, shown: Array.from(details.speedShown) })
        memory.setValue("articleHeight", news.readerHeight())
        if (visibility === Window.Windowed)
            memory.setValue("place", { x: x, y: y, width: width, height: height, maximized: false, scale: scale })
        else if (visibility === Window.Maximized)
            memory.setValue("place", Object.assign({}, memory.value("place", {}), { maximized: true }))
    }
    /** The size of everything this start has; another one in the settings is for the next. */
    property int scale: 100
    function restore() {
        scale = memory.value("scale", 100)
        table.setLayout(memory.value("table"))
        const kept = memory.value("details")
        // Version 0.1 kept two heights, of which this one was for most pages.
        const tall = kept?.height ?? kept?.heights?.files
        if (tall > 0)
            details.firstHeight = tall
        if (kept?.period > 0 && kept.shown?.length !== undefined) {
            details.speedPeriod = kept.period
            details.speedShown = Array.from(kept.shown)
        }
        details.page = kept?.page ?? details.page
        const place = memory.value("place")
        if (place?.width >= minimumWidth && place.height >= minimumHeight) {
            width = place.width
            height = place.height
            // The screen it was on may be gone; enough of the title has to be there to take hold of it.
            if (Application.screens.some(one => place.x + place.width / 2 > one.virtualX && place.x + place.width / 2 < one.virtualX + one.width && place.y >= one.virtualY && place.y < one.virtualY + one.height - 60)) {
                x = place.x
                y = place.y
            }
        }
        if ((place?.scale ?? 100) !== scale && Screen.desktopAvailableWidth > 0) { // everything is larger now, but not the screen
            width = Math.max(minimumWidth, Math.min(width, Screen.desktopAvailableWidth))
            height = Math.max(minimumHeight, Math.min(height, Screen.desktopAvailableHeight - 40))
        }
        const startAs = memory.value("startAs", 0)
        if ((startAs === 2 || hidden) && memory.value("tray", true) && trayThere)
            return // the icon brings it back
        if (startAs === 1)
            showMinimized()
        else if (place?.maximized)
            showMaximized()
        else
            show()
    }

    onClosing: close => {
        remember()
        if (leaving)
            return
        if (canHide && memory.value("closeToTray", true)) {
            close.accepted = false
            hide()
        } else {
            close.accepted = false
            askToQuit()
        }
    }
    onVisibilityChanged: {
        if (window.visibility === Window.Minimized && canHide && !leaving && memory.value("minimizeToTray", false))
            hide()
    }

    width: 1180
    height: 720
    minimumWidth: 640
    minimumHeight: 400
    visible: false // until it stands where it stood
    title: kept("titleSpeed", false) ? qsTr("↓ %1  ↑ %2 – Torrents").arg(engine.list.down).arg(engine.list.up) : qsTr("Torrents")
    color: backdrop && Look.name === "fluent" ? "transparent" : Look.window

    Binding { target: window.engine.list.torrents; property: "bits"; value: window.kept("bits", false) }
    Binding { target: Rate; property: "bits"; value: window.kept("bits", false) }
    Binding { target: window.engine.list.torrents; property: "hideZero"; value: window.kept("hideZero", 0) }

    Component.onCompleted: {
        Look.wantedName = look
        Look.wantedScheme = Qt.binding(() => scheme || kept("scheme", ""))
        restore()
        table.forceActiveFocus()
    }

    // Where somebody was before a menu or another window came over it: there the focus goes back to.
    property Item place
    onActiveFocusItemChanged: {
        let over = activeFocusItem
        while (over && over !== contentItem)
            over = over.parent
        if (over && activeFocusItem !== contentItem)
            place = activeFocusItem
    }
    function settle() {
        if (place?.visible && place.enabled)
            place.forceActiveFocus(Qt.PopupFocusReason)
        else if (view === "torrents")
            table.forceActiveFocus()
    }
    Shortcut { sequences: [StandardKey.Find]; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequences: [StandardKey.Open]; enabled: window.engine.ready; onActivated: files.open() }
    Shortcut { sequences: ["Ctrl+Shift+O", StandardKey.New]; enabled: window.engine.ready; onActivated: adding.open() }
    Shortcut { sequence: "Ctrl+Shift+P"; onActivated: window.engine.paused = !window.engine.paused }
    Shortcut { sequences: [StandardKey.Quit, "Ctrl+Q"]; onActivated: window.askToQuit() }
    Shortcut { sequence: "Alt+1"; onActivated: window.view = "torrents" }
    Shortcut { sequence: "Alt+2"; enabled: window.engine.ready && window.kept("showFeeds", true); onActivated: window.view = "feeds" }
    Shortcut { sequence: "Alt+3"; enabled: window.engine.ready && window.kept("showSearch", true); onActivated: window.view = "search" }
    Shortcut { sequence: "Escape"; enabled: problem.visible; onActivated: problem.next() }
    Shortcut { sequence: "F1"; onActivated: keys.open() }
    Shortcut { sequence: "Ctrl+L"; onActivated: window.lockNow() }
    Shortcut { sequence: "F2"; enabled: table.activeFocus && window.engine.list.selection.count === 1; onActivated: actions.asked("rename") }
    Shortcut { sequences: [StandardKey.Preferences, "Ctrl+,"]; enabled: window.engine.ready; onActivated: settings.open() }
    Shortcut { sequences: [StandardKey.Delete]; enabled: table.activeFocus && window.engine.list.selection.count > 0; onActivated: window.removeSelected() }

    RowLayout {
        id: tools
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
        spacing: 2

        ToolAction { glyph: "list-add"; text: qsTr("Add"); enabled: window.engine.ready; onClicked: adding.open() }
        ToolAction { opacity: window.view === "torrents" ? enabled ? 1 : 0.38 : 0; focusPolicy: window.view === "torrents" ? Qt.TabFocus : Qt.NoFocus; glyph: "list-remove"; text: qsTr("Remove"); enabled: window.view === "torrents" && window.engine.list.selection.count > 0; onClicked: window.removeSelected() }
        Rectangle { opacity: window.view === "torrents" ? 1 : 0; implicitWidth: 1; implicitHeight: 20; color: Look.line; Layout.leftMargin: 6; Layout.rightMargin: 6 }
        ToolAction { opacity: window.view === "torrents" ? enabled ? 1 : 0.38 : 0; focusPolicy: window.view === "torrents" ? Qt.TabFocus : Qt.NoFocus; glyph: "torrent-start"; text: qsTr("Start"); enabled: window.view === "torrents" && window.engine.list.selection.count > 0; onClicked: window.engine.list.startSelected() }
        ToolAction { opacity: window.view === "torrents" ? enabled ? 1 : 0.38 : 0; focusPolicy: window.view === "torrents" ? Qt.TabFocus : Qt.NoFocus; glyph: "torrent-stop"; text: qsTr("Stop"); enabled: window.view === "torrents" && window.engine.list.selection.count > 0; onClicked: window.engine.list.stopSelected() }
        Item { Layout.fillWidth: true }
        component ViewTab: LookTab {
            id: tab
            required property string name
            property int count: 0
            implicitWidth: label.implicitWidth + 26
            implicitHeight: Look.control
            enabled: window.engine.ready
            checked: window.view === name
            onClicked: window.view = name
            contentItem: Text { textFormat: Text.PlainText; id: label; text: tab.text + (tab.count > 0 ? "  " + tab.count : ""); color: tab.checked ? Look.text : Look.dim; font.pixelSize: Look.textSize; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter }
        }
        ViewTab { visible: window.kept("showFeeds", true) || window.kept("showSearch", true); name: "torrents"; objectName: "viewTorrents"; text: qsTr("Torrents") }
        ViewTab { visible: window.kept("showFeeds", true); name: "feeds"; objectName: "viewFeeds"; text: qsTr("RSS"); count: window.engine.feeds?.unread ?? 0 }
        ViewTab { visible: window.kept("showSearch", true); name: "search"; objectName: "viewSearch"; text: qsTr("Find") }
        Item { Layout.fillWidth: true }
        SearchBox {
            id: search
            objectName: "search"
            placeholderText: qsTr("Search")
            Layout.fillWidth: true // gets narrow before the buttons beside it would leave a small window
            Layout.minimumWidth: 90
            Layout.preferredWidth: 240
            Layout.maximumWidth: 240
            enabled: window.view !== "search"
            opacity: enabled ? 1 : 0 // keeps the tabs in their place
            onTextChanged: {
                if (window.view === "feeds")
                    news.filter = text
                else if (window.view === "torrents")
                    window.engine.list.torrents.search = text
            }
        }
        ToolAction { glyph: "settings"; text: qsTr("Settings"); enabled: window.engine.ready; onClicked: settings.open(); Layout.leftMargin: 4 }
        ToolAction { id: moreTool; objectName: "more"; glyph: "more"; text: qsTr("More"); onClicked: more.popup(this, Look.mirrored ? 0 : width - more.width, height + 4) }
    }

    LookMenu {
        id: more
        objectName: "moreMenu"
        LookMenuItem { text: qsTr("Make a torrent…"); enabled: window.engine.ready; onTriggered: making.open() }
        LookMenuItem { text: qsTr("Watched folders…"); enabled: window.engine.ready; onTriggered: watching.open() }
        LookMenuItem { text: qsTr("Take over from qBittorrent…"); enabled: window.engine.ready; onTriggered: takingOver.open() }
        LookSeparator {}
        LookMenuItem { text: qsTr("Log…"); onTriggered: journal.open() }
        LookMenuItem { text: qsTr("Statistics…"); enabled: window.engine.ready; onTriggered: statistics.open() }
        LookSeparator {}
        LookMenuItem { text: qsTr("Lock the window"); onTriggered: window.lockNow() }
        LookMenuItem { text: qsTr("Password of the window…"); onTriggered: password.open() }
        LookSeparator {}
        LookMenuItem { text: qsTr("Keyboard…"); onTriggered: keys.open() }
        LookMenuItem { text: qsTr("About the program…"); onTriggered: program.open() }
        LookMenuItem { text: qsTr("End the program"); onTriggered: window.askToQuit() }
    }

    KeysWindow { id: keys; objectName: "keysWindow" }

    // Each view has a filter of its own.
    onViewChanged: {
        search.text = view === "feeds" ? news.filter : view === "torrents" ? engine.list.torrents.search : ""
        if (view === "torrents")
            table.forceActiveFocus()
    }
    FeedsView {
        id: news
        objectName: "feedsView"
        engine: window.engine
        memory: window.memory
        visible: window.view === "feeds"
        anchors { left: parent.left; right: parent.right; top: tools.bottom; bottom: status.top }
        onWanted: (sources, ask) => window.takeFrom(sources, ask)
        onFailed: what => window.tell(what)
        onSure: (title, accept, does) => question.ask("", title, accept, does)
    }
    FindView {
        id: finding
        objectName: "findView"
        engine: window.engine
        memory: window.memory
        visible: window.view === "search"
        anchors { left: parent.left; right: parent.right; top: tools.bottom; bottom: status.top }
        onWanted: (sources, ask) => window.takeFrom(sources, ask)
        onFailed: what => window.tell(what)
        onTold: what => window.tell(what)
    }

    Filters {
        id: filters
        visible: window.view === "torrents" && shown
        objectName: "filters"
        engine: window.engine
        anchors { left: parent.left; top: tools.bottom; bottom: status.top; margins: 8 }
        width: shown ? 190 : 0
        readonly property bool shown: window.kept("showFilters", true)
        hideEmpty: window.kept("hideEmpty", false)
        onWanted: (what, name) => what === "removeCategory" ? window.askFirst("askTagRemoval", qsTr("Remove the category “%1”? Its torrents stay.").arg(name), qsTr("Remove"), () => window.engine.list.removeCategory(name))
            : what === "removeTag" ? window.askFirst("askTagRemoval", qsTr("Remove the tag “%1”? Its torrents stay.").arg(name), qsTr("Remove"), () => window.engine.list.removeTag(name))
            : what === "tag" ? naming.ask(what, name, false) : grouping.ask(what === "editCategory" ? name : "", false, what === "subcategory" ? name : "")
    }

    Rectangle {
        id: card
        visible: window.view === "torrents"
        anchors { left: filters.right; leftMargin: 8; right: parent.right; top: tools.bottom; topMargin: 8; bottom: status.top }
        color: Look.line
        topLeftRadius: Look.mac ? 0 : Look.radius + 4

        SplitView {
            anchors { fill: parent; leftMargin: 1; topMargin: 1 }
            orientation: Qt.Vertical
            handle: LookHandle { objectName: "detailsHandle"; panel: details }

            TorrentTable {
                id: table
                objectName: "torrents"
                engine: window.engine
                SplitView.fillHeight: true
                SplitView.minimumHeight: 120
                stripes: window.kept("stripes", true)
                colourful: window.kept("stateColours", true)
                onMenuWanted: actions.openAt(table.markOfCurrent)
                onCarried: place => filters.over = place ? filters.lineAt(filters.mapFromItem(table, place.x, place.y)) : -1
                onDropped: filters.drop()
                target: filters.over >= 0
                onDoubleClicked: window.doubleClicked()
            }
            Details {
                id: details
                objectName: "details"
                engine: window.engine
                visible: window.engine.list.selection.count > 0
                SplitView.preferredHeight: firstHeight
                SplitView.minimumHeight: 80
            }
        }
    }

    Item {
        id: status
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: 30

        Rectangle { width: parent.width; height: 1; color: Look.line }
        Text {
            textFormat: Text.PlainText
            anchors { left: parent.left; leftMargin: 20; right: facts.left; rightMargin: 10; verticalCenter: parent.verticalCenter }
            elide: Text.ElideRight
            id: about
            /** With the size of what is selected, or else of all that is shown, when there is room for it. */
            function told(sizes: bool): string {
                const list = window.engine.list, selected = list.selection.count, shown = list.torrents.shown
                const counted = (count, which) => sizes && count > 0 && which === selected > 0 ? count + " (" + list.sizeOf(which) + ")" : String(count)
                return (window.engine.paused ? qsTr("Everything is paused") + "  ·  " : "") + qsTr("%1 shown, %2 selected").arg(counted(shown, false)).arg(counted(selected, true))
            }
            // Read again with every update, as the speeds are.
            TextMetrics { id: full; font: about.font; text: window.engine.list.down, window.engine.list.selection.revision, about.told(true) }
            text: full.advanceWidth + 2 <= width ? full.text : told(false)
            objectName: "statusText"
            color: Look.dim
            font.pixelSize: Look.textSize - 1
        }
        Row {
            id: facts
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 6
            component Fact: Text { anchors.verticalCenter: parent?.verticalCenter; leftPadding: Look.mirrored ? 10 : 0; rightPadding: Look.mirrored ? 0 : 10; color: Look.dim; font.pixelSize: Look.textSize - 1; textFormat: Text.PlainText }
            Fact {
                objectName: "connection"
                readonly property var now: window.engine.list.down, window.engine.connection()
                visible: window.engine.ready
                text: [now.state === 0 ? qsTr("Not connected") : now.state === 1 ? qsTr("Not reachable from outside") : "", now.nodes >= 0 ? qsTr("DHT: %1").arg(now.nodes) : "", status.width > 860 ? qsTr("Connections: %1").arg(now.peers) : ""].filter(one => one).join("  ·  ")
            }
            // Read again with every update, as the speeds are.
            Fact { visible: status.width > 940 && window.kept("ownAddress", false) && !!text; text: window.engine.list.down, window.engine.ownAddress() }
            Fact { visible: status.width > 780 && window.kept("freeSpace", false) && !!free; readonly property string free: window.engine.list.down, window.engine.freeSpace(); text: qsTr("%1 free").arg(free) }
            ToolAction {
                objectName: "slow"
                anchors.verticalCenter: parent.verticalCenter
                height: 26
                glyph: "speed-limit"
                enabled: window.engine.ready
                checked: window.engine.slow
                text: window.engine.slow ? qsTr("The other speed limits are on") : qsTr("Use the other speed limits")
                onClicked: window.engine.slow = !window.engine.slow
            }
            Item { width: 6; height: 1 }
            Glyph { anchors.verticalCenter: parent.verticalCenter; name: "downloading"; color: Look.states[0] }
            Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter; text: window.engine.list.down; color: Look.text; font.pixelSize: Look.textSize - 1; width: 90 }
            Glyph { anchors.verticalCenter: parent.verticalCenter; name: "upload"; color: Look.states[1] }
            Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter; text: window.engine.list.up; color: Look.text; font.pixelSize: Look.textSize - 1; width: 80 }
        }
    }

    TorrentMenu {
        id: actions
        objectName: "torrentMenu"
        engine: window.engine
        onAsked: what => {
            if (what === "remove")
                window.removeSelected()
            else if (what === "recheck")
                window.askFirst("askRecheck", qsTr("Check the files of %1 torrent(s) again?").arg(window.engine.list.selection.count), qsTr("Check"), () => window.engine.list.act(TorrentList.Recheck))
            else if (what === "move")
                moving.open()
            else if (what === "export")
                exporting.open()
            else if (what === "limits")
                limiting.open()
            else if (what === "category")
                grouping.ask("", true, "")
            else
                naming.ask(what, what === "rename" ? window.engine.list.torrents.text(window.engine.list.selection.currentRow, 0) : "", true)
        }
    }

    NameDialog {
        id: naming
        objectName: "naming"
        engine: window.engine
        onClosed: window.settle()
    }
    FolderDialog {
        id: moving
        title: qsTr("Move the files to")
        onAccepted: window.engine.list.moveTo(Paths.local(selectedFolder))
    }
    FolderDialog {
        id: exporting
        title: qsTr("Save torrent files in")
        onAccepted: window.engine.list.exportTo(Paths.local(selectedFolder))
    }

    LookDialog {
        id: adding
        objectName: "adding"
        title: qsTr("Add torrents")
        accept: qsTr("Add")
        ready: source.text.trim().length > 0
        onOpened: source.start()
        onClosed: window.settle()
        onAccepted: {
            // A link to a line, so several can be pasted at once.
            window.take(source.text.split("\n"))
            source.text = ""
        }

        LookArea {
            id: source
            objectName: "source"
            width: parent.width
            height: 84
            placeholderText: qsTr("Magnet links, hashes or addresses, one on a line")
            area.KeyNavigation.tab: choosing
            area.Keys.onReturnPressed: event => {
                if (event.modifiers & Qt.ShiftModifier || !adding.ready)
                    event.accepted = false
                else
                    adding.accept_()
            }
        }
        LookCheck {
            id: choosing
            objectName: "choosing"
            text: qsTr("Ask for folder, files and more before adding")
            checked: window.memory.value("askOptions", true)
            onToggled: window.memory.setValue("askOptions", checked)
        }
        LookButton {
            id: choose
            text: qsTr("Open torrent files…")
            onClicked: files.open()
        }
    }

    Settings {
        id: settings
        objectName: "settings"
        engine: window.engine
        memory: window.memory
        desktop: window.desktop
        onClosed: window.settle()
    }

    AddWindow {
        id: fresh
        objectName: "addWindow"
        engine: window.engine
        memory: window.memory
        onFailed: what => problem.texts = problem.texts.concat([what])
        onClosed: window.settle()
    }
    LimitsWindow { id: limiting; objectName: "limitsWindow"; engine: window.engine; onClosed: window.settle() }
    CategoryDialog { id: grouping; objectName: "categoryDialog"; engine: window.engine; onClosed: window.settle() }
    MakeWindow { id: making; objectName: "makeWindow"; engine: window.engine; onClosed: window.settle() }
    Journal { id: journal; objectName: "journal"; engine: window.engine; onClosed: window.settle() }
    TakeOverWindow { id: takingOver; objectName: "takingOver"; engine: window.engine; onClosed: window.settle(); onAgain: { window.desktop.startAgain(); window.quit() } }
    Statistics { id: statistics; objectName: "statistics"; engine: window.engine; onClosed: window.settle() }
    Program { id: program; objectName: "program"; engine: window.engine; onClosed: window.settle() }
    Finishing { id: finishing; objectName: "finishing"; onAgreed: action => window.finishWith(action) }
    Lock { engine: window.engine; onWantsToQuit: window.askToQuit() }
    LookDialog {
        id: password
        objectName: "password"
        title: qsTr("Password of the window")
        accept: first.text ? qsTr("Save") : qsTr("Remove the password")
        ready: first.text === again.text && (!!first.text || window.engine.hasPassword())
        onAboutToShow: first.text = again.text = ""
        onOpened: first.field.forceActiveFocus()
        onAccepted: { window.engine.setPassword(first.text); first.text = again.text = "" }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; color: Look.dim; font.pixelSize: Look.textSize - 1; text: qsTr("It keeps others from this window only. Files and settings are not hidden by it.") }
        NameLine { id: first; name: qsTr("New password"); field.objectName: "newPassword"; field.echoMode: TextInput.Password }
        NameLine { id: again; name: qsTr("Once more"); field.objectName: "newPasswordAgain"; field.echoMode: TextInput.Password }
    }
    WatchWindow { id: watching; objectName: "watchWindow"; engine: window.engine; onClosed: window.settle() }

    FileDialog {
        id: files
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Torrent files (*.torrent)"), qsTr("All files (*)")]
        onAccepted: {
            adding.close()
            window.take(selectedFiles.map(one => Paths.local(one)))
        }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onEntered: drag => drag.accepted = window.engine.ready && (drag.hasUrls || drag.hasText)
        onDropped: drop => {
            window.take(drop.hasUrls ? drop.urls.map(one => String(one).startsWith("file:") ? Paths.local(one) : one) : drop.text.split("\n"))
        }
        Rectangle {
            anchors { fill: parent; margins: 6 }
            visible: drop.containsDrag
            radius: Look.radius + 6
            color: Look.tint(Look.accent, 0.12)
            border { width: 2; color: Look.accent }
        }
    }

    LookDialog {
        id: sure
        objectName: "sure"
        title: qsTr("Remove %1 torrent(s) from the list?").arg(window.engine.list.selection.count)
        accept: qsTr("Remove")
        onAboutToShow: withFiles.checked = false
        onClosed: window.settle()
        onAccepted: window.engine.list.removeSelected(withFiles.checked)

        LookCheck {
            id: withFiles
            objectName: "withFiles"
            text: qsTr("Delete the downloaded files too")
        }
    }

    LookDialog {
        id: question
        objectName: "question"
        property string setting
        property var does: () => {}

        property var waiting: []

        function ask(kept: string, what: string, yes: string, action: var) {
            if (visible) {
                waiting.push([kept, what, yes, action])
                return
            }
            setting = kept
            title = what
            accept = yes
            does = action
            never.checked = false
            open()
        }
        onClosed: {
            window.settle()
            if (waiting.length > 0)
                Qt.callLater((...one) => question.ask(...one), ...waiting.shift())
        }
        onAccepted: {
            if (never.checked)
                window.memory.setValue(setting, false)
            does()
        }
        LookCheck { id: never; visible: !!question.setting; text: qsTr("Do not ask again") }
    }

    // Problems, one after the other, until they are closed.
    Rectangle {
        id: problem
        objectName: "problem"

        property var texts: []

        anchors { horizontalCenter: parent.horizontalCenter; bottom: status.top; bottomMargin: 12 }
        width: Math.min(parent.width - 40, message.implicitWidth + 64)
        height: message.height + 20
        visible: texts.length > 0
        radius: Look.radius + 2
        color: Look.raised
        border.color: Look.states[7]

        Connections {
            target: window.engine
            function onFailed(what) { problem.texts = problem.texts.concat([what]) }
        }
        Glyph { anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter } name: "error"; color: Look.states[7] }
        Text {
            id: message
            anchors { left: parent.left; leftMargin: 36; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, problem.parent.width - 104)
            text: problem.texts[0] ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            maximumLineCount: 4
            elide: Text.ElideRight
            color: Look.text
            font.pixelSize: Look.textSize
        }
        function next() { texts = texts.slice(1) }
        TapHandler { onTapped: problem.next() }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: message.text
    }
}
