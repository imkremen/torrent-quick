import QtQuick
import QtQuick.Controls.Basic

/** A question over the window: a title, what is put inside, and two buttons. */
Popup {
    id: dialog

    property string title
    property string accept
    property bool ready: true
    default property alias inside: body.data

    /** Returns what is wrong; the dialog stays open then. */
    property var check: () => ""
    property string problem

    signal accepted

    function accept_() {
        problem = check()
        if (problem)
            return
        accepted()
        close()
    }

    anchors.centerIn: Overlay.overlay
    width: 440
    modal: true
    onOpened: problem = ""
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
        // Small windows do not hold every dialog.
        Flickable {
            width: parent.width + 14
            height: Math.min(body.height, (dialog.Overlay.overlay?.height ?? 1000) - 190)
            contentWidth: width
            contentHeight: body.height
            clip: contentHeight > height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}

            Column {
                id: body
                width: parent.width - 14
                spacing: 10
            }
        }
        Text {
            width: parent.width
            visible: text.length > 0
            text: dialog.problem
            textFormat: Text.PlainText
            color: Look.states[7]
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            font.pixelSize: Look.textSize
            Accessible.role: Accessible.AlertMessage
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
