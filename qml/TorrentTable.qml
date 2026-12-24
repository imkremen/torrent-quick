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
    property int moves: 0 // the view does not tell of the widths of its columns
    property int resized: -1 // the column whose width is being dragged

    property bool stripes: true
    property bool colourful: true

    /** Where a menu for the current row belongs when the keyboard asks for it. */
    readonly property Item markOfCurrent: mark
    activeFocusOnTab: true

    signal menuWanted
    signal doubleClicked

    // The view counts columns as they stand on the screen: that is a "place". What stands there, the model knows.
    // It cannot begin at the right, so where that is wanted, the places are given to the columns the other way round.
    function placeOf(column: int): int {
        return torrents.columnOrder.indexOf(column)
    }
    function inOrder(order: var): var {
        return Look.mirrored ? Array.from(order).reverse() : Array.from(order)
    }
    /** The view only guesses the width of columns it has not made yet, which is too little to keep the right end in its place. */
    function measureAll() {
        if (!Look.mirrored)
            return
        table.contentWidth = widths.reduce((sum, width, column) => sum + (hidden[column] ? 0 : width), 0)
        table.leftMargin = Math.max(0, table.width - table.contentWidth) // few columns stand at the right too
        table.keep()
    }
    function applyWidths() {
        torrents.hiddenColumns = hidden.reduce((all, one, column) => one ? all.concat([column]) : all, [])
        torrents.columnOrder.forEach((column, place) => table.setColumnWidth(place, hidden[column] ? 0 : widths[column]))
        measureAll()
        ++moves
    }
    function setWidth(column: int, width: real) {
        widths[column] = Math.max(40, width)
        table.setColumnWidth(placeOf(column), widths[column])
        measureAll()
        ++moves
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

    Component.onCompleted: {
        if (Look.mirrored)
            torrents.columnOrder = inOrder(usualWidths.map((width, column) => column))
        applyWidths()
    }

    /** What to keep until the next start. */
    function layout(): var {
        return {
            widths: widths, hidden: hidden,
            order: inOrder(torrents.columnOrder), by: torrents.orderColumn, descending: torrents.descending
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
        torrents.columnOrder = inOrder(order.concat(usualWidths.map((width, column) => column).slice(order.length)))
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
        activeFocusOnTab: true

        // The place the keyboard is at.
        property int at: 0
        onActiveFocusChanged: {
            if (activeFocus)
                go(Math.max(0, root.placeOf(root.torrents.orderColumn)), 1)
            else
                focus = false // so that the table is given to the rows, not to this
        }
        function go(to: int, by: int) {
            while (to >= 0 && to < table.columns && root.hidden[root.torrents.columnOrder[to]])
                to += by
            if (to < 0 || to >= table.columns)
                return
            at = to
            const [left, right] = [root.edgeOf(to) + table.contentX, root.edgeOf(to + 1) + table.contentX]
            table.contentX = Math.max(-table.leftMargin, Math.min(left, Math.max(table.contentX, right - table.width)))
        }
        Keys.onPressed: event => {
            const by = ({ [Qt.Key_Left]: -1, [Qt.Key_Right]: 1 })[event.key]
            const column = root.torrents.columnOrder[at]
            if (by && event.modifiers & Qt.ShiftModifier) {
                root.setWidth(column, root.widths[column] + (event.key === Look.forth ? 16 : -16))
            } else if (by && event.modifiers & Qt.ControlModifier) {
                let to = at + by
                while (to >= 0 && to < table.columns && root.hidden[root.torrents.columnOrder[to]])
                    to += by
                if (to >= 0 && to < table.columns) {
                    root.moveColumn(at, to)
                    go(to, by)
                }
            } else if (by) {
                go(at + by, by)
            } else if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                const left = (event.key === Qt.Key_Home) !== Look.mirrored
                go(left ? 0 : table.columns - 1, left ? 1 : -1)
            } else if ([Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key)) {
                root.torrents.orderBy(column)
            } else if (Look.menuKey(event)) {
                columns.openAt(place)
            } else if (event.key === Qt.Key_Down) {
                focus = false
            } else {
                return
            }
            event.accepted = true
        }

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
                width: root.resized === title.kind ? 2 : 1
                height: 16
                color: root.resized === title.kind ? Look.accent : Look.line
            }
            HoverHandler { id: hover }
            DragHandler {
                target: null
                xAxis.enabled: true
                yAxis.enabled: false
                dragThreshold: 8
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
        }
    }
    // The ends of the titles, for the width. They are not in the titles, because the view may give those to other columns while one is dragged.
    // A MouseArea keeps the press to itself, so the title does not order or move.
    Item {
        anchors.fill: header
        clip: true
        Repeater {
            model: root.usualWidths.length
            MouseArea {
                required property int index
                readonly property int at: root.placeOf(index)
                property real from
                property real start

                visible: !root.hidden[index]
                x: root.moves, Look.mirrored ? root.edgeOf(at) : root.edgeOf(at + 1) - width
                width: 8
                height: root.headerHeight
                cursorShape: Qt.SplitHCursor
                preventStealing: true
                onPressed: mouse => {
                    root.resized = index
                    from = mapToItem(root, mouse.x, 0).x
                    start = root.widths[index]
                }
                onPositionChanged: mouse => root.setWidth(index, start + (mapToItem(root, mouse.x, 0).x - from) * (Look.mirrored ? -1 : 1))
                onReleased: root.resized = -1
                onCanceled: root.resized = -1
                onDoubleClicked: root.setWidth(index, root.usualWidths[index])
            }
        }
    }
    Rectangle {
        id: place
        visible: header.activeFocus && Look.keys
        x: root.moves, root.edgeOf(header.at)
        z: 1
        width: root.moves, root.edgeOf(header.at + 1) - root.edgeOf(header.at)
        height: root.headerHeight
        color: "transparent"
        radius: Look.radius
        border { width: 2; color: Look.accent }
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
                    anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                    color: Look.accent
                }
            }
        }

        TableView {
            id: table
            objectName: "table"

            // Where the columns begin at the right, that end stays where it is when a width changes.
            property real scrolled: 0
            property bool keeping: false
            function keep() {
                keeping = true
                contentX = Math.max(-leftMargin, contentWidth - width - scrolled)
                keeping = false
            }
            onContentXChanged: if (Look.mirrored && !keeping) scrolled = Math.max(0, contentWidth - width - contentX)
            onWidthChanged: root.measureAll()

            anchors.fill: parent
            model: root.torrents
            selectionModel: root.selection
            selectionBehavior: TableView.SelectionDisabled // the clicks are handled below
            activeFocusOnTab: false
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
                            anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }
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
                            horizontalAlignment: Text.AlignLeft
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
                                anchors.left: parent.left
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
        // Where the keyboard is, also when that row is not selected.
        Rectangle {
            id: mark
            readonly property bool known: root.selection.currentRow >= 0
            y: known ? root.selection.currentRow * Look.row - table.contentY : 0
            z: 2
            width: parent.width
            height: Look.row
            visible: root.activeFocus && !header.activeFocus && Look.keys
            color: "transparent"
            radius: Look.radius
            border { width: 2; color: Look.accent }
        }
        MouseArea {
            id: pointer
            objectName: "pointer"

            property int row: -1
            // Moved up or down from a row that was not selected, the mouse selects more of them; otherwise it carries the selected ones along.
            property point start
            property bool alone: false // whether a click without a move leaves only this row
            property bool held: false // whether the row was selected before
            property bool settled: false
            property bool carried: false

            anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
            hoverEnabled: true
            cursorShape: !root.carrying ? Qt.ArrowCursor : root.target ? Qt.DragMoveCursor : Qt.ForbiddenCursor
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPositionChanged: mouse => {
                if (pressedButtons & Qt.LeftButton && !settled) {
                    const [x, y] = [Math.abs(mouse.x - start.x), Math.abs(mouse.y - start.y)]
                    if (Math.max(x, y) < Application.styleHints.startDragDistance)
                        return
                    settled = true
                    root.carrying = root.selection.contains(root.rowAt(start.y)) && !(mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier)) && (held || x > y)
                    carried = root.carrying
                }
                if (pressedButtons & Qt.LeftButton && carried && !root.carrying)
                    return // given up with Escape
                if (root.carrying) {
                    row = -1
                    load.at = mapToItem(null, mouse.x, mouse.y)
                    root.carried(mapToItem(root, mouse.x, mouse.y))
                    return
                }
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
                start = Qt.point(mouse.x, mouse.y)
                settled = mouse.button !== Qt.LeftButton || row < 0
                carried = false
                held = row >= 0 && root.selection.contains(row)
                alone = held && root.selection.count > 1 && mouse.button === Qt.LeftButton && !(mouse.modifiers & (Qt.ControlModifier | Qt.ShiftModifier))
                if (alone)
                    return // they may be about to be carried
                if (mouse.button === Qt.RightButton)
                    root.selection.press(row)
                else
                    root.selection.click(row, mouse.modifiers & Qt.ControlModifier, mouse.modifiers & Qt.ShiftModifier)
            }
            onReleased: mouse => {
                if (root.carrying) {
                    root.carrying = false
                    if (root.target)
                        root.dropped()
                } else if (alone && !settled) {
                    root.selection.click(root.rowAt(start.y), false, false)
                }
                settled = true
                alone = false
            }
            onCanceled: { root.carried(null); root.carrying = false }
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

    /** The selected torrents are on their way with the mouse; the place is one of this item, or nothing when they are not. */
    signal carried(place: var)
    signal dropped()
    property bool carrying: false
    /** Whether they can be dropped where they are. */
    property bool target: false
    Rectangle {
        parent: root.Overlay.overlay
        id: load
        property point at
        visible: root.carrying
        x: Math.min(at.x + 14, (parent?.width ?? 0) - width)
        y: Math.min(at.y + 10, (parent?.height ?? 0) - height)
        width: number.implicitWidth + 20
        height: Look.row
        radius: Look.radius
        color: Look.raised
        border { width: 1; color: root.target ? Look.accent : Look.line }
        Text {
            id: number
            textFormat: Text.PlainText
            anchors.centerIn: parent
            text: qsTr("Torrents: %1").arg(root.selection.count)
            color: Look.text
            font.pixelSize: Look.textSize
        }
    }

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape && carrying) {
            carried(null)
            carrying = false
            event.accepted = true
            return
        }
        const page = Math.max(1, Math.floor(area.height / Look.row) - 1)
        const steps = { [Qt.Key_Up]: -1, [Qt.Key_Down]: 1, [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page, [Qt.Key_Home]: -table.rows, [Qt.Key_End]: table.rows }
        if (event.key in steps && event.modifiers & Qt.ControlModifier) {
            selection.walk(steps[event.key])
            show(selection.currentRow)
        } else if (event.key === Qt.Key_Space && selection.currentRow >= 0) {
            selection.click(selection.currentRow, event.modifiers & Qt.ControlModifier, false)
        } else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right) {
            table.contentX = Math.max(-table.leftMargin, Math.min(table.contentWidth - table.width, table.contentX + (event.key === Qt.Key_Left ? -60 : 60)))
        } else if (Look.menuKey(event)) {
            if (selection.count > 0)
                menuWanted()
        } else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && selection.count > 0) {
            doubleClicked()
        } else if (event.key in steps) {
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
