import QtQuick
import QtQuick.Controls.Basic

/** One of several tabs in a row. The Tab key comes to the chosen one only; the arrows go on to the others and choose them. */
AbstractButton {
    id: tab

    readonly property bool isTab: true

    function go(to: var) {
        const all = [...parent.children].filter(one => one.isTab && one.visible && one.enabled)
        const next = all[to(all.indexOf(tab), all.length)]
        if (!next || next === tab)
            return
        next.click()
        next.forceActiveFocus(Qt.TabFocusReason) // what was opened may have taken it
    }

    focusPolicy: checked || activeFocus ? Qt.TabFocus : Qt.NoFocus
    Accessible.role: Accessible.PageTab
    Keys.onLeftPressed: go((at, count) => (at - 1 + count) % count)
    Keys.onRightPressed: go((at, count) => (at + 1) % count)
    Keys.onPressed: event => {
        if (event.key !== Qt.Key_Home && event.key !== Qt.Key_End)
            return
        go((at, count) => event.key === Qt.Key_Home ? 0 : count - 1)
        event.accepted = true
    }

    background: Rectangle {
        radius: Look.buttonRadius
        color: tab.checked ? Look.marked : tab.hovered ? Look.hover : "transparent"
        border { width: tab.activeFocus && Look.keys ? 2 : 0; color: Look.accent }
    }
}
