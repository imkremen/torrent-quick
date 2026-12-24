import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

/** Looks for torrents on sites. Each search has a tab of its own. */
FocusScope {
    id: root

    required property Engine engine
    required property Memory memory
    readonly property Finder finder: engine.finder
    property int current: 0
    readonly property var search: finder?.searches.find(one => one.id === current) ?? null
    property var plugins: ["enabled"]
    property var lines: []
    readonly property var states: [qsTr("Searching…"), qsTr("Finished"), qsTr("Stopped"), qsTr("Failed"), qsTr("Nothing found")]

    signal wanted(sources: var, ask: bool)
    signal failed(what: string)
    signal told(what: string)

    function start() {
        const id = finder.start(words.text, category.value, plugins)
        if (id > 0) {
            current = id
            tail.text = ""
        }
    }
    function read() {
        if (!finder || !current || !visible) {
            lines = []
            return
        }
        const bound = field => field.text.trim() === "" ? -1 : Number(field.text.replace(",", "."))
        const bytes = field => bound(field) < 0 ? -1 : bound(field) * 1048576
        lines = finder.results(current, { text: tail.text, regex: regex.checked, everywhere: everywhere.checked, leastSeeds: bound(leastSeeds), mostSeeds: bound(mostSeeds), leastSize: bytes(leastSize), mostSize: bytes(mostSize) })
    }

    onVisibleChanged: { read(); if (visible) words.forceActiveFocus() }
    onCurrentChanged: { table.chosen = []; read() }
    onFinderChanged: current = finder?.searches[0]?.id ?? 0
    Timer { id: soon; interval: 250; onTriggered: root.read() } // results come in small pieces
    Connections {
        target: root.finder
        function onResultsChanged(id) { if (id === root.current && !soon.running) soon.start() }
        function onSearchesChanged() { if (!root.finder.searches.some(one => one.id === root.current)) root.current = root.finder.searches.slice(-1)[0]?.id ?? 0 }
        function onFound(sources, ask) { root.wanted(sources, ask) }
        function onFailed(what) { root.failed(what) }
        function onTold(what) { root.told(what) }
    }

    Row {
        id: top
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 12 }
        spacing: 8
        SearchBox {
            id: words
            objectName: "findWords"
            width: Math.max(90, top.width - where.width - category.width - go.width - manage.width - 32)
            placeholderText: qsTr("Search the sites")
            Keys.onReturnPressed: root.start()
            Keys.onDownPressed: if ((root.finder?.history.length ?? 0) > 0) earlier.popupUnder(words)
            LookMenu {
                id: earlier
                width: words.width
                Repeater {
                    model: root.finder?.history ?? []
                    LookMenuItem { required property string modelData; text: modelData; onTriggered: { words.text = modelData; root.start() } }
                }
                LookSeparator {}
                LookMenuItem { text: qsTr("Forget these"); onTriggered: root.finder.clearHistory() }
            }
            Accessible.description: qsTr("Words in quotation marks stay together; the arrow down shows earlier searches")
        }
        LookChoice {
            id: category
            objectName: "findCategory"
            width: root.width < 760 ? 132 : 150
            choices: root.finder && root.finder.plugins ? root.finder.categoriesOf(root.plugins) : []
            value: "all"
            Accessible.name: qsTr("Category")
        }
        LookButton {
            id: where
            width: root.width < 760 ? 134 : 170
            text: root.plugins[0] === "enabled" ? qsTr("on all that are on") : root.plugins[0] === "all" ? qsTr("on all sites") : root.plugins.length === 1 ? root.finder?.plugins.find(one => one.name === root.plugins[0])?.title ?? "" : qsTr("on %1 sites").arg(root.plugins.length)
            onClicked: sites.popupUnder(where)
            LookMenu {
                id: sites
                LookMenuItem { text: qsTr("All that are on"); ticks: true; tick: root.plugins[0] === "enabled" ? 2 : 0; onTriggered: root.plugins = ["enabled"] }
                LookMenuItem { text: qsTr("All"); ticks: true; tick: root.plugins[0] === "all" ? 2 : 0; onTriggered: root.plugins = ["all"] }
                LookSeparator {}
                Repeater {
                    model: (root.finder?.plugins ?? []).filter(one => one.on)
                    LookMenuItem {
                        required property var modelData
                        text: modelData.title
                        ticks: true
                        tick: root.plugins.includes(modelData.name) ? 2 : 0
                        onTriggered: {
                            const own = root.plugins.filter(one => one !== "enabled" && one !== "all")
                            const next = tick ? own.filter(one => one !== modelData.name) : own.concat([modelData.name])
                            root.plugins = next.length > 0 ? next : ["enabled"]
                        }
                    }
                }
            }
        }
        LookButton { id: go; objectName: "findGo"; main: true; enabled: !!words.text.trim(); text: qsTr("Search"); onClicked: root.start() }
        ToolAction { id: manage; objectName: "pluginsButton"; glyph: "settings"; text: qsTr("Plugins…"); onClicked: managing.open() }
    }

    Rectangle {
        anchors { left: parent.left; right: parent.right; top: top.bottom; topMargin: 12; bottom: parent.bottom }
        color: Look.list
        Rectangle { width: parent.width; height: 1; color: Look.line }

        Column {
            anchors.centerIn: parent
            visible: !root.search
            spacing: 12
            Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(460, root.width - 60); horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Look.dim; font.pixelSize: Look.textSize + 1
                text: root.finder?.missing || ((root.finder?.plugins.length ?? 0) === 0 ? qsTr("Every site needs a plugin, and there is none yet.") : qsTr("What is found will be shown here.")) }
            LookButton { anchors.horizontalCenter: parent.horizontalCenter; visible: !!root.finder?.missing; text: qsTr("Look for Python again"); onClicked: root.finder.lookForPython() }
            LookButton { anchors.horizontalCenter: parent.horizontalCenter; visible: !root.finder?.missing && (root.finder?.plugins.length ?? 0) === 0; text: qsTr("Plugins…"); onClicked: managing.open() }
        }

        ListView {
            id: tabs
            objectName: "searchTabs"
            anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
            height: count > 0 ? 30 : 0
            orientation: ListView.Horizontal
            spacing: 4
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: count > 0 || activeFocus
            currentIndex: (root.finder?.searches ?? []).findIndex(one => one.id === root.current)
            Keys.onPressed: event => {
                const to = ({ [Look.back]: currentIndex - 1, [Look.forth]: currentIndex + 1, [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1 })[event.key]
                if (event.key === Qt.Key_Delete && currentIndex >= 0)
                    root.finder.close(root.current)
                else if (to === undefined)
                    return
                else if (to >= 0 && to < count)
                    root.current = root.finder.searches[to].id
                event.accepted = true
            }
            model: root.finder?.searches ?? []
            delegate: AbstractButton {
                id: tab
                required property var modelData
                readonly property bool chosen: root.current === modelData.id
                implicitWidth: Math.min(240, name.implicitWidth + 54)
                height: 28
                text: modelData.pattern
                focusPolicy: Qt.NoFocus
                Accessible.role: Accessible.PageTab
                onClicked: root.current = modelData.id
                TapHandler { acceptedButtons: Qt.MiddleButton; onTapped: root.finder.close(tab.modelData.id) }
                background: Rectangle { radius: Look.buttonRadius; color: tab.chosen ? Look.marked : tab.hovered ? Look.hover : "transparent"; border { width: tab.chosen && tabs.activeFocus && Look.keys ? 2 : 0; color: Look.accent } }
                contentItem: Item {
                    Text { id: name; anchors { left: parent.left; leftMargin: 10; right: shut.left; verticalCenter: parent.verticalCenter } text: tab.text + (tab.modelData.count > 0 ? "  " + tab.modelData.count : ""); textFormat: Text.PlainText; color: tab.chosen ? Look.text : Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                    ToolAction { id: shut; anchors { right: parent.right; verticalCenter: parent.verticalCenter } scale: 0.6; focusPolicy: Qt.NoFocus; glyph: "close"; text: qsTr("Close"); onClicked: root.finder.close(tab.modelData.id) }
                }
            }
        }
        Flow {
            id: filters
            visible: !!root.search
            anchors { left: parent.left; right: parent.right; top: tabs.bottom; margins: 8; leftMargin: 12 }
            spacing: 8
            component Small: LookField { width: 64; onTextChanged: root.read(); validator: DoubleValidator { bottom: 0 } }
            component Label: Text { textFormat: Text.PlainText; height: Look.control; verticalAlignment: Text.AlignVCenter; color: Look.dim; font.pixelSize: Look.textSize - 1 }
            SearchBox { id: tail; objectName: "findFilter"; width: 190; placeholderText: qsTr("Search in these"); onTextChanged: root.read() }
            Label { text: qsTr("Seeds") }
            Small { id: leastSeeds; objectName: "leastSeeds"; placeholderText: qsTr("from"); spoken: qsTr("Seeds, at least") }
            Small { id: mostSeeds; placeholderText: qsTr("to"); spoken: qsTr("Seeds, at most") }
            Label { text: qsTr("MiB") }
            Small { id: leastSize; placeholderText: qsTr("from"); spoken: qsTr("Size, at least") }
            Small { id: mostSize; placeholderText: qsTr("to"); spoken: qsTr("Size, at most") }
            ToolAction { id: how; glyph: "more"; text: qsTr("More"); onClicked: ways.popupUnder(how) }
            Label { text: root.search ? root.states[root.search.state] + "  ·  " + qsTr("%1 of %2").arg(root.lines.length).arg(root.search.count) : "" }
            LookMenu {
                id: ways
                LookMenuItem { id: everywhere; text: qsTr("Also what has another name"); checkable: true; onToggled: root.read() }
                LookMenuItem { id: regex; text: qsTr("The filter is a regular expression"); checkable: true; onToggled: root.read() }
                LookSeparator {}
                LookMenuItem { visible: root.search?.state === 0; text: qsTr("Stop"); onTriggered: root.finder.stop(root.current) }
                LookMenuItem { text: qsTr("Search once more"); onTriggered: root.finder.again(root.current) }
                LookMenuItem { text: qsTr("Close all searches"); onTriggered: root.finder.searches.map(one => one.id).forEach(id => root.finder.close(id)) }
            }
        }
        InfoTable {
            id: table
            objectName: "found"
            visible: !!root.search
            anchors { left: parent.left; right: parent.right; top: filters.bottom; topMargin: 4; bottom: parent.bottom }
            columns: [{ title: qsTr("Name"), width: Math.max(280, width - 610) }, { title: qsTr("Size"), width: 90, numeric: true }, { title: qsTr("Seeds"), width: 70, numeric: true }, { title: qsTr("Peers"), width: 70, numeric: true }
                , { title: qsTr("Plugin"), width: 110 }, { title: qsTr("Site"), width: 160 }, { title: qsTr("Published"), width: 90, numeric: true }]
            by: 2
            descending: true
            lines: root.lines
            empty: root.search?.state === 0 ? qsTr("Searching…") : qsTr("Nothing found")
            onOpened: id => root.finder.fetch(root.current, [id], true)
            onMenuWanted: if (chosen.length > 0) menu.openAt(table.markOfCurrent)
        }
    }

    LookMenu {
        id: menu
        objectName: "foundMenu"
        function each(what: string): var { return table.chosen.map(id => root.finder.result(root.current, id)[what]).filter(one => one) }
        LookMenuItem { text: qsTr("Download…"); onTriggered: root.finder.fetch(root.current, table.chosen, true) }
        LookMenuItem { text: qsTr("Download at once"); onTriggered: root.finder.fetch(root.current, table.chosen, false) }
        LookMenuItem { text: qsTr("Open the page"); onTriggered: menu.each("page").forEach(one => Qt.openUrlExternally(one)) }
        LookSeparator {}
        LookMenuItem { text: qsTr("Copy the name"); onTriggered: root.engine.copyText(menu.each("name").join("\n")) }
        LookMenuItem { text: qsTr("Copy the link"); onTriggered: root.engine.copyText(menu.each("link").join("\n")) }
        LookMenuItem { text: qsTr("Copy the address of the page"); onTriggered: root.engine.copyText(menu.each("page").join("\n")) }
    }

    LookDialog {
        id: managing
        objectName: "pluginsWindow"
        title: qsTr("Search plugins")
        accept: qsTr("Install…")
        refuse: qsTr("Close")
        width: 560
        check: () => { sources.text = ""; installing.open(); return " " }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; color: Look.dim; font.pixelSize: Look.textSize - 1; text: root.finder?.missing || qsTr("A plugin is a program written by somebody. Install only those you trust, and mind the law of your country.") }
        ListView {
            width: parent.width
            height: Math.min(300, Math.max(60, contentHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.finder?.plugins ?? []
            ScrollBar.vertical: Bar {}
            delegate: Item {
                id: plugin
                required property var modelData
                transform: Translate { x: Look.mirrored ? 12 : 0 }
                width: ListView.view.width - 12
                height: Look.control + 8
                LookCheck { id: on; objectName: "plugin" + plugin.modelData.name; anchors { left: parent.left; verticalCenter: parent.verticalCenter } text: plugin.modelData.title + "  " + plugin.modelData.version; checked: plugin.modelData.on; onToggled: root.finder.setPlugin(plugin.modelData.name, checked) }
                Text { anchors { left: on.right; leftMargin: 14; right: away.left; rightMargin: 8; verticalCenter: parent.verticalCenter } text: plugin.modelData.url; textFormat: Text.PlainText; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                ToolAction { id: away; anchors { right: parent.right; verticalCenter: parent.verticalCenter } glyph: "list-remove"; text: qsTr("Uninstall"); onClicked: root.finder.uninstall(plugin.modelData.name) }
            }
        }
        LookButton { enabled: (root.finder?.plugins.length ?? 0) > 0; text: qsTr("Look for newer ones"); onClicked: root.finder.update() }
    }
    LookDialog {
        id: installing
        objectName: "installPlugin"
        title: qsTr("Install plugins")
        accept: qsTr("Install")
        ready: !!sources.text.trim()
        onAccepted: root.finder.install(sources.text.split("\n"))
        LookArea { id: sources; objectName: "pluginSources"; width: parent.width; height: 84; placeholderText: qsTr("Addresses or files (.py), one on a line") }
        LookButton { text: qsTr("Choose files…"); onClicked: files.open() }
        FileDialog { id: files; fileMode: FileDialog.OpenFiles; nameFilters: [qsTr("Search plugins (*.py)")]; onAccepted: sources.text = sources.text.split("\n").filter(one => one.trim()).concat(selectedFiles.map(one => Paths.local(one))).join("\n") }
    }
}
