import QtQuick
import QtQuick.Controls.Basic

/** A small table for some hundreds of lines, ordered by a click on a title. Lines are as in Engine.lines. */
FocusScope {
    id: root

    property var lines: []
    /** Maps of "title", "width" and "numeric". */
    required property var columns
    property int by: 0
    property bool descending: false
    property string empty
    /** The ids of the selected lines. */
    property var chosen: []
    property int current: -1
    property int anchorLine: -1
    readonly property var chosenLines: ordered.filter(one => chosen.includes(one.id))
    readonly property var ordered: {
        const known = lines.slice()
        const [column, sign] = [by, descending ? -1 : 1]
        // What cannot be removed stays above, as DHT and the like above the trackers.
        const own = known.filter(one => one.fixed)
        const others = known.filter(one => !one.fixed)
        others.sort((a, b) => {
            const [left, right] = [a.keys[column], b.keys[column]]
            const order = typeof left === "string" ? left.localeCompare(right) : left - right
            return sign * order || (a.id < b.id ? -1 : 1)
        })
        return own.concat(others)
    }

    /** Where a menu for the current line belongs when the keyboard asks for it. */
    readonly property Item markOfCurrent: mark

    signal menuWanted
    signal opened(id: string)

    function choose(row: int, more: bool, range: bool) {
        if (row < 0 || row >= ordered.length) {
            chosen = []
            return
        }
        const id = ordered[row].id
        if (range && anchorLine >= 0) {
            chosen = ordered.slice(Math.min(row, anchorLine), Math.max(row, anchorLine) + 1).map(one => one.id)
        } else {
            chosen = !more ? [id] : chosen.includes(id) ? chosen.filter(one => one !== id) : chosen.concat([id])
            anchorLine = row
        }
        current = row
        list.positionViewAtIndex(row, ListView.Contain)
    }

    /** Whoever has pulled at the edge of a title is right; else the title has to fit. */
    property var ownWidths: ({})
    readonly property var widths: columns.map(one => ownWidths[one.title] ?? Math.max(one.width, Math.ceil(measure.advanceWidth(one.title)) + 28))
    readonly property real wholeWidth: widths.reduce((sum, one) => sum + one, 0)
    FontMetrics { id: measure; font { pixelSize: Look.textSize - 1; weight: Font.DemiBold } }

    /** For other lines than before. */
    function toStart() {
        list.scrolled = 0
        list.keep()
        list.positionViewAtBeginning()
    }

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 8; rightMargin: 8 }
        height: Look.row
        clip: true
        property int at: 0
        activeFocusOnTab: true
        onActiveFocusChanged: {
            if (activeFocus)
                at = root.by
            else
                focus = false // so that the table is given to the lines, not to this
        }
        function go(to: int) {
            at = Math.max(0, Math.min(root.columns.length - 1, to))
            const left = root.widths.slice(0, at).reduce((sum, one) => sum + one, 0)
            list.scrolled = Math.max(0, Math.min(left, Math.max(list.scrolled, left + root.widths[at] - list.width)))
            list.keep()
        }
        function order(column: int) {
            root.descending = root.by === column ? !root.descending : !!root.columns[column].numeric
            root.by = column
        }
        Keys.onPressed: event => {
            const by = ({ [Look.back]: -1, [Look.forth]: 1 })[event.key]
            if (by && event.modifiers & Qt.ShiftModifier)
                root.ownWidths = Object.assign({}, root.ownWidths, { [root.columns[at].title]: Math.max(40, root.widths[at] + by * 16) })
            else if (by)
                go(at + by)
            else if (event.key === Qt.Key_Home || event.key === Qt.Key_End)
                go(event.key === Qt.Key_Home ? 0 : root.columns.length - 1)
            else if ([Qt.Key_Return, Qt.Key_Enter, Qt.Key_Space].includes(event.key))
                order(at)
            else if (event.key === Qt.Key_Down)
                list.forceActiveFocus(Qt.TabFocusReason)
            else
                return
            event.accepted = true
        }
        Row {
            x: Look.mirrored ? list.contentWidth - width - list.contentX : -list.contentX
            Repeater {
                model: root.columns
                AbstractButton {
                    id: title
                    required property int index
                    required property var modelData
                    readonly property bool ordered: root.by === index
                    width: root.widths[index] ?? 0
                    height: header.height
                    focusPolicy: Qt.NoFocus
                    text: modelData.title
                    Accessible.role: Accessible.ColumnHeader
                    onClicked: header.order(index)
                    background: Rectangle { radius: Look.radius; color: title.hovered ? Look.hover : "transparent"; border { width: header.activeFocus && Look.keys && header.at === title.index ? 2 : 0; color: Look.accent } }
                    contentItem: Text {
                        textFormat: Text.PlainText
                        readonly property int beside: title.ordered ? 18 : 8
                        leftPadding: Look.mirrored ? beside : 8
                        rightPadding: Look.mirrored ? 8 : beside
                        text: title.text
                        color: title.ordered ? Look.text : Look.dim
                        font { pixelSize: Look.textSize - 1; weight: title.ordered ? Font.DemiBold : Font.Normal }
                        horizontalAlignment: title.modelData.numeric ? Text.AlignRight : Text.AlignLeft
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                    Glyph { visible: title.ordered; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } size: 11; name: root.descending ? "go-down" : "go-up" }
                    Rectangle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: edge.pressed ? 2 : 1; height: 16; color: edge.pressed ? Look.accent : Look.line }
                    MouseArea {
                        id: edge
                        property real start
                        property real from
                        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
                        width: 8
                        cursorShape: Qt.SplitHCursor
                        preventStealing: true
                        function set(width: real) { root.ownWidths = Object.assign({}, root.ownWidths, { [title.modelData.title]: width }) }
                        onPressed: mouse => { from = mapToItem(header, mouse.x, 0).x; start = title.width }
                        onPositionChanged: mouse => set(Math.max(40, start + (mapToItem(header, mouse.x, 0).x - from) * (Look.mirrored ? -1 : 1)))
                        onDoubleClicked: set(undefined)
                    }
                }
            }
        }
    }

    ListView {
        id: list
        anchors { left: header.left; right: header.right; top: header.bottom; bottom: parent.bottom }
        // The number only, so that the lines stay when what they show changes, and the place when lines come and go.
        model: Rows { count: root.ordered.length }
        contentWidth: Math.max(width, root.wholeWidth)
        flickableDirection: Flickable.HorizontalAndVerticalFlick
        /** How far it is moved from the beginning of the lines, which is not where Flickable counts from when that is at the right. */
        property real scrolled: 0
        property bool keeping: false
        function keep() {
            keeping = true
            contentX = Look.mirrored ? contentWidth - width - Math.max(0, Math.min(contentWidth - width, scrolled)) : scrolled
            keeping = false
        }
        onContentXChanged: if (!keeping) scrolled = Look.mirrored ? contentWidth - width - contentX : contentX
        onWidthChanged: if (Look.mirrored) keep()
        onContentWidthChanged: if (Look.mirrored) keep()
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        focus: true
        activeFocusOnTab: true
        keyNavigationEnabled: false
        reuseItems: true
        ScrollBar.vertical: Bar {}
        ScrollBar.horizontal: Bar {}
        Accessible.role: Accessible.Table

        delegate: Item {
            id: row
            required property int index
            readonly property var line: root.ordered[index]
            readonly property bool chosen: line ? root.chosen.includes(line.id) : false
            readonly property bool filled: chosen && Look.fullSelection && root.activeFocus
            width: ListView.view.contentWidth
            height: Look.row
            Accessible.role: Accessible.Row
            Accessible.name: line?.cells.join(", ") ?? ""

            Rectangle {
                anchors { fill: parent; topMargin: 1; bottomMargin: 1 }
                radius: Look.radius
                color: row.chosen ? (row.filled ? Look.selected : Look.marked) : hover.hovered ? Look.hover : "transparent"
            }
            HoverHandler { id: hover }
            Row {
                anchors.left: parent.left
                Repeater {
                    model: root.columns
                    Text {
                        required property int index
                        required property var modelData
                        width: root.widths[index] ?? 0
                        height: row.height
                        leftPadding: 8
                        rightPadding: 8
                        text: row.line?.cells[index] ?? ""
                        textFormat: Text.PlainText
                        color: row.filled ? Look.selectedInk : row.line?.fixed ? Look.dim : Look.text
                        font { pixelSize: Look.textSize - 1; weight: row.line?.strong ? Font.DemiBold : Font.Normal }
                        horizontalAlignment: modelData.numeric ? Text.AlignRight : Text.AlignLeft
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }
            }
        }

        MouseArea {
            anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
            parent: list
            z: 1
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: mouse => {
                root.forceActiveFocus()
                list.forceActiveFocus()
                const at = list.indexAt(list.width / 2 + list.contentX, mouse.y + list.contentY)
                if (mouse.button === Qt.LeftButton || at < 0 || !root.chosen.includes(root.ordered[at].id))
                    root.choose(at, mouse.modifiers & Qt.ControlModifier, mouse.modifiers & Qt.ShiftModifier)
            }
            onClicked: mouse => { if (mouse.button === Qt.RightButton) root.menuWanted() }
            onDoubleClicked: mouse => {
                const at = list.indexAt(list.width / 2 + list.contentX, mouse.y + list.contentY)
                if (at >= 0)
                    root.opened(root.ordered[at].id)
            }
        }
        // Where the keyboard is, also when that line is not chosen.
        Rectangle {
            id: mark
            readonly property bool known: root.current >= 0 && root.current < list.count
            parent: list
            z: 2
            y: known ? root.current * Look.row - list.contentY + list.originY : 0
            width: parent.width
            height: known ? Look.row : Math.min(parent.height, Look.row)
            visible: list.activeFocus && Look.keys
            color: "transparent"
            radius: Look.radius
            border { width: 2; color: Look.accent }
        }
        Keys.onPressed: event => {
            const page = Math.max(1, Math.floor(height / Look.row) - 1)
            const steps = { [Qt.Key_Up]: -1, [Qt.Key_Down]: 1, [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page, [Qt.Key_Home]: -count, [Qt.Key_End]: count }
            const to = Math.max(0, Math.min(count - 1, root.current + steps[event.key]))
            if (event.key in steps && count > 0 && event.modifiers & Qt.ControlModifier) {
                root.current = to
                positionViewAtIndex(to, ListView.Contain)
            } else if (event.key in steps && count > 0)
                root.choose(to, false, event.modifiers & Qt.ShiftModifier)
            else if (event.key === Qt.Key_Space && root.current >= 0 && root.current < count)
                root.choose(root.current, event.modifiers & Qt.ControlModifier, false)
            else if (event.key === Qt.Key_Left || event.key === Qt.Key_Right)
                contentX = Math.max(0, Math.min(contentWidth - width, contentX + (event.key === Qt.Key_Left ? -60 : 60)))
            else if (event.matches(StandardKey.SelectAll))
                root.chosen = root.ordered.map(one => one.id)
            else if (Look.menuKey(event))
                root.menuWanted()
            else if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && root.current >= 0 && root.current < count)
                root.opened(root.ordered[root.current].id)
            else
                return
            event.accepted = true
        }
    }
    Text {
        textFormat: Text.PlainText
        anchors.centerIn: list
        visible: list.count === 0
        text: root.empty
        color: Look.dim
        font.pixelSize: Look.textSize
    }
}
