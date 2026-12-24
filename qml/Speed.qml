import QtQuick
import QtQuick.Controls.Basic

/** The speeds of all torrents together, as a graph. */
Item {
    id: root
    objectName: "speedPage"

    required property Engine engine
    property int period: 300
    property var shown: [0, 1]
    readonly property var periods: [[60, qsTr("1 min")], [300, qsTr("5 min")], [1800, qsTr("30 min")], [10800, qsTr("3 h")], [21600, qsTr("6 h")], [43200, qsTr("12 h")], [86400, qsTr("24 h")]]
    readonly property var names: [qsTr("Download"), qsTr("Upload"), qsTr("Content down"), qsTr("Content up"), qsTr("Overhead down"), qsTr("Overhead up"), qsTr("DHT down"), qsTr("DHT up"), qsTr("Trackers down"), qsTr("Trackers up")]
    // Like the states in the list, so that they suit both schemes.
    readonly property var inks: [0, 1, 6, 2, 4, 7, 9, 3].map(state => Look.states[state]).concat([Qt.darker(Look.states[0], 1.6), Qt.darker(Look.states[1], 1.6)])

    SpeedGraph {
        objectName: "speedGraph"
        anchors { left: parent.left; leftMargin: 16; right: legend.left; rightMargin: 12; top: parent.top; bottom: parent.bottom; bottomMargin: 4 }
        log: root.engine.speeds
        period: root.period
        colors: root.inks.map((ink, series) => root.shown.includes(series) ? ink : "transparent")
        ink: Look.dim
        line: Look.line
        textSize: Look.textSize - 2
        Accessible.role: Accessible.Chart
        Accessible.name: qsTr("Speeds: %1 down, %2 up").arg(root.engine.list.down).arg(root.engine.list.up)
    }
    FontMetrics { id: measure; font.pixelSize: Look.textSize }
    Flickable {
        id: legend
        anchors { right: parent.right; rightMargin: 4; top: parent.top; bottom: parent.bottom }
        // As wide as the longest name with its tick and its colour needs, if there is room.
        width: Math.min(root.width * 0.35, Math.max(...root.names.map(name => measure.advanceWidth(name))) + 28 + 28 + 14)
        contentHeight: entries.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        readonly property Item focused: Window.activeFocusItem
        onFocusedChanged: Look.reveal(this, focused)
        ScrollBar.vertical: Bar {}
        Column {
            id: entries
            anchors.left: parent.left
            width: parent.width - 12
            spacing: 8
            LookButton {
                width: parent.width
                text: root.periods.find(one => one[0] === root.period)?.[1] ?? ""
                Accessible.name: qsTr("Period: %1").arg(text)
                onClicked: periods.popupUnder(this)
                Glyph { anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } size: 11; name: "chevron" }
            }
            Repeater {
                model: root.names
                LookCheck {
                    required property int index
                    required property string modelData
                    width: entries.width
                    // For the colour
                    leftPadding: Look.mirrored ? 22 : 0
                    rightPadding: Look.mirrored ? 0 : 22
                    text: modelData
                    checked: root.shown.includes(index)
                    onToggled: root.shown = checked ? root.shown.concat([index]) : root.shown.filter(one => one !== index)
                    Rectangle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: 12; height: 3; radius: 1.5; color: root.inks[parent.index] }
                }
            }
        }
    }
    LookMenu {
        id: periods
        Repeater {
            model: root.periods
            LookMenuItem { required property var modelData; text: modelData[1]; checkable: true; checked: root.period === modelData[0]; onTriggered: root.period = modelData[0] }
        }
    }
}
