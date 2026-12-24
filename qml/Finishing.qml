import QtQuick

/** Everything is finished: counts down, so that somebody who sits here can still say no. */
LookDialog {
    id: root

    property string action
    property int left: 15
    readonly property var names: ({ exit: qsTr("End the program"), suspend: qsTr("Sleep"), hibernate: qsTr("Hibernate"), shutdown: qsTr("Switch off"), reboot: qsTr("Start again") })

    signal agreed(action: string)

    function ask(what: string) {
        action = what
        left = 15
        open()
    }

    title: qsTr("All downloads are finished")
    accept: names[action] ?? ""
    onAccepted: agreed(action)
    Timer {
        running: root.opened
        repeat: true
        interval: 1000
        onTriggered: {
            if (--root.left <= 0)
                root.accept_()
        }
    }
    Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; color: Look.text; font.pixelSize: Look.textSize
        text: (root.action === "exit" ? qsTr("The program ends in %1 seconds.") : root.action === "suspend" || root.action === "hibernate" ? qsTr("The computer goes to sleep in %1 seconds.") : root.action === "reboot" ? qsTr("The computer starts again in %1 seconds.") : qsTr("The computer is switched off in %1 seconds.")).arg(root.left) }
}
