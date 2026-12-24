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
    Keys.onPressed: event => {
        if (![Look.back, Look.forth, Qt.Key_Home, Qt.Key_End].includes(event.key))
            return
        go((at, count) => ({ [Look.back]: (at - 1 + count) % count, [Look.forth]: (at + 1) % count, [Qt.Key_Home]: 0, [Qt.Key_End]: count - 1 })[event.key])
        event.accepted = true
    }

    background: Rectangle {
        radius: Look.buttonRadius
        color: tab.checked ? Look.marked : tab.hovered ? Look.hover : "transparent"
        border { width: tab.activeFocus && Look.keys ? 2 : 0; color: Look.accent }
    }
}
