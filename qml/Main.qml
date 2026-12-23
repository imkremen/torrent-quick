import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    required property Engine engine
    required property Memory memory
    property string look
    property string scheme
    /** The system draws the ground of the window itself. */
    property bool backdrop: false
    /** There is an icon beside the clock to bring a hidden window back with. */
    property bool canHide: false
    /** The program ends, so closing must not hide. */
    property bool leaving: false

    function askToAdd() { adding.open() }
    function askForFiles() { files.open() }
    function askForSettings() { settings.open() }

    /** Keeps how the window looks for the next start. */
    function remember() {
        memory.setValue("table", table.layout())
        if (details.visible)
            details.heights = Object.assign({}, details.heights, { [details.showFiles ? "files" : "about"]: Math.round(details.height) })
        memory.setValue("details", { files: details.showFiles, heights: details.heights })
        if (visibility === Window.Windowed)
            memory.setValue("place", { x: x, y: y, width: width, height: height, maximized: false })
        else if (visibility === Window.Maximized)
            memory.setValue("place", Object.assign({}, memory.value("place", {}), { maximized: true }))
    }
    function restore() {
        table.setLayout(memory.value("table"))
        const kept = memory.value("details")
        if (kept?.heights?.about > 0 && kept.heights.files > 0) {
            details.heights = kept.heights
            details.showFiles = kept.files
        }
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
        if (place?.maximized)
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
            leaving = true
            Qt.quit()
        }
    }

    width: 1180
    height: 720
    minimumWidth: 640
    minimumHeight: 400
    visible: false // until it stands where it stood
    title: qsTr("Torrents")
    color: backdrop && Look.name === "fluent" ? "transparent" : Look.window

    Component.onCompleted: {
        Look.wantedName = look
        Look.wantedScheme = scheme
        restore()
        table.forceActiveFocus()
    }

    Shortcut { sequences: [StandardKey.Find]; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequences: [StandardKey.Open]; enabled: window.engine.ready; onActivated: files.open() }
    Shortcut { sequences: ["Ctrl+Shift+O", StandardKey.New]; enabled: window.engine.ready; onActivated: adding.open() }
    Shortcut { sequence: "Ctrl+Shift+P"; onActivated: window.engine.paused = !window.engine.paused }
    Shortcut { sequences: [StandardKey.Quit, "Ctrl+Q"]; onActivated: { window.leaving = true; window.close(); Qt.quit() } }
    Shortcut { sequence: "F2"; enabled: table.activeFocus && window.engine.selection.count === 1; onActivated: actions.asked("rename") }
    Shortcut { sequences: [StandardKey.Preferences, "Ctrl+,"]; enabled: window.engine.ready; onActivated: settings.open() }
    Shortcut { sequences: [StandardKey.Delete]; enabled: table.activeFocus && window.engine.selection.count > 0; onActivated: sure.open() }

    RowLayout {
        id: tools
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
        spacing: 2

        ToolAction { glyph: "list-add"; text: qsTr("Add"); enabled: window.engine.ready; onClicked: adding.open() }
        ToolAction { glyph: "list-remove"; text: qsTr("Remove"); enabled: window.engine.selection.count > 0; onClicked: sure.open() }
        Rectangle { implicitWidth: 1; implicitHeight: 20; color: Look.line; Layout.leftMargin: 6; Layout.rightMargin: 6 }
        ToolAction { glyph: "torrent-start"; text: qsTr("Start"); enabled: window.engine.selection.count > 0; onClicked: window.engine.startSelected() }
        ToolAction { glyph: "torrent-stop"; text: qsTr("Stop"); enabled: window.engine.selection.count > 0; onClicked: window.engine.stopSelected() }
        Item { Layout.fillWidth: true }
        SearchBox {
            id: search
            objectName: "search"
            placeholderText: qsTr("Search")
            onTextChanged: window.engine.torrents.search = text
        }
        ToolAction { glyph: "settings"; text: qsTr("Settings"); enabled: window.engine.ready; onClicked: settings.open(); Layout.leftMargin: 4 }
    }

    Filters {
        id: filters
        objectName: "filters"
        engine: window.engine
        anchors { left: parent.left; top: tools.bottom; bottom: status.top; margins: 8 }
        width: 190
        onWanted: (what, name) => naming.ask(what, name, false)
    }

    Rectangle {
        id: card
        anchors { left: filters.right; leftMargin: 8; right: parent.right; top: tools.bottom; topMargin: 8; bottom: status.top }
        color: Look.line
        topLeftRadius: Look.mac ? 0 : Look.radius + 4

        SplitView {
            anchors { fill: parent; leftMargin: 1; topMargin: 1 }
            orientation: Qt.Vertical
            handle: Rectangle { implicitHeight: 5; color: SplitHandle.hovered || SplitHandle.pressed ? Look.accent : Look.window }

            TorrentTable {
                id: table
                objectName: "torrents"
                engine: window.engine
                SplitView.fillHeight: true
                SplitView.minimumHeight: 120
                onMenuWanted: actions.popup()
            }
            Details {
                id: details
                objectName: "details"
                engine: window.engine
                visible: window.engine.selection.count > 0
                SplitView.preferredHeight: showFiles ? heights.files : heights.about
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
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            text: (window.engine.paused ? qsTr("Everything is paused") + "  ·  " : "") + qsTr("%1 shown, %2 selected").arg(window.engine.torrents.shown).arg(window.engine.selection.count)
            color: Look.dim
            font.pixelSize: Look.textSize - 1
        }
        Row {
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 6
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
            Text { anchors.verticalCenter: parent.verticalCenter; text: window.engine.down; color: Look.text; font.pixelSize: Look.textSize - 1; width: 90 }
            Glyph { anchors.verticalCenter: parent.verticalCenter; name: "upload"; color: Look.states[1] }
            Text { anchors.verticalCenter: parent.verticalCenter; text: window.engine.up; color: Look.text; font.pixelSize: Look.textSize - 1; width: 80 }
        }
    }

    TorrentMenu {
        id: actions
        objectName: "torrentMenu"
        engine: window.engine
        onAsked: what => {
            if (what === "remove")
                sure.open()
            else if (what === "move")
                moving.open()
            else if (what === "export")
                exporting.open()
            else
                naming.ask(what, what === "rename" ? window.engine.torrents.text(window.engine.selection.currentRow, 0) : "", true)
        }
    }

    NameDialog {
        id: naming
        objectName: "naming"
        engine: window.engine
        onClosed: table.forceActiveFocus()
    }
    FolderDialog {
        id: moving
        title: qsTr("Move the files to")
        onAccepted: window.engine.moveTo(window.engine.localPath(selectedFolder))
    }
    FolderDialog {
        id: exporting
        title: qsTr("Save torrent files in")
        onAccepted: window.engine.exportTo(window.engine.localPath(selectedFolder))
    }

    LookDialog {
        id: adding
        objectName: "adding"
        title: qsTr("Add torrents")
        accept: qsTr("Add")
        ready: source.text.trim().length > 0
        onOpened: source.forceActiveFocus()
        onClosed: table.forceActiveFocus()
        onAccepted: {
            // A link to a line, so several can be pasted at once.
            for (const one of source.text.split("\n"))
                window.engine.add(one, choosing.checked)
            source.clear()
        }

        ScrollView {
            width: parent.width
            height: 84
            TextArea {
                id: source
                objectName: "source"
                placeholderText: qsTr("Magnet links or addresses, one on a line")
                placeholderTextColor: Look.dim
                color: Look.text
                selectionColor: Look.accent
                selectedTextColor: Look.accentInk
                font.pixelSize: Look.textSize
                wrapMode: TextEdit.WrapAnywhere
                textFormat: TextEdit.PlainText
                KeyNavigation.priority: KeyNavigation.BeforeItem
                KeyNavigation.tab: choosing
                Keys.onReturnPressed: event => {
                    if (event.modifiers & Qt.ShiftModifier || !adding.ready)
                        event.accepted = false
                    else
                        adding.accept_()
                }
                background: Rectangle { radius: Look.radius; color: Look.field; border.width: source.activeFocus ? 2 : 1; border.color: source.activeFocus ? Look.accent : Look.outline }
            }
        }
        LookCheck {
            id: choosing
            objectName: "choosing"
            text: qsTr("Choose what to download before it starts")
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
        onClosed: table.forceActiveFocus()
    }

    Connections {
        target: window.engine
        function onChooseFiles() {
            details.showFiles = true
            table.show(window.engine.selection.currentRow)
        }
    }

    FileDialog {
        id: files
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Torrent files (*.torrent)"), qsTr("All files (*)")]
        onAccepted: {
            window.engine.addFiles(selectedFiles, choosing.checked)
            adding.close()
        }
    }

    DropArea {
        id: drop
        anchors.fill: parent
        onEntered: drag => drag.accepted = window.engine.ready && (drag.hasUrls || drag.hasText)
        onDropped: drop => {
            if (drop.hasUrls)
                window.engine.addFiles(drop.urls)
            else
                window.engine.add(drop.text)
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
        title: qsTr("Remove %1 torrent(s) from the list?").arg(window.engine.selection.count)
        accept: qsTr("Remove")
        onAboutToShow: withFiles.checked = false
        onClosed: table.forceActiveFocus()
        onAccepted: window.engine.removeSelected(withFiles.checked)

        LookCheck {
            id: withFiles
            objectName: "withFiles"
            text: qsTr("Delete the downloaded files too")
        }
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
        Glyph { x: 12; anchors.verticalCenter: parent.verticalCenter; name: "error"; color: Look.states[7] }
        Text {
            id: message
            x: 36
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, problem.parent.width - 104)
            text: problem.texts[0] ?? ""
            textFormat: Text.PlainText
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            maximumLineCount: 4
            elide: Text.ElideRight
            color: Look.text
            font.pixelSize: Look.textSize
        }
        TapHandler { onTapped: problem.texts = problem.texts.slice(1) }
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        Accessible.role: Accessible.AlertMessage
        Accessible.name: message.text
    }
}
