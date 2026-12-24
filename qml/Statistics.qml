import QtQuick

/** Sums over all torrents. */
LookDialog {
    id: root

    required property Engine engine
    property var lines: []

    title: qsTr("Statistics")
    accept: qsTr("Close")
    refuse: ""
    width: 460
    onAboutToShow: lines = engine.statistics()
    Connections { target: root.engine.list; enabled: root.visible; function onUpdated() { root.lines = root.engine.statistics() } }

    Repeater {
        model: root.lines
        Item {
            required property var modelData
            width: parent.width
            height: modelData.value === undefined ? 28 : 20
            Heading { visible: modelData.value === undefined; anchors.bottom: parent.bottom; text: modelData.name }
            Text { textFormat: Text.PlainText; anchors.left: parent.left; visible: modelData.value !== undefined; text: modelData.name; color: Look.dim; font.pixelSize: Look.textSize }
            Text { anchors.right: parent.right; text: modelData.value ?? ""; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize }
        }
    }
}
