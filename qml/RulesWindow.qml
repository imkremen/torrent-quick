import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

/** Rules by which torrents are taken from the feeds by themselves. What is changed holds at once. */
LookDialog {
    id: root

    required property Engine engine
    readonly property Feeds feeds: engine.feeds
    property var rules: []
    property string name
    readonly property var rule: rules.find(one => one.name === name) ?? null
    property var matches: []
    property var chosenFeeds: []
    property bool filling: false

    signal failed(what: string)
    signal sure(title: string, accept: string, does: var)

    function refresh() {
        rules = feeds?.rules() ?? []
        matches = rule ? feeds.matches(name) : []
    }
    function choose(next: string) {
        store()
        name = next
        refresh()
        fill()
    }
    function fill() {
        filling = true
        contains.text = rule?.contains ?? ""
        without.text = rule?.without ?? ""
        episodes.text = rule?.episodes ?? ""
        regex.checked = rule?.regex ?? false
        smart.checked = rule?.smart ?? false
        days.text = rule?.days || ""
        priority.text = rule?.priority ?? 0
        chosenFeeds = Array.from(rule?.feeds ?? [])
        options.put(rule?.options ?? {})
        filling = false
        problem = ""
    }
    /** Keeps what stands in the fields, unless something is wrong with it. */
    function store() {
        if (filling || !rule)
            return
        if (!Number.isInteger(Number(days.text)) || !Number.isInteger(Number(priority.text)) || !options.sound) {
            problem = qsTr("A whole number is needed")
            return
        }
        problem = feeds.setRule({
            name: name, contains: contains.text, without: without.text, episodes: episodes.text, regex: regex.checked, smart: smart.checked
            , days: Number(days.text), priority: Number(priority.text), feeds: chosenFeeds, options: options.take()
        })
        refresh()
    }

    title: qsTr("Rules for downloading")
    accept: qsTr("Close")
    refuse: ""
    width: Math.min(900, (Overlay.overlay?.width ?? 900) - 30)
    check: () => { store(); return problem }
    onAboutToShow: {
        refresh()
        name = rules.some(one => one.name === name) ? name : rules[0]?.name ?? ""
        refresh()
        fill()
    }
    onAboutToHide: { later.stop(); store() }
    Timer { id: later; interval: 500; onTriggered: root.store() }

    Text {
        textFormat: Text.PlainText
        visible: root.opened && !root.engine.settings().rssRules && root.engine.settings().rssRules !== undefined
        width: parent.width
        text: qsTr("Rules are off now. The settings under “RSS and search” turn them on.")
        color: Look.states[7]
        font.pixelSize: Look.textSize
        wrapMode: Text.Wrap
    }
    Row {
        width: parent.width
        height: Math.min(480, (root.Overlay.overlay?.height ?? 720) - 200)
        spacing: 14

        Item {
            id: left
            width: 210
            height: parent.height
            ListView {
                id: list
                objectName: "ruleList"
                anchors { left: parent.left; right: parent.right; top: parent.top; bottom: does.top; bottomMargin: 6 }
                clip: true
                spacing: 2
                boundsBehavior: Flickable.StopAtBounds
                model: root.rules.length
                activeFocusOnTab: count > 0 || activeFocus
                currentIndex: root.rules.findIndex(one => one.name === root.name)
                function mark(name: string, on: bool) { root.feeds.setRule({ name: name, on: on }); root.refresh() }
                Keys.onPressed: event => {
                    const to = ({ [Qt.Key_Up]: currentIndex - 1, [Qt.Key_Down]: currentIndex + 1, [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1 })[event.key]
                    if (event.key === Qt.Key_Space && root.rules[currentIndex])
                        mark(root.name, !root.rules[currentIndex].on)
                    else if (Look.menuKey(event))
                        more.openAt(currentItem)
                    else if (event.key === Qt.Key_Delete && root.rule)
                        away.click()
                    else if (to === undefined)
                        return
                    else if (to >= 0 && to < count)
                        root.choose(root.rules[to].name)
                    event.accepted = true
                }
                ScrollBar.vertical: Bar {}
                delegate: Rectangle {
                    id: line
                    required property int index
                    readonly property var one: root.rules[index] ?? null
                    width: ListView.view.width
                    height: Look.row + 4
                    radius: Look.radius
                    color: one?.name === root.name ? Look.marked : over.hovered ? Look.hover : "transparent"
                    border { width: ListView.isCurrentItem && list.activeFocus && Look.keys ? 2 : 0; color: Look.accent }
                    HoverHandler { id: over }
                    TapHandler { onTapped: root.choose(line.one.name) }
                    LookCheck { id: on; anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter } checked: line.one?.on ?? false; Accessible.name: line.one?.name ?? ""; focusPolicy: Qt.NoFocus; onToggled: list.mark(line.one.name, checked) }
                    Text { anchors { left: parent.left; leftMargin: 36; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter } text: line.one?.name ?? ""; textFormat: Text.PlainText; horizontalAlignment: Text.AlignLeft; color: Look.text; font.pixelSize: Look.textSize; elide: Text.ElideRight }
                }
                Text { textFormat: Text.PlainText; anchors.centerIn: parent; visible: list.count === 0; text: qsTr("No rules yet"); color: Look.dim; font.pixelSize: Look.textSize }
            }
            Row {
                id: does
                anchors.bottom: parent.bottom
                spacing: 2
                ToolAction { objectName: "newRule"; glyph: "list-add"; text: qsTr("New rule"); onClicked: naming.ask("", qsTr("New rule"), name => root.rules.some(one => one.name === name) ? qsTr("There is a rule of this name already") : root.feeds.setRule({ name: name, on: true })) }
                ToolAction { id: away; glyph: "list-remove"; text: qsTr("Remove"); enabled: !!root.rule; onClicked: root.sure(qsTr("Remove the rule “%1”?").arg(root.name), qsTr("Remove"), () => { root.feeds.removeRule(root.name); root.refresh(); root.name = root.rules[0]?.name ?? ""; root.refresh(); root.fill() }) }
                ToolAction { id: moreTool; glyph: "more"; text: qsTr("More"); onClicked: more.popupUnder(moreTool) }
            }
        }
        Rectangle { width: 1; height: parent.height; color: Look.line }
        Flickable {
            id: page
            readonly property Item focused: Window.activeFocusItem
            onFocusedChanged: Look.reveal(this, focused)
            width: parent.width - left.width - 29
            height: parent.height
            contentHeight: form.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            Column {
                id: form
                anchors.left: parent.left
                width: page.width - 14
                spacing: 8
                enabled: !!root.rule
                opacity: enabled ? 1 : 0.4

                Heading { text: qsTr("Which articles") }
                NameLine { id: contains; name: qsTr("With"); field.objectName: "ruleContains"; hint: regex.checked ? qsTr("Regular expressions as in Perl") : qsTr("? is any character, * any number of them. All words must be there, in any order; | stands for “or”."); onEdited: later.restart() }
                NameLine { id: without; name: qsTr("Without"); onEdited: later.restart() }
                LookCheck { id: regex; text: qsTr("These are regular expressions"); onToggled: root.store() }
                NameLine { id: episodes; name: qsTr("Episodes"); placeholderText: "1x2;8-15;30-;"; hint: qsTr("The season, x, then episodes, each with a semicolon after it. 30- also means all later seasons."); onEdited: later.restart() }
                LookCheck { id: smart; text: qsTr("Take every episode once only"); onToggled: root.store() }
                SettingsLine { id: days; name: qsTr("Rest after a match"); hint: qsTr("days; empty means no rest"); field.onTextEdited: later.restart() }
                SettingsLine { id: priority; name: qsTr("Turn"); hint: qsTr("rules with a lower number go first"); field.onTextEdited: later.restart() }
                Text { textFormat: Text.PlainText; visible: !!root.rule?.last; text: qsTr("Last match: %1").arg(root.rule?.last ?? ""); color: Look.dim; font.pixelSize: Look.textSize - 1 }

                Heading { text: qsTr("From these feeds") }
                Repeater {
                    model: (root.feeds?.items ?? []).filter(one => !one.folder)
                    LookCheck {
                        required property var modelData
                        objectName: "ruleFeed" + modelData.name
                        text: modelData.name
                        checked: root.chosenFeeds.includes(modelData.url)
                        onToggled: {
                            root.chosenFeeds = checked ? root.chosenFeeds.concat([modelData.url]) : root.chosenFeeds.filter(one => one !== modelData.url)
                            root.store()
                        }
                    }
                }
                Heading { text: qsTr("What it would take now: %1").arg(root.matches.length) }
                Repeater {
                    model: root.matches.slice(0, 50)
                    Text { required property var modelData; width: form.width; text: modelData.title + "  –  " + modelData.feed; textFormat: Text.PlainText; color: Look.dim; font.pixelSize: Look.textSize - 1; horizontalAlignment: Text.AlignLeft; elide: Text.ElideMiddle }
                }
                Heading { text: qsTr("How to add them") }
                AddOptions { id: options; engine: root.engine; usual: true; width: parent.width }
            }
        }
    }

    LookMenu {
        id: more
        LookMenuItem { text: qsTr("Rename…"); enabled: !!root.rule; onTriggered: { const old = root.name; naming.ask(old, qsTr("Rename"), name => root.feeds.renameRule(old, name)) } }
        LookMenuItem { text: qsTr("Copy…"); enabled: !!root.rule; onTriggered: { const old = root.name; naming.ask(old, qsTr("Copy"), name => root.feeds.copyRule(old, name)) } }
        LookMenuItem { text: qsTr("Forget the episodes it has seen…"); enabled: !!root.rule; onTriggered: root.sure(qsTr("Forget which episodes “%1” has taken? It may take them again.").arg(root.name), qsTr("Forget"), () => root.feeds.forgetEpisodes(root.name)) }
        LookSeparator {}
        LookMenuItem { text: qsTr("Read rules from a file…"); onTriggered: reading.open() }
        LookMenuItem { text: qsTr("Write all rules to a file…"); enabled: root.rules.length > 0; onTriggered: writing.open() }
    }
    FileDialog { id: reading; nameFilters: [qsTr("Rules (*.json *.rssrules)")]; onAccepted: { const wrong = root.feeds.importRules(Paths.local(selectedFile)); root.refresh(); if (wrong) root.problem = wrong } }
    FileDialog { id: writing; fileMode: FileDialog.SaveFile; defaultSuffix: "json"; nameFilters: [qsTr("Rules (*.json)"), qsTr("Rules in the old form (*.rssrules)")]; onAccepted: root.problem = root.feeds.exportRules(Paths.local(selectedFile)) }
    LookDialog {
        id: naming
        objectName: "ruleName"
        property var does
        function ask(now: string, what: string, action: var) {
            root.store()
            title = what
            label.text = now
            does = action
            open()
            label.selectAll()
            label.forceActiveFocus()
        }
        accept: qsTr("Save")
        ready: !!label.text.trim()
        check: () => does(label.text.trim())
        onAccepted: { root.refresh(); root.name = label.text.trim(); root.refresh(); root.fill() }
        LookField { id: label; objectName: "ruleLabel"; width: parent.width; spoken: qsTr("Name"); Keys.onReturnPressed: if (naming.ready) naming.accept_() }
    }
}
