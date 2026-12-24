import QtQuick
import QtQuick.Controls.Basic
import Qt.labs.qmlmodels

/** The torrents: any number of them, with columns that can be ordered by, moved, resized and hidden. */
FocusScope {
    id: root

    required property Engine engine
    readonly property RowSelection selection: engine.list.selection
    readonly property TorrentModel torrents: engine.list.torrents
    // As the titles are in English; longer ones get the room they need.
    readonly property var leastWidths: [300, 86, 130, 110, 84, 80, 100, 100, 92, 64, 96, 130
        , 64, 86, 120, 130, 130, 240, 110, 110, 100, 100, 120, 110, 100, 110, 220, 220, 100, 84, 140, 110, 100, 90, 280, 280, 110, 70]
    readonly property var usualWidths: leastWidths.map((width, column) => Math.max(width, Math.ceil(measure.advanceWidth(torrents.title(column))) + 33))
    FontMetrics { id: measure; font { pixelSize: Look.textSize - 1; weight: Font.DemiBold } }
    readonly property var usuallyHidden: usualWidths.map((width, column) => column === 9 || column >= 12)
    property var hidden: usuallyHidden.slice() // by column
    property var widths: usualWidths.slice() // by column, also of hidden ones
    readonly property int headerHeight: Look.row + 2

    property bool stripes: true
    property bool colourful: true

    signal menuWanted
    signal doubleClicked

    // The view counts columns as they stand on the screen: that is a "place". What stands there, the model knows.
    function placeOf(column: int): int {
        return torrents.columnOrder.indexOf(column)
    }
    function applyWidths() {
        torrents.hiddenColumns = hidden.reduce((all, one, column) => one ? all.concat([column]) : all, [])
        torrents.columnOrder.forEach((column, place) => table.setColumnWidth(place, hidden[column] ? 0 : widths[column]))
    }
    function setWidth(column: int, width: real) {
        widths[column] = Math.max(40, width)
        table.setColumnWidth(placeOf(column), widths[column])
    }
    function setHidden(column: int, value: bool) {
        const next = hidden.slice()
        next[column] = value
        hidden = next
        applyWidths()
        table.forceLayout()
        if (!value)
            torrents.readAgain(table.topRow, table.bottomRow) // nobody told of changes in it
    }
    function moveColumn(from: int, to: int) {
        if (from < 0 || to < 0 || from === to)
            return
        const next = Array.from(torrents.columnOrder)
        next.splice(to, 0, next.splice(from, 1)[0])
        torrents.columnOrder = next
        applyWidths()
        // Cells already on the screen otherwise keep what they showed. Telling of all rows would take too long.
        table.forceLayout()
        torrents.readAgain(table.topRow, table.bottomRow)
    }
    /** The place under a point of the header, or -1. */
    function placeAt(x: real): int {
        const at = x + table.contentX
        let edge = 0
        for (let place = 0; place < table.columns; ++place) {
            edge += Math.max(0, table.explicitColumnWidth(place))
            if (at < edge)
                return place
        }
        return table.columns - 1
    }
    function edgeOf(place: int): real {
        let edge = -table.contentX
        for (let one = 0; one < place; ++one)
            edge += Math.max(0, table.explicitColumnWidth(one))
        return edge
    }

    Component.onCompleted: applyWidths()

    /** What to keep until the next start. */
    function layout(): var {
        return {
            widths: widths, hidden: hidden,
            order: Array.from(torrents.columnOrder), by: torrents.orderColumn, descending: torrents.descending
        }
    }
    function setLayout(kept: var) {
        const count = usualWidths.length
        const known = kept?.widths?.length
        // Another version may have had fewer columns: the others are added as they usually are.
        if (!(known > 0 && known <= count) || kept.hidden?.length !== known)
            return
        widths = usualWidths.map((width, column) => column < known ? Math.max(40, kept.widths[column]) : width)
        hidden = usuallyHidden.map((value, column) => column < known ? !!kept.hidden[column] : value)
        const order = Array.from(kept.order ?? [])
        torrents.columnOrder = order.concat(usualWidths.map((width, column) => column).slice(order.length))
        applyWidths()
        if (kept.by >= 0 && kept.by < count) {
            if (torrents.orderColumn !== kept.by)
                torrents.orderBy(kept.by)
            if (torrents.descending !== kept.descending)
                torrents.orderBy(kept.by)
        }
    }
    function rowAt(y: real): int {
        const row = Math.floor((y + table.contentY) / Look.row)
        return row >= 0 && row < table.rows ? row : -1
    }
    function show(row: int) {
        if (row >= 0)
            table.positionViewAtRow(row, TableView.Contain)
    }

    Rectangle {
        anchors.fill: parent
        color: Look.list
    }

    HorizontalHeaderView {
        id: header
        objectName: "header"

        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: root.headerHeight
        syncView: table
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        acceptedButtons: Qt.NoButton
        resizableColumns: false // done below, together with the moving

        // Where a title is being dragged from and to.
        property int from: -1
        property int to: -1

        delegate: Item {
            id: title

            required property string display
            required property bool numeric
            required property int kind
            readonly property bool ordered: root.torrents.orderColumn === kind

            implicitWidth: 60
            implicitHeight: root.headerHeight
            Accessible.role: Accessible.ColumnHeader
            Accessible.name: display

            Rectangle { anchors.fill: parent; color: header.from >= 0 && header.from === root.placeOf(title.kind) ? Look.pressed : hover.hovered && header.from < 0 ? Look.hover : "transparent" }
            Text {
                textFormat: Text.PlainText
                anchors { fill: parent; leftMargin: 10; rightMargin: title.ordered ? 22 : 10 }
                text: title.display
                color: title.ordered ? Look.text : Look.dim
                font { pixelSize: Look.textSize - 1; weight: title.ordered ? Font.DemiBold : Font.Normal }
                horizontalAlignment: title.numeric ? Text.AlignRight : Text.AlignLeft
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            Glyph {
                visible: title.ordered
                anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
                size: 12
                name: root.torrents.descending ? "go-down" : "go-up"
            }
            Rectangle {
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: edge.active ? 2 : 1
                height: 16
                color: edge.active ? Look.accent : Look.line
            }
            HoverHandler { id: hover }
            DragHandler {
                target: null
                xAxis.enabled: true
                yAxis.enabled: false
                dragThreshold: 8
                enabled: !edge.active
                onActiveChanged: {
                    if (active) {
                        header.from = root.placeOf(title.kind)
                        header.to = header.from
                    } else {
                        const [from, to] = [header.from, header.to]
                        header.from = header.to = -1
                        root.moveColumn(from, to)
                    }
                }
                onCentroidChanged: {
                    if (active)
                        header.to = root.placeAt(title.mapToItem(root, centroid.position.x, 0).x)
                }
            }
            TapHandler { onTapped: root.torrents.orderBy(title.kind) }
            TapHandler { acceptedButtons: Qt.RightButton; onTapped: columns.popup() }

            // The right edge, for the width. A MouseArea keeps the press to itself, so the title does not order or move.
            MouseArea {
                id: edge
                property bool active: false
                property real from
                property real start

                anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                width: 8
                cursorShape: Qt.SplitHCursor
                preventStealing: true
                onPressed: mouse => {
                    active = true
                    from = mapToItem(root, mouse.x, 0).x
                    start = title.width
                }
                onPositionChanged: mouse => root.setWidth(title.kind, start + mapToItem(root, mouse.x, 0).x - from)
                onReleased: active = false
                onCanceled: active = false
                onDoubleClicked: root.setWidth(title.kind, root.usualWidths[title.kind])
            }
        }
    }
    Rectangle {
        visible: header.to >= 0 && header.to !== header.from
        x: Math.max(0, root.edgeOf(header.to > header.from ? header.to + 1 : header.to) - 1)
        z: 1
        width: 3
        height: root.headerHeight
        radius: 1.5
        color: Look.accent
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; top: header.bottom }
        height: 1
        color: Look.line
    }

    Item {
        id: area

        anchors { fill: parent; topMargin: root.headerHeight + 1 }
        clip: true

        // The panel below may come to lie over the row that has just been clicked. That is moved up a little later:
        // at once, the second click of two would meet another row.
        property real before: 0
        onHeightChanged: {
            const foot = (root.selection.currentRow + 1) * Look.row - table.contentY
            if (height < before && foot > height && foot <= before + Look.row && root.selection.count > 0)
                uncover.restart()
            before = height
        }
        Timer { id: uncover; interval: Application.styleHints.mouseDoubleClickInterval; onTriggered: root.show(root.selection.currentRow) }

        // The grounds of rows reach over the whole width, so they lie under the table and not in its cells.
        // There are only as many as fit on the screen; they change their row while the list is scrolled.
        Repeater {
            model: Math.ceil(area.height / Look.row) + 1

            Rectangle {
                required property int index
                readonly property int row: Math.floor(table.contentY / Look.row) + index
                readonly property bool chosen: root.selection.revision >= 0 && root.selection.contains(row)

                visible: row >= 0 && row < table.rows
                x: 4
                y: row * Look.row - table.contentY + (Look.fullSelection ? 0 : 1)
                width: area.width - 8
                height: Look.row - (Look.fullSelection ? 0 : 2)
                radius: Look.radius
                color: chosen ? (Look.fullSelection && !root.activeFocus ? Look.marked : Look.selected)
                    : row === pointer.row ? Look.hover : row % 2 && root.stripes ? Look.stripe : "transparent"

                Rectangle {
                    visible: parent.chosen && !Look.fullSelection
                    width: 3
                    height: 14
                    radius: 1.5
                    anchors.verticalCenter: parent.verticalCenter
                    color: Look.accent
                }
            }
        }

        TableView {
            id: table
            objectName: "table"

            anchors.fill: parent
            model: root.torrents
            selectionModel: root.selection
            selectionBehavior: TableView.SelectionDisabled // the clicks are handled below
            keyNavigationEnabled: false
            pointerNavigationEnabled: false
            acceptedButtons: Qt.NoButton
            boundsBehavior: Flickable.StopAtBounds
            resizableColumns: false
            reuseItems: true
            rowHeightProvider: () => Look.row
            ScrollBar.vertical: Bar { objectName: "bar" }
            ScrollBar.horizontal: Bar {}

            delegate: DelegateChooser {
                role: "kind"
                DelegateChoice {
                    roleValue: 0
                    Item {
                        id: nameCell
                        required property string display
                        required property int torrentState
                        required property bool selected
                        readonly property bool filled: selected && Look.fullSelection && root.activeFocus

                        Glyph {
                            id: sign
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            name: Look.stateIcons[nameCell.torrentState]
                            color: nameCell.filled ? Look.selectedInk : root.colourful ? Look.states[nameCell.torrentState] : Look.dim
                        }
                        Text {
                            anchors { left: sign.right; leftMargin: 8; right: parent.right; rightMargin: 8 }
                            height: parent.height
                            text: nameCell.display
                            color: nameCell.filled ? Look.selectedInk : Look.text
                            font.pixelSize: Look.textSize
                            textFormat: Text.PlainText
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideMiddle
                        }
                    }
                }
                DelegateChoice {
                    roleValue: 2
                    Item {
                        id: progressCell
                        required property string display
                        required property real progress
                        required property int torrentState
                        required property bool selected
                        readonly property bool filled: selected && Look.fullSelection && root.activeFocus

                        Rectangle {
                            id: track
                            anchors { left: parent.left; leftMargin: 10; right: percent.left; rightMargin: 6; verticalCenter: parent.verticalCenter }
                            height: 4
                            radius: 2
                            color: progressCell.filled ? Look.tint(Look.selectedInk, 0.3) : Look.tint(Look.text, 0.14)

                            Rectangle {
                                width: Math.max(parent.width * progressCell.progress, progressCell.progress > 0 ? 4 : 0)
                                height: 4
                                radius: 2
                                color: progressCell.filled ? Look.selectedInk
                                    : progressCell.torrentState === 7 ? Look.states[7]
                                    : progressCell.torrentState === 3 ? Look.dim : Look.accent
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            id: percent
                            anchors { right: parent.right; rightMargin: 8 }
                            width: 44
                            height: parent.height
                            text: progressCell.display
                            color: progressCell.filled ? Look.selectedInk : Look.dim
                            font.pixelSize: Look.textSize - 1
                            horizontalAlignment: Text.AlignRight
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                }
                DelegateChoice {
                    Text {
                        required property string display
                        required property bool numeric
                        required property bool selected
                        required property int kind
                        required property int torrentState

                        leftPadding: 10
                        rightPadding: 10
                        text: display
                        textFormat: Text.PlainText
                        color: selected && Look.fullSelection && root.activeFocus ? Look.selectedInk
                            : kind === 3 && root.colourful ? Look.states[torrentState] : Look.text
                        font.pixelSize: Look.textSize
                        horizontalAlignment: numeric ? Text.AlignRight : Text.AlignLeft
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }
            }
        }

        // One area for all rows is lighter than handlers in every cell.
        MouseArea {
            id: pointer
            objectName: "pointer"

            property int row: -1

            anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPositionChanged: mouse => {
                row = root.rowAt(mouse.y)
                if (pressedButtons & Qt.LeftButton && row >= 0 && row !== root.selection.currentRow) {
                    root.selection.click(row, false, true)
                    root.show(row)
                }
            }
            onExited: row = -1
            onPressed: mouse => {
                root.forceActiveFocus()
                const row = root.rowAt(mouse.y)
                if (mouse.button === Qt.RightButton)
                    root.selection.press(row)
                else
                    root.selection.click(row, mouse.modifiers & Qt.ControlModifier, mouse.modifiers & Qt.ShiftModifier)
            }
            onDoubleClicked: mouse => { if (mouse.button === Qt.LeftButton && root.rowAt(mouse.y) >= 0) root.doubleClicked() }
            onClicked: mouse => {
                if (mouse.button === Qt.RightButton && root.selection.count > 0)
                    root.menuWanted()
            }
        }
        Connections {
            target: table
            function onContentYChanged() { pointer.row = pointer.containsMouse ? root.rowAt(pointer.mouseY) : -1 }
        }

        Text {
            textFormat: Text.PlainText
            anchors.centerIn: parent
            visible: table.rows === 0
            text: !root.engine.ready ? qsTr("Loading…") : root.torrents.search ? qsTr("Nothing found") : root.torrents.filter === 0 ? qsTr("No torrents yet. Drop a torrent file here or press +.") : qsTr("No torrents here")
            color: Look.dim
            font.pixelSize: Look.textSize + 2
        }
    }

    Keys.onPressed: event => {
        const page = Math.max(1, Math.floor(area.height / Look.row) - 1)
        const steps = { [Qt.Key_Up]: -1, [Qt.Key_Down]: 1, [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page, [Qt.Key_Home]: -table.rows, [Qt.Key_End]: table.rows }
        if (event.key in steps) {
            selection.move(steps[event.key], event.modifiers & Qt.ShiftModifier)
            show(selection.currentRow)
        } else if (event.matches(StandardKey.SelectAll)) {
            selection.all()
        } else {
            return
        }
        event.accepted = true
    }

    LookMenu {
        id: columns
        objectName: "columns"

        Repeater {
            model: root.usualWidths.length - 1

            LookMenuItem {
                required property int index
                text: root.torrents.title(index + 1)
                checkable: true
                checked: !root.hidden[index + 1]
                onTriggered: root.setHidden(index + 1, !checked)
            }
        }
    }
}
