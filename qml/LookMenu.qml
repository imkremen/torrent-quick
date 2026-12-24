import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Effects

Menu {
    id: menu

    // As wide as its longest entry.
    width: {
        let most = 200
        for (let place = 0; place < count; ++place)
            most = Math.max(most, itemAt(place)?.implicitWidth ?? 0)
        return Math.min(most, 420) + leftPadding + rightPadding
    }
    // macOS has menus of its own. The ones of Windows stay light in a dark window, so there ours is shown, as elsewhere.
    popupType: !Look.wantedName && Qt.platform.os === "osx" ? Popup.Native : Popup.Item
    padding: 5
    margins: 8
    delegate: LookMenuItem {}
    background: Item {
        implicitWidth: 210

        RectangularShadow {
            anchors.fill: parent
            offset.y: 4
            radius: ground.radius
            blur: 16
            color: Qt.rgba(0, 0, 0, Look.dark ? 0.45 : 0.18)
        }
        Rectangle {
            id: ground
            anchors.fill: parent
            radius: Look.radius + 4
            color: Look.raised
            border.color: Look.line
        }
    }
}
