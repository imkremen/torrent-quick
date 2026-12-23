import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import QtQuick.Layouts

ApplicationWindow {
    id: window

    required property Engine engine
    property string look
    property string scheme
    /** The system draws the ground of the window itself. */
    property bool backdrop: false

    width: 1180
    height: 720
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: qsTr("Torrents")
    color: backdrop && Look.name === "fluent" ? "transparent" : Look.window

    Component.onCompleted: {
        Look.wantedName = look
        Look.wantedScheme = scheme
        table.forceActiveFocus()
    }

    Shortcut { sequences: [StandardKey.Find]; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequences: [StandardKey.Open]; enabled: window.engine.ready; onActivated: adding.open() }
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
                SplitView.preferredHeight: showFiles ? 300 : 170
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
            text: qsTr("%1 shown, %2 selected").arg(window.engine.torrents.shown).arg(window.engine.selection.count)
            color: Look.dim
            font.pixelSize: Look.textSize - 1
        }
        Row {
            anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
            spacing: 6
            Glyph { name: "downloading"; color: Look.states[0] }
            Text { text: window.engine.down; color: Look.text; font.pixelSize: Look.textSize - 1; width: 90 }
            Glyph { name: "upload"; color: Look.states[1] }
            Text { text: window.engine.up; color: Look.text; font.pixelSize: Look.textSize - 1; width: 80 }
        }
    }

    LookMenu {
        id: actions
        LookMenuItem { text: qsTr("Start"); onTriggered: window.engine.startSelected() }
        LookMenuItem { text: qsTr("Stop"); onTriggered: window.engine.stopSelected() }
        LookMenuItem { text: qsTr("Remove…"); onTriggered: sure.open() }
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
