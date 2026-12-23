import QtQuick
import QtQuick.Controls.Basic

ScrollBar {
    id: bar

    padding: 3
    minimumSize: 0.05
    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    contentItem: Rectangle {
        implicitWidth: 6
        implicitHeight: 6
        radius: 3
        color: Look.tint(Look.text, bar.pressed ? 0.6 : bar.hovered ? 0.5 : 0.3)
    }
}
