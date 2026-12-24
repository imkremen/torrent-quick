import QtQuick
import QtQuick.Controls.Basic

/** Several lines to type into. */
ScrollView {
    id: root

    property alias text: area.text
    property alias placeholderText: area.placeholderText
    property alias area: area
    /** For screen readers; else the placeholder is read. */
    property string name

    function start() {
        area.forceActiveFocus()
        area.selectAll()
    }

    height: 120
    TextArea {
        id: area
        Accessible.name: root.name || placeholderText
        placeholderTextColor: Look.dim
        color: Look.text
        selectionColor: Look.accent
        selectedTextColor: Look.accentInk
        font.pixelSize: Look.textSize
        wrapMode: TextEdit.WrapAnywhere
        textFormat: TextEdit.PlainText
        // Tab goes on, as in every other field; nobody needs one in these lines.
        Keys.priority: Keys.BeforeItem
        Keys.onTabPressed: nextItemInFocusChain(true).forceActiveFocus(Qt.TabFocusReason)
        Keys.onBacktabPressed: nextItemInFocusChain(false).forceActiveFocus(Qt.BacktabFocusReason)
        background: Rectangle { radius: Look.radius; color: Look.field; border.width: area.activeFocus ? 2 : 1; border.color: area.activeFocus ? Look.accent : Look.outline }
    }
}
