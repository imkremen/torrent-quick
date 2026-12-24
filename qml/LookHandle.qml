import QtQuick
import QtQuick.Controls.Basic

/** Between two parts of a window: pulled with the mouse, or moved with the arrows. */
Rectangle {
    id: handle

    /** The part below, whose height it sets. */
    required property Item panel
    property int least: 80

    function move(by: real) {
        const most = panel.parent.height - 125 // what is above needs some room too
        panel.SplitView.preferredHeight = Math.max(least, Math.min(most, Math.min(most, panel.SplitView.preferredHeight) + by))
    }

    implicitHeight: 5
    color: SplitHandle.hovered || SplitHandle.pressed || (activeFocus && Look.keys) ? Look.accent : Look.window
    activeFocusOnTab: true
    Accessible.role: Accessible.Separator
    Accessible.name: qsTr("Height of the lower part")
    Keys.onUpPressed: move(24)
    Keys.onDownPressed: move(-24)
}
