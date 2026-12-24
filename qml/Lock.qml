import QtQuick
import QtQuick.Controls.Basic

/** Covers the window until the password is given. */
Popup {
    id: root

    required property Engine engine

    signal wantsToQuit

    objectName: "lock"
    parent: Overlay.overlay
    width: parent?.width ?? 0
    height: parent?.height ?? 0
    padding: 0
    modal: true
    focus: true
    closePolicy: Popup.NoAutoClose
    visible: engine.locked
    onAboutToShow: { word.text = ""; wrong.visible = false }
    onOpened: word.forceActiveFocus()
    background: Rectangle { color: Look.window }

    Column {
        anchors.centerIn: parent
        width: 300
        spacing: 12
        Glyph { anchors.horizontalCenter: parent.horizontalCenter; size: 40; name: "lock"; color: Look.dim }
        Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Locked"); color: Look.text; font { pixelSize: Look.textSize + 4; weight: Font.DemiBold } }
        LookField {
            id: word
            objectName: "lockWord"
            width: parent.width
            echoMode: TextInput.Password
            placeholderText: qsTr("Password")
            spoken: placeholderText
            Keys.onReturnPressed: open.click()
        }
        Text { textFormat: Text.PlainText; id: wrong; visible: false; text: qsTr("This is not the password"); color: Look.states[7]; font.pixelSize: Look.textSize }
        Row {
            anchors.right: parent.right
            spacing: 8
            LookButton { id: open; objectName: "unlock"; main: true; text: qsTr("Open"); onClicked: { wrong.visible = !root.engine.unlock(word.text); word.text = ""; word.forceActiveFocus() } }
            LookButton { text: qsTr("End the program"); onClicked: root.wantsToQuit() }
        }
    }
}
