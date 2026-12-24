import QtQuick
import QtQuick.Controls.Basic

/** The files of a torrent: what to download, and what first. */
FocusScope {
    id: root

    required property Engine engine
    property FileModel files: engine.list.files
    /** They belong to a torrent not yet added: nothing is downloaded, opened or renamed. */
    property bool fresh: false
    property string empty: qsTr("The files are not known yet")

    ListView {
        id: list
        objectName: root.fresh ? "newList" : "files"

        anchors.fill: parent
        model: root.files
        focus: true
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        highlightMoveDuration: 0
        highlightResizeDuration: 0
        reuseItems: true
        activeFocusOnTab: count > 0 || activeFocus
        onActiveFocusChanged: if (activeFocus && currentIndex < 0 && count > 0) currentIndex = 0
        ScrollBar.vertical: Bar {}

        // As in every tree.
        Keys.onPressed: event => {
            const [row, folder, open] = [currentIndex, root.files.isFolder(currentIndex), root.files.isOpen(currentIndex)]
            const page = Math.max(1, Math.floor(height / Look.row) - 1)
            const to = ({ [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1, [Qt.Key_PageUp]: row - page, [Qt.Key_PageDown]: row + page })[event.key]
            if (to !== undefined)
                currentIndex = Math.max(0, Math.min(count - 1, to))
            else if (row < 0)
                return
            else if (Look.menuKey(event))
                menu.ask(row)
            else if (event.key === Qt.Key_Space)
                root.files.toggle(row)
            else if (event.key === Look.forth && folder && !open || (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && folder)
                root.files.fold(row, !open)
            else if (event.key === Look.forth && folder)
                currentIndex = row + 1
            else if (event.key === Look.back && open)
                root.files.fold(row, false)
            else if (event.key === Look.back && root.files.parentOf(row) >= 0)
                currentIndex = root.files.parentOf(row)
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && !root.fresh)
                root.engine.list.openFile(row)
            else if (event.key === Qt.Key_F2 && !root.fresh) {
                menu.row = row
                renaming.open()
            } else
                return
            event.accepted = true
        }

        delegate: Item {
            id: line

            required property int index
            required property string name
            required property int depth
            required property bool folder
            required property bool open
            required property string size
            required property real progress
            required property string percent
            required property int tick
            required property int priority
            required property string priorityName
            // Where there is little room the name is what matters.
            readonly property bool bars: !root.fresh && width >= 540
            readonly property bool current: ListView.isCurrentItem && list.activeFocus

            width: ListView.view.width
            height: Look.row
            Accessible.role: Accessible.CheckBox
            Accessible.name: name
            Accessible.checked: tick === 2

            Rectangle {
                anchors { fill: parent; leftMargin: 8; rightMargin: 12; topMargin: 1; bottomMargin: 1 }
                radius: Look.radius
                color: line.current ? Look.marked : hover.hovered ? Look.hover : "transparent"
                border { width: line.current && Look.keys ? 2 : 0; color: Look.accent }
            }
            HoverHandler { id: hover }
            TapHandler {
                onTapped: {
                    list.forceActiveFocus()
                    list.currentIndex = line.index
                }
                onDoubleTapped: line.folder ? root.files.fold(line.index, !line.open) : root.fresh || root.engine.list.openFile(line.index)
            }
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: menu.ask(line.index)
            }

            Item {
                id: arrow
                anchors { left: parent.left; leftMargin: 12 + line.depth * 18 }
                width: 18
                height: parent.height
                visible: line.folder
                Glyph { anchors.centerIn: parent; size: 12; name: "chevron"; color: Look.dim; rotation: line.open ? 0 : Look.mirrored ? 90 : -90 }
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.files.fold(line.index, !line.open) }
            }
            Tick {
                id: tick
                anchors { left: arrow.left; leftMargin: 20; verticalCenter: parent.verticalCenter }
                value: line.tick
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.files.toggle(line.index) }
            }
            Glyph {
                id: sign
                anchors { left: tick.right; leftMargin: 8; verticalCenter: parent.verticalCenter }
                visible: line.folder
                name: "directory"
                color: Look.dim
            }
            Text {
                anchors { left: line.folder ? sign.right : tick.right; leftMargin: 8; right: size.left; rightMargin: 8 }
                height: parent.height
                text: line.name
                textFormat: Text.PlainText
                color: line.tick ? Look.text : Look.dim
                font.pixelSize: Look.textSize
                horizontalAlignment: Text.AlignLeft
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideMiddle
            }
            Text {
                textFormat: Text.PlainText
                id: size
                anchors { right: line.bars ? track.left : priority.left; rightMargin: 16 }
                visible: line.width >= 360
                width: visible ? 80 : 0
                height: parent.height
                text: line.size
                color: Look.text
                font.pixelSize: Look.textSize - 1
                horizontalAlignment: Text.AlignRight
                verticalAlignment: Text.AlignVCenter
            }
            Rectangle {
                id: track
                visible: line.bars
                anchors { right: percent.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                width: 70
                height: 4
                radius: 2
                color: Look.tint(Look.text, 0.14)
                Rectangle {
                    anchors.left: parent.left
                    width: Math.max(parent.width * line.progress, line.progress > 0 ? 4 : 0)
                    height: 4
                    radius: 2
                    color: line.tick ? Look.accent : Look.dim
                }
            }
            Text {
                textFormat: Text.PlainText
                id: percent
                anchors { right: priority.left; rightMargin: 16 }
                visible: line.bars
                width: 46
                height: parent.height
                text: line.percent
                color: Look.dim
                font.pixelSize: Look.textSize - 1
                horizontalAlignment: Text.AlignRight
                verticalAlignment: Text.AlignVCenter
            }
            // A button that shows itself as one only under the pointer, like the rest of the line.
            AbstractButton {
                id: priority
                anchors { right: parent.right; rightMargin: 20; verticalCenter: parent.verticalCenter }
                width: 90
                height: parent.height - 6
                focusPolicy: Qt.NoFocus
                text: line.priorityName
                Accessible.name: qsTr("Priority: %1").arg(text)
                onClicked: menu.ask(line.index)
                background: Rectangle { radius: Look.radius; color: priority.down ? Look.pressed : priority.hovered ? Look.hover : "transparent" }
                contentItem: Text {
                    textFormat: Text.PlainText
                    leftPadding: 8
                    rightPadding: 8
                    horizontalAlignment: Text.AlignLeft
                    text: priority.text
                    color: line.priority === FileModel.High || line.priority === FileModel.Highest ? Look.states[0] : line.priority === FileModel.Skip ? Look.dim : Look.text
                    font.pixelSize: Look.textSize - 1
                    verticalAlignment: Text.AlignVCenter
                }
                Glyph { anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } size: 10; name: "chevron"; color: Look.dim }
            }
        }
    }

    Text {
        textFormat: Text.PlainText
        anchors.centerIn: parent
        visible: list.count === 0
        text: root.empty
        color: Look.dim
        font.pixelSize: Look.textSize
    }

    LookMenu {
        id: menu
        objectName: root.fresh ? "newFileMenu" : "fileMenu"

        property int row: -1

        function ask(row: int) {
            list.forceActiveFocus()
            list.currentIndex = row
            menu.row = row
            openAt(list.currentItem)
        }

        LookMenuItem { visible: !root.fresh; text: qsTr("Open"); onTriggered: root.engine.list.openFile(menu.row) }
        LookMenuItem { visible: !root.fresh; text: qsTr("Show in the folder"); onTriggered: root.engine.list.openFile(menu.row, true) }
        LookMenuItem { visible: !root.fresh; text: qsTr("Rename…"); onTriggered: renaming.open() }
        LookSeparator { visible: !root.fresh; height: visible ? implicitHeight : 0 }
        LookMenuItem { text: qsTr("Highest"); onTriggered: root.files.setPriority(menu.row, FileModel.Highest) }
        LookMenuItem { text: qsTr("High"); onTriggered: root.files.setPriority(menu.row, FileModel.High) }
        LookMenuItem { text: qsTr("Normal"); onTriggered: root.files.setPriority(menu.row, FileModel.Normal) }
        LookMenuItem { text: qsTr("Do not download"); onTriggered: root.files.setPriority(menu.row, FileModel.Skip) }
    }

    LookDialog {
        id: renaming
        objectName: "renameFile"
        title: qsTr("Rename")
        accept: qsTr("Save")
        ready: fileName.text.trim().length > 0
        check: () => root.engine.list.renameFile(menu.row, fileName.text)
        onAboutToShow: fileName.text = root.files.pathOf(menu.row).split("/").pop()
        onOpened: {
            fileName.forceActiveFocus()
            // Mostly only the name is meant, not the ending.
            const end = fileName.text.lastIndexOf(".")
            fileName.select(0, end > 0 && !root.files.isFolder(menu.row) ? end : fileName.text.length)
        }
        LookField { id: fileName; objectName: "fileName"; width: parent.width; spoken: qsTr("Name"); onAccepted: if (renaming.ready) renaming.accept_() }
    }
}
