import QtQuick
import QtQuick.Controls.Basic

/** What is known about the chosen torrent. */
Item {
    id: details

    required property Engine engine
    property var torrent: ({})
    /** about, trackers, peers, webSeeds, speed or files */
    property string page: "about"
    /** At the beginning; from then on it is where somebody has moved it, whatever the page. */
    property int firstHeight: 240

    /** What the page of speeds shows. */
    property int speedPeriod: 300
    property var speedShown: [0, 1]

    function refresh() {
        torrent = engine.list.details(engine.list.selection.currentRow)
    }

    component Tab: AbstractButton {
        id: tab

        implicitWidth: name.implicitWidth + 20
        implicitHeight: 26
        focusPolicy: Qt.TabFocus
        Accessible.role: Accessible.PageTab
        background: Rectangle {
            radius: Look.buttonRadius
            color: tab.checked ? Look.marked : tab.hovered ? Look.hover : "transparent"
            border { width: tab.visualFocus ? 2 : 0; color: Look.accent }
        }
        contentItem: Text {
            textFormat: Text.PlainText
            id: name
            text: tab.text
            color: tab.checked ? Look.text : Look.dim
            font.pixelSize: Look.textSize - 1
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Only what somebody sees is looked up.
    Binding { target: details.engine.list; property: "followed"; value: !details.visible ? "" : ({ about: "pieces", speed: "" })[details.page] ?? details.page }

    Component.onCompleted: refresh()
    Connections {
        target: details.engine.list
        function onUpdated() { details.refresh() }
    }
    Connections {
        target: details.engine.list.selection
        function onChanged() { details.refresh() }
    }

    Rectangle { anchors.fill: parent; color: Look.window }
    Rectangle { width: parent.width; height: 1; color: Look.line }

    Text {
            visible: width >= 60 // else the line in the list has to do
        id: title
        anchors { left: parent.left; right: tabs.left; top: parent.top; margins: 16; topMargin: 12 }
        text: details.engine.list.selection.count > 1 ? qsTr("%1 torrents selected; the last one:  %2").arg(details.engine.list.selection.count).arg(details.torrent.name ?? "") : details.torrent.name ?? ""
        textFormat: Text.PlainText
        color: Look.text
        font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
        elide: Text.ElideRight
    }
    Rectangle {
        id: track
        anchors { left: title.left; right: parent.right; rightMargin: 16; top: title.bottom; topMargin: 10 }
        height: 4
        radius: 2
        color: Look.tint(Look.text, 0.14)

        Rectangle {
            width: parent.width * (details.torrent.progress ?? 0)
            height: 4
            radius: 2
            color: Look.accent
        }
    }
    Row {
        id: tabs
        anchors { right: parent.right; rightMargin: 16; top: parent.top; topMargin: 8 }
        spacing: 2
        Repeater {
            model: [["about", qsTr("About")], ["trackers", qsTr("Trackers")], ["peers", qsTr("Peers")], ["webSeeds", qsTr("Web seeds")], ["speed", qsTr("Speed")], ["files", qsTr("Files")]]
            Tab {
                required property var modelData
                objectName: modelData[0] + "Tab"
                text: modelData[1]
                checked: details.page === modelData[0]
                onClicked: details.page = modelData[0]
            }
        }
    }
    component Page: Loader {
        required property string page
        property bool now: details.page === page
        anchors { left: parent.left; right: parent.right; top: track.bottom; topMargin: 8; bottom: parent.bottom; bottomMargin: 4 }
        // Made when it is looked at for the first time; then it stays as somebody has left it.
        active: false
        visible: now
        onNowChanged: active = active || now
        Component.onCompleted: active = now
    }
    Page { page: "about"; anchors { leftMargin: 16; rightMargin: 4; topMargin: 12 } sourceComponent: About { engine: details.engine; torrent: details.torrent } }
    Page { page: "speed"; sourceComponent: Speed { engine: details.engine; Component.onCompleted: { period = details.speedPeriod; shown = details.speedShown } onPeriodChanged: details.speedPeriod = period; onShownChanged: details.speedShown = shown } }
    Page { page: "files"; sourceComponent: Files { engine: details.engine } }
    Page { id: listed; page: details.page; now: ["trackers", "peers", "webSeeds"].includes(page); sourceComponent: Lines { engine: details.engine; kind: listed.now ? details.page : kind } }
}
