import QtQuick
import QtQuick.Dialogs

/** The path of a folder, typed or chosen. */
Item {
    id: line

    property alias text: field.text
    property alias placeholderText: field.placeholderText
    property alias field: field
    property string name

    /** Earlier folders to choose from. */
    property var recent: []

    signal edited

    width: parent?.width ?? 0
    implicitHeight: Look.control
    opacity: enabled ? 1 : 0.45

    LookField {
        id: field
        anchors { left: parent.left; right: choose.left; rightMargin: 8 }
        readonly property int beside: line.recent.length > 0 ? 30 : 10
        leftPadding: Look.mirrored ? beside : 10
        rightPadding: Look.mirrored ? 10 : beside
        spoken: line.name
        onTextEdited: line.edited()
    }
    ToolAction {
        visible: line.recent.length > 0
        anchors { right: field.right; rightMargin: 2; verticalCenter: parent.verticalCenter }
        scale: 0.8
        glyph: "chevron"
        text: qsTr("Earlier folders")
        onClicked: earlier.popupUnder(field)
    }
    LookMenu {
        id: earlier
        width: field.width
        Repeater {
            model: line.recent
            LookMenuItem {
                required property string modelData
                text: modelData
                onTriggered: { field.text = modelData; line.edited() }
            }
        }
    }
    LookButton {
        id: choose
        anchors.right: parent.right
        opacity: 1
        text: qsTr("Choose…")
        onClicked: folders.open()
    }
    FolderDialog {
        id: folders
        title: line.name
        onAccepted: {
            field.text = Paths.local(selectedFolder)
            line.edited()
        }
    }
}
