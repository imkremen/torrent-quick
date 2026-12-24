import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

/** One setting, whatever its kind: a switch, a field, a choice and so on. */
Column {
    id: row

    /** key, name, hint, kind, least, most, optional, choices, value */
    required property var setting
    property var value: setting.value
    property bool usable: true

    signal edited(key: string, value: var)
    signal acted(key: string)

    readonly property int nameWidth: Math.min(250, width * 0.44)

    readonly property string hint: Rate.words(setting.hint ?? "")
    readonly property bool speed: (setting.hint ?? "").startsWith(Rate.kib)

    // Numbers are typed in the way of the language: 1,5 as well as 1.5.
    function numberOf(text: string): var {
        const trimmed = text.trim().replace(",", ".")
        return trimmed === "" ? (setting.optional ? -1 : NaN) : speed ? Rate.read(Number(trimmed)) : Number(trimmed)
    }
    function textOf(value: var): string {
        if (setting.kind !== "number" && setting.kind !== "real")
            return value ?? ""
        if (Number.isNaN(value))
            return ""
        return setting.optional && !(value >= 0) ? "" : String(Math.round((speed ? Rate.shown(value) : value) * 1000) / 1000).replace(".", Qt.locale().decimalPoint)
    }

    opacity: usable ? 1 : 0.45
    enabled: usable
    spacing: 4

    Loader {
        width: parent.width
        sourceComponent: ({ switch: toggle, choice: choice, lines: lines, action: action })[row.setting.kind] ?? field
    }
    Text {
        textFormat: Text.PlainText
        visible: !!text && ["switch", "lines", "text", "secret", "folder", "file", "choice"].includes(row.setting.kind)
        readonly property real before: row.setting.kind === "switch" ? 28 : row.setting.kind === "lines" ? 0 : row.nameWidth + 8
        anchors { left: parent.left; leftMargin: before }
        width: parent.width - before
        text: Look.lineOf(row.hint)
        color: Look.dim
        font.pixelSize: Look.textSize - 1
        wrapMode: Text.Wrap
    }

    component Name: Text {
        textFormat: Text.PlainText
        width: row.nameWidth
        text: row.setting.name
        color: Look.text
        font.pixelSize: Look.textSize
        wrapMode: Text.Wrap
    }

    Component {
        id: toggle
        LookCheck {
            objectName: row.setting.key
            text: row.setting.name
            checked: !!row.value
            onToggled: row.edited(row.setting.key, checked)
        }
    }
    Component {
        id: field
        Item {
            readonly property bool counts: row.setting.kind === "number" || row.setting.kind === "real"
            readonly property bool chooses: row.setting.kind === "folder" || row.setting.kind === "file"
            implicitHeight: Math.max(Look.control, name.implicitHeight)
            Name { id: name; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
            LookField {
                id: input
                objectName: row.setting.key
                anchors { left: parent.left; leftMargin: row.nameWidth + 8; verticalCenter: parent.verticalCenter }
                width: parent.counts ? 104 : row.setting.kind === "time" ? 70 : parent.width - row.nameWidth - 8 - (parent.chooses ? choose.width + 8 : 0)
                // Not a binding, which would put right a number that is still being typed.
                Component.onCompleted: text = row.textOf(row.value)
                echoMode: row.setting.kind === "secret" ? TextInput.Password : TextInput.Normal
                horizontalAlignment: parent.counts ? Text.AlignRight : Text.AlignLeft
                placeholderText: row.setting.optional ? qsTr("none") : ""
                spoken: row.setting.name
                note: row.hint
                // Also what a test or a program for people who cannot see puts here.
                onTextChanged: if (text !== row.textOf(row.value) || parent.counts && row.numberOf(text) !== row.value) row.edited(row.setting.key, parent.counts ? row.numberOf(text) : text)
            }
            Text {
                textFormat: Text.PlainText
                visible: parent.counts || row.setting.kind === "time"
                anchors { left: input.right; leftMargin: 10; right: parent.right; verticalCenter: parent.verticalCenter }
                text: Look.lineOf(row.hint)
                color: Look.dim
                font.pixelSize: Look.textSize - 1
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }
            LookButton {
                id: choose
                visible: parent.chooses
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                text: qsTr("Choose…")
                onClicked: row.setting.kind === "folder" ? folders.open() : files.open()
            }
            FolderDialog { id: folders; title: row.setting.name; onAccepted: input.text = Paths.local(selectedFolder) }
            FileDialog { id: files; title: row.setting.name; onAccepted: input.text = Paths.local(selectedFile) }
        }
    }
    Component {
        id: choice
        Item {
            implicitHeight: Math.max(Look.control, name.implicitHeight)
            Name { id: name; anchors { left: parent.left; verticalCenter: parent.verticalCenter } }
            LookChoice {
                objectName: row.setting.key
                anchors { left: parent.left; leftMargin: row.nameWidth + 8; right: parent.right; verticalCenter: parent.verticalCenter }
                choices: row.setting.choices
                value: row.value
                opacity: 1
                Accessible.name: row.setting.name
                onChosen: value => row.edited(row.setting.key, value)
            }
        }
    }
    Component {
        id: lines
        Column {
            spacing: 4
            Name { width: parent.width }
            LookArea {
                name: row.setting.name
                width: parent.width
                height: 84
                Component.onCompleted: text = row.value ?? ""
                area.objectName: row.setting.key
                onTextChanged: if (text !== row.value) row.edited(row.setting.key, text)
            }
        }
    }
    Component {
        id: action
        Item {
            implicitHeight: press.height
            LookButton { id: press; anchors { left: parent.left; leftMargin: Math.max(0, Math.min(row.nameWidth + 8, parent.width - width)) } objectName: row.setting.key; text: row.setting.name; onClicked: row.acted(row.setting.key) }
        }
    }
}
