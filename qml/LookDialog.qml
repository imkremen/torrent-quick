import QtQuick
import QtQuick.Controls.Basic

/** A question over the window: a title, what is put inside, and two buttons. */
Popup {
    id: dialog

    property string title
    property string accept
    /** The other button; empty for windows that ask nothing. */
    property string refuse: qsTr("Cancel")
    property bool ready: true
    default property alias inside: body.data

    /** Returns what is wrong; the dialog stays open then. A space alone keeps it open without a message. */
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
    // A click beside it must not throw away what somebody has typed.
    closePolicy: refuse ? Popup.CloseOnEscape : Popup.CloseOnEscape | Popup.CloseOnPressOutside
    padding: 20

    Overlay.modal: Rectangle { color: Qt.rgba(0, 0, 0, 0.4) }
    background: Rectangle { radius: Look.radius + 6; color: Look.raised; border.color: Look.line }
    contentItem: Column {
        spacing: 16
        // As in every system: from a line of text Enter does what the main button does.
        function enter(event: var) {
            event.accepted = Window.activeFocusItem instanceof TextInput && !!dialog.accept && !!dialog.refuse
            if (event.accepted && dialog.ready)
                dialog.accept_()
        }
        Keys.onReturnPressed: event => enter(event)
        Keys.onEnterPressed: event => enter(event)

        Text {
            textFormat: Text.PlainText
            width: parent.width
            text: dialog.title
            horizontalAlignment: Text.AlignLeft
            color: Look.text
            wrapMode: Text.Wrap
            font { pixelSize: Look.textSize + 2; weight: Font.DemiBold }
        }
        // Small windows do not hold every dialog.
        Flickable {
            x: Look.mirrored ? -14 : 0
            width: parent.width + 14
            height: Math.min(body.height, (dialog.Overlay.overlay?.height ?? 1000) - 190)
            contentWidth: width
            contentHeight: body.height
            clip: contentHeight > height
            interactive: contentHeight > height
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: Bar {}
            readonly property Item focused: Window.activeFocusItem
            onFocusedChanged: Look.reveal(this, focused)

            Column {
                id: body
                anchors.left: parent.left
                width: parent.width - 14
                spacing: 10
            }
        }
        Text {
            width: parent.width
            visible: text.trim().length > 0
            text: dialog.problem
            horizontalAlignment: Text.AlignLeft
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
            LookButton { visible: !!dialog.refuse; text: dialog.refuse; focus: visible; onClicked: dialog.close() }
            LookButton { objectName: "accept"; focus: !dialog.refuse; text: dialog.accept; main: true; enabled: dialog.ready; onClicked: dialog.accept_() }
        }
    }
}
