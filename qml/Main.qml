import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts

ApplicationWindow {
    id: window

    required property Engine engine
    property string look
    property string scheme

    width: 1180
    height: 720
    minimumWidth: 640
    minimumHeight: 400
    visible: true
    title: qsTr("Torrents")
    color: Look.window

    Component.onCompleted: {
        Look.wantedName = look
        Look.wantedScheme = scheme
        table.forceActiveFocus()
    }

    Shortcut { sequences: [StandardKey.Find]; onActivated: { search.forceActiveFocus(); search.selectAll() } }
    Shortcut { sequences: [StandardKey.Delete]; enabled: table.activeFocus && window.engine.selection.count > 0; onActivated: sure.open() }

    RowLayout {
        id: tools
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 8 }
        spacing: 2

        ToolAction { glyph: "list-add"; text: qsTr("Add"); onClicked: window.engine.add() }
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
                engine: window.engine
                visible: window.engine.selection.count > 0
                SplitView.preferredHeight: 170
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

    Dialog {
        id: sure
        objectName: "sure"
        anchors.centerIn: parent
        width: 380
        modal: true
        padding: 20
        onClosed: table.forceActiveFocus()

        background: Rectangle { radius: Look.radius + 6; color: Look.raised; border.color: Look.line }
        contentItem: Column {
            spacing: 18
            Text {
                width: parent.width
                text: qsTr("Remove %1 torrent(s) from the list?").arg(window.engine.selection.count)
                color: Look.text
                wrapMode: Text.Wrap
                font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
            }
            Row {
                anchors.right: parent.right
                spacing: 8
                Repeater {
                    model: [qsTr("Cancel"), qsTr("Remove")]
                    AbstractButton {
                        id: choice
                        required property int index
                        required property string modelData
                        implicitWidth: 100
                        implicitHeight: Look.control
                        focus: index === 0
                        Keys.onReturnPressed: clicked()
                        onClicked: {
                            if (index === 1)
                                window.engine.removeSelected()
                            sure.close()
                        }
                        background: Rectangle {
                            radius: Look.buttonRadius
                            color: choice.index === 1 ? Look.accent : Look.field
                            border.color: choice.index === 1 ? "transparent" : Look.outline
                            Rectangle { anchors.fill: parent; radius: parent.radius; color: choice.down ? Look.pressed : choice.hovered ? Look.hover : "transparent"; border { width: choice.visualFocus ? 2 : 0; color: Look.text } }
                        }
                        contentItem: Text {
                            text: choice.modelData
                            color: choice.index === 1 ? Look.accentInk : Look.text
                            font.pixelSize: Look.textSize
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
            }
        }
    }
}
