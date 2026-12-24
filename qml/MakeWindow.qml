import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

/** Makes a torrent of a file or a folder. */
LookDialog {
    id: root

    required property Engine engine
    property bool busy: false
    property int percent: 0
    property string made

    function job(): var {
        const lines = text => text.split("\n").map(one => one.trim())
        const seeds = lines(webSeeds.text).filter(one => one)
        return {
            path: path.text.trim(), format: format.value, pieceSize: pieceSize.value, private: secret.checked, dotfiles: dotfiles.checked, trackers: lines(trackers.text), webSeeds: seeds,
            comment: comment.text, source: source.text.trim(), seed: seed.checked, forever: forever.checked
        }
    }
    function start(file: string) {
        problem = ""
        made = ""
        percent = 0
        busy = true
        engine.adding.make(Object.assign(job(), { file: file }))
    }

    title: qsTr("Make a torrent")
    accept: busy ? qsTr("Stop") : qsTr("Make…")
    width: 560
    ready: path.text.trim().length > 0
    closePolicy: busy ? Popup.NoAutoClose : Popup.CloseOnEscape
    check: () => {
        if (busy) {
            engine.adding.stopMaking()
            busy = false
        } else {
            target.open()
        }
        return " " // stays open, as making takes its time
    }
    onAboutToShow: made = ""
    onClosed: if (busy) { engine.adding.stopMaking(); busy = false }

    Connections {
        target: root.engine.adding
        function onMaking(percent) { root.percent = percent }
        function onMade(file, problem) {
            root.busy = false
            root.problem = problem
            root.made = file
        }
    }

    Item {
        width: parent.width
        height: Look.control
        LookField { id: path; objectName: "makePath"; anchors { left: parent.left; right: file.left; rightMargin: 8 } placeholderText: qsTr("File or folder"); spoken: placeholderText }
        LookButton { id: file; anchors { right: folder.left; rightMargin: 8 } text: qsTr("File…"); onClicked: files.open() }
        LookButton { id: folder; anchors.right: parent.right; text: qsTr("Folder…"); onClicked: folders.open() }
    }
    FileDialog { id: files; onAccepted: path.text = Paths.local(selectedFile) }
    FolderDialog { id: folders; onAccepted: path.text = Paths.local(selectedFolder) }
    FileDialog {
        id: target
        fileMode: FileDialog.SaveFile
        defaultSuffix: "torrent"
        nameFilters: [qsTr("Torrent files (*.torrent)")]
        onAccepted: root.start(Paths.local(selectedFile))
    }
    ChoiceLine { id: format; name: qsTr("Kind"); value: 2; choices: [{ value: 0, text: qsTr("v1, for all programs") }, { value: 1, text: qsTr("v2, for new ones") }, { value: 2, text: qsTr("both together") }] }
    Item {
        width: parent.width
        height: Look.control
        ChoiceLine {
            id: pieceSize
            anchors.left: parent.left
            width: parent.width - 170
            name: qsTr("Size of a piece")
            value: 0
            choices: [{ value: 0, text: qsTr("as fits") }].concat(Array.from({ length: 14 }, (one, at) => 16384 * 2 ** at).map(size => ({ value: size, text: size < 1048576 ? qsTr("%1 KiB").arg(size / 1024) : qsTr("%1 MiB").arg(size / 1048576) })))
        }
        LookButton { id: count; anchors.right: parent.right; width: 160; property int pieces: -1; enabled: root.ready; text: pieces < 0 ? qsTr("How many pieces?") : qsTr("%1 pieces").arg(pieces); onClicked: pieces = root.engine.adding.piecesOf(root.job()) }
        Connections { target: pieceSize; function onValueChanged() { count.pieces = -1 } }
        Connections { target: path; function onTextChanged() { count.pieces = -1 } }
    }
    LookCheck { id: secret; text: qsTr("Private: only for peers of its trackers") }
    LookCheck { id: dotfiles; text: qsTr("With files whose names begin with a dot") }
    LookCheck { id: seed; objectName: "makeSeed"; checked: true; text: qsTr("Seed it at once") }
    LookCheck { id: forever; enabled: seed.checked; opacity: enabled ? 1 : 0.4; text: qsTr("Without the usual limits of seeding") }
    Heading { text: qsTr("Trackers") }
    LookArea { id: trackers; name: qsTr("Trackers"); width: parent.width; height: 74; placeholderText: qsTr("One on a line. An empty line begins the next tier.") }
    Heading { text: qsTr("Web seeds") }
    LookArea { id: webSeeds; name: qsTr("Web seeds"); width: parent.width; height: 50; placeholderText: qsTr("One on a line") }
    Heading { text: qsTr("Comment") }
    LookArea { id: comment; name: qsTr("Comment"); width: parent.width; height: 50 }
    LookField { id: source; width: parent.width; placeholderText: qsTr("Source; some trackers ask for it"); spoken: placeholderText }
    Rectangle {
        visible: root.busy
        width: parent.width
        height: 4
        radius: 2
        color: Look.tint(Look.text, 0.14)
        Rectangle { anchors.left: parent.left; width: parent.width * root.percent / 100; height: 4; radius: 2; color: Look.accent }
    }
    Text { width: parent.width; visible: root.made; text: qsTr("Made: %1").arg(root.made); textFormat: Text.PlainText; color: Look.states[0]; wrapMode: Text.WrapAnywhere; font.pixelSize: Look.textSize }
}
