import QtQuick
import QtQuick.Controls.Basic

/** Shows what a torrent holds and asks how to add it, one after the other. */
LookDialog {
    id: root

    required property Engine engine
    required property Memory memory
    property var waiting: []
    property var about: ({})

    signal failed(what: string)

    /** What was asked for on the command line goes before what is usual. */
    property var given: ({})

    function ask(sources: var, options: var) {
        given = options ?? {}
        const fresh = !opened && waiting.length === 0
        waiting = waiting.concat(sources)
        if (fresh)
            next()
    }
    function next() {
        if (waiting.length === 0) {
            close()
            return
        }
        problem = ""
        about = {}
        // Kept from the last time, as many torrents go the same way.
        const usual = engine.adding.usualOptions()
        const kept = memory.value("addOptions", {})
        if (memory.value("keepAddOptions", false))
            options.put(Object.assign({}, usual, kept, given))
        else
            options.put(Object.assign({}, usual, given))
        engine.adding.look(waiting[0])
    }
    function done() {
        waiting = waiting.slice(1)
        next()
    }
    function wish(): var {
        const wish = options.take()
        if (name.text.trim() && name.text.trim() !== about.name)
            wish.name = name.text.trim()
        return wish
    }

    title: waiting.length > 1 ? qsTr("Add a torrent, %1 more are waiting").arg(waiting.length - 1) : qsTr("Add a torrent")
    accept: qsTr("Add")
    ready: !!about.hash && options.sound
    width: Math.min(900, (Overlay.overlay?.width ?? 900) - 30)
    closePolicy: Popup.CloseOnEscape
    // Closing is up to next(), as another one may follow.
    check: () => {
        const wanted = wish()
        const wrong = engine.adding.addLooked(wanted)
        if (!wrong) {
            memory.setValue("addOptions", { folder: wanted.folder, category: wanted.category, tags: wanted.tags, managed: wanted.managed })
            const most = memory.value("folderHistory", 8)
            if (wanted.folder && !wanted.managed)
                memory.setValue("folders", [wanted.folder].concat(memory.value("folders", []).filter(one => one !== wanted.folder)).slice(0, most))
            Qt.callLater(done)
        }
        return wrong || (waiting.length > 1 ? " " : "")
    }
    onClosed: {
        given = {}
        engine.adding.dropLooked()
        waiting = []
    }

    Connections {
        target: root.engine.adding
        function onLooked(about) {
            if (about.source !== root.waiting[0])
                return
            if (about.problem !== undefined) {
                if (about.problem)
                    root.failed(about.problem)
                Qt.callLater(root.done)
                return
            }
            if (!root.about.hash)
                name.text = about.name ?? ""
            root.about = about
            if (!root.opened)
                root.open()
        }
    }

    Flow {
        id: halves
        readonly property bool wide: width > 700
        width: parent.width
        spacing: 20

        Column {
            width: halves.wide ? (halves.width - 20) / 2 : halves.width
            spacing: 8
            LookField { id: name; objectName: "newName"; width: parent.width; spoken: qsTr("Name"); placeholderText: qsTr("Name") }
            AddOptions { id: options; objectName: "addOptions"; recent: root.memory.revision >= 0 ? root.memory.value("folders", []) : []; engine: root.engine; width: parent.width }
        }
        Column {
            width: halves.wide ? (halves.width - 20) / 2 : halves.width
            spacing: 6
            Repeater {
                model: [[qsTr("Size"), root.about.size], [qsTr("Made"), root.about.date], [qsTr("Hash"), root.about.hash], [qsTr("Comment"), root.about.comment], [qsTr("Private"), root.about.private ? qsTr("Yes") : ""]].filter(one => one[1])
                Row {
                    required property var modelData
                    width: parent.width
                    spacing: 8
                    Text { textFormat: Text.PlainText; width: 70; text: modelData[0]; color: Look.dim; font.pixelSize: Look.textSize - 1 }
                    Text { width: parent.width - 78; text: modelData[1]; horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight; maximumLineCount: 2; wrapMode: Text.WrapAnywhere }
                }
            }
            Row {
                visible: !!root.about.known
                spacing: 8
                LookButton { text: qsTr("All"); onClicked: root.engine.adding.newFiles.setAll(true) }
                LookButton { text: qsTr("None"); onClicked: root.engine.adding.newFiles.setAll(false) }
            }
            Rectangle {
                width: parent.width
                height: 330
                radius: Look.radius
                color: Look.list
                border.color: Look.line
                Files { id: files; objectName: "newFiles"; anchors { fill: parent; margins: 1 } engine: root.engine; files: root.engine.adding.newFiles; fresh: true; empty: root.about.waiting ?? qsTr("The files are not known yet") }
            }
            LookCheck { text: qsTr("Keep folder, category and tags for the next one"); checked: root.memory.value("keepAddOptions", false); onToggled: root.memory.setValue("keepAddOptions", checked) }
            LookButton {
                objectName: "addAll"
                visible: root.waiting.length > 1
                enabled: root.ready
                text: qsTr("Add all %1 this way").arg(root.waiting.length)
                onClicked: {
                    const wanted = root.wish()
                    delete wanted.name
                    root.rest = wanted
                    root.accept_()
                }
            }
        }
    }

    /** Set while the others are added in the way of this one. */
    property var rest: null
    onAboutChanged: {
        if (rest && about.hash && waiting.length > 0) {
            engine.adding.addLooked(rest)
            Qt.callLater(done)
        }
    }
    onWaitingChanged: if (waiting.length === 0) rest = null
}
