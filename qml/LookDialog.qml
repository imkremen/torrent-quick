import QtQuick
import QtQuick.Controls.Basic

/** A question over the window: a title, what is put inside, and two buttons. */
Popup {
    id: dialog

    property string title
    property string accept
    property bool ready: true
    default property alias inside: body.data

    signal accepted

    function accept_() {
        accepted()
        close()
    }

    anchors.centerIn: Overlay.overlay
    width: 440
    modal: true
    focus: true
    padding: 20

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.4) }
    background: Rectangle { radius: Look.radius + 6; color: Look.raised; border.color: Look.line }
    contentItem: Column {
        spacing: 16

        Text {
            width: parent.width
            text: dialog.title
            color: Look.text
            wrapMode: Text.Wrap
            font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
        }
        Column {
            id: body
            width: parent.width
            spacing: 10
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            // macOS puts the main button last, Windows first.
            layoutDirection: Look.name === "fluent" ? Qt.RightToLeft : Qt.LeftToRight
            LookButton { text: qsTr("Cancel"); focus: true; onClicked: dialog.close() }
            LookButton { objectName: "accept"; text: dialog.accept; main: true; enabled: dialog.ready; onClicked: dialog.accept_() }
        }
    }
}
