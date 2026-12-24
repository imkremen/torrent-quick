import QtQuick
import QtQuick.Controls.Basic

/** What the keys do, for everyone who does without the mouse. */
LookDialog {
    id: root

    readonly property string control: Qt.platform.os === "osx" ? "⌘" : "Ctrl+"
    readonly property var groups: [
        [qsTr("Everywhere"), [
            ["Tab, Shift+Tab", qsTr("To the next part and back")],
            ["← →", qsTr("Between tabs and titles of columns")],
            [qsTr("Menu key, Shift+F10"), qsTr("Menu of what is chosen")],
            ["Alt+1, 2, 3", qsTr("Torrents, RSS, search")],
            [control + "F", qsTr("To the search")],
            [control + "O", qsTr("Open torrent files")],
            [control + "Shift+O", qsTr("Add links")],
            [control + "Shift+P", qsTr("Pause everything, and go on")],
            [control + ",", qsTr("Settings")],
            [control + "L", qsTr("Lock the window")],
            [control + "Q", qsTr("End the program")],
            ["Esc", qsTr("Close a window or a message")]
        ]],
        [qsTr("Lists"), [
            ["↑ ↓ Page Up, Page Down, Home, End", qsTr("Choose another line")],
            ["Shift+↑ ↓", qsTr("Choose several")],
            [control + "↑ ↓, " + control + qsTr("Space"), qsTr("Go on without choosing; choose or leave out one")],
            [control + "A", qsTr("Choose all")],
            ["Enter", qsTr("As a double click")],
            ["Delete", qsTr("Remove")],
            ["F2", qsTr("Rename")],
            ["← →", qsTr("Close and open folders, or scroll")],
            [qsTr("Space"), qsTr("Tick a file or a rule")],
            [control + qsTr("Space"), qsTr("Several categories, tags or trackers at once; with the mouse %1click").arg(control)]
        ]],
        [qsTr("Titles of columns"), [
            ["Enter", qsTr("Order by it; once more the other way round")],
            ["Shift+← →", qsTr("Narrower and wider")],
            [control + "← →", qsTr("Move the column")]
        ]],
        [qsTr("Between two parts"), [["↑ ↓", qsTr("Make the lower part higher or lower")]]]
    ]

    title: qsTr("Keyboard")
    accept: qsTr("Close")
    refuse: ""
    width: 560

    Item {
        id: page
        width: parent.width
        height: Math.min(lines.height, (root.Overlay.overlay?.height ?? 720) - 200)
        Flickable {
            id: view
            anchors.fill: parent
            contentHeight: lines.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            activeFocusOnTab: contentHeight > height || activeFocus
            Keys.onPressed: event => Look.scroll(view, event)
            ScrollBar.vertical: Bar {}
            Column {
                id: lines
                width: page.width - 14
                spacing: 6
                Repeater {
                    model: root.groups
                    Column {
                        id: group
                        required property var modelData
                        width: lines.width
                        spacing: 6
                        bottomPadding: 6
                        Heading { text: group.modelData[0] }
                        Repeater {
                            model: group.modelData[1]
                            Item {
                                id: line
                                required property var modelData
                                width: group.width
                                height: Math.max(what.height, which.height)
                                Text { id: which; textFormat: Text.PlainText; anchors.left: parent.left; horizontalAlignment: Text.AlignLeft; width: parent.width * 0.42; wrapMode: Text.Wrap; text: line.modelData[0]; color: Look.text; font { pixelSize: Look.textSize; weight: Font.DemiBold } }
                                Text { id: what; textFormat: Text.PlainText; anchors.right: parent.right; width: parent.width * 0.55; wrapMode: Text.Wrap; text: line.modelData[1]; color: Look.text; font.pixelSize: Look.textSize }
                            }
                        }
                    }
                }
            }
        }
        Rectangle { anchors { fill: parent; margins: -4 } visible: view.activeFocus && Look.keys; color: "transparent"; radius: Look.radius; border { width: 2; color: Look.accent } }
    }
}
