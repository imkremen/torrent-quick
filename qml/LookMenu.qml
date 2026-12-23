import QtQuick
import QtQuick.Controls.Basic

Menu {
    // Windows and macOS have menus of their own; elsewhere ours is shown.
    popupType: !Look.wantedName && (Qt.platform.os === "windows" || Qt.platform.os === "osx") ? Popup.Native : Popup.Item
    padding: 5
    delegate: LookMenuItem {}
    background: Rectangle {
        implicitWidth: 210
        radius: Look.radius + 4
        color: Look.raised
        border.color: Look.line
    }
}
