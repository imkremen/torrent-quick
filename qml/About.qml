import QtQuick
import QtQuick.Controls.Basic

/** Pieces and everything known about a torrent. */
Flickable {
    id: root
    objectName: "aboutPage"
    activeFocusOnTab: contentHeight > height || activeFocus
    Keys.onPressed: event => Look.scroll(root, event)
    Rectangle { parent: root; z: 2; anchors.fill: parent; visible: root.activeFocus && Look.keys; color: "transparent"; radius: Look.radius; border { width: 2; color: Look.accent } }

    required property Engine engine
    required property var torrent

    /** Names differ in length from language to language; all values begin at the same place. */
    readonly property real nameWidth: Math.ceil(Math.max(104, ...(torrent.fields ?? []).concat(torrent.wide ?? []).map(one => measure.advanceWidth(one[0])))) + 2
    readonly property real valueWidth: Math.ceil(Math.min(230, Math.max(140, ...(torrent.fields ?? []).map(one => measure.advanceWidth(one[1]))))) + 2
    FontMetrics { id: measure; font.pixelSize: Look.textSize - 1 }

    contentWidth: width
    contentHeight: inside.height + 12
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: Bar {}

    component Pieces: Row {
        id: row
        property alias title: name.text
        property alias values: bar.values
        spacing: 8
        height: visible ? 14 : 0
        Text { textFormat: Text.PlainText; id: name; width: root.nameWidth; anchors.verticalCenter: parent.verticalCenter; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
        PieceBar { id: bar; width: row.width - name.width - 8; height: 14; color: Look.accent; loading: Look.states[4]; ground: Look.tint(Look.text, 0.1); Accessible.name: name.text; Accessible.role: Accessible.Graphic }
    }

    Column {
        id: inside
        anchors.left: parent.left
        width: root.width - 14
        spacing: 8

        Pieces { objectName: "pieces"; width: parent.width; title: qsTr("Downloaded"); values: root.engine.list.pieces; visible: values.length > 0 }
        Pieces { width: parent.width; title: qsTr("Others have"); values: root.engine.list.spread; visible: values.length > 0 }
        Grid {
            width: parent.width
            columns: Math.max(1, Math.floor(width / (root.nameWidth + root.valueWidth + 18)))
            rowSpacing: 7

            Repeater {
                model: root.torrent.fields?.length ?? 0 // the number only, so that nothing is made anew every second

                Row {
                    id: fact
                    required property int index
                    readonly property var modelData: root.torrent.fields?.[index] ?? ["", ""]
                    width: root.nameWidth + root.valueWidth + 18
                    spacing: 8
                    Text { textFormat: Text.PlainText; width: root.nameWidth; text: fact.modelData[0]; horizontalAlignment: Text.AlignLeft; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                    Text { width: root.valueWidth; text: fact.modelData[1]; horizontalAlignment: Text.AlignLeft; textFormat: Text.PlainText; color: Look.text; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                }
            }
        }
        Repeater {
            model: root.torrent.wide?.length ?? 0

            Row {
                id: wideFact
                required property int index
                readonly property var modelData: root.torrent.wide?.[index] ?? ["", ""]
                width: inside.width
                spacing: 8
                Text { textFormat: Text.PlainText; width: root.nameWidth; text: wideFact.modelData[0]; horizontalAlignment: Text.AlignLeft; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
                TextEdit {
                    objectName: "detail"
                    Accessible.name: wideFact.modelData[0]
                    width: parent.width - root.nameWidth - 8
                    text: wideFact.modelData[1]
                    horizontalAlignment: TextEdit.AlignLeft
                    textFormat: TextEdit.PlainText
                    readOnly: true
                    selectByMouse: true
                    color: Look.text
                    selectionColor: Look.accent
                    selectedTextColor: Look.accentInk
                    font.pixelSize: Look.textSize - 1
                    wrapMode: TextEdit.WrapAtWordBoundaryOrAnywhere
                }
            }
        }
    }
}
