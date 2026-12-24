pragma Singleton
import QtQuick

/** Colours and measures of the system the window runs on. Nothing else in the window names a colour. */
QtObject {
    id: look

    /** Set from the command line; empty means: as the system. */
    property string wantedName
    property string wantedScheme

    readonly property string name: wantedName || (Qt.platform.os === "windows" ? "fluent" : Qt.platform.os === "osx" ? "mac" : "plain")
    readonly property bool dark: wantedScheme ? wantedScheme === "dark" : Application.styleHints.colorScheme === Qt.Dark
    readonly property bool mac: name === "mac"

    /** Arabic, Hebrew and Persian go from right to left, and the whole window with them: what is said here of left and right is turned round then,
        except the places given as numbers and the paddings, which have to look at this. */
    readonly property bool mirrored: Application.layoutDirection === Qt.RightToLeft
    /** A text that may begin with a Latin word, like a unit, still goes the way of the window. */
    function lineOf(text: string): string { return mirrored && text ? "\u200f" + text : text }
    /** The arrows towards the beginning and the end of a line. */
    readonly property int back: mirrored ? Qt.Key_Right : Qt.Key_Left
    readonly property int forth: mirrored ? Qt.Key_Left : Qt.Key_Right

    /** Windows and macOS let everyone choose an accent colour; there it is taken from the system. */
    readonly property bool systemAccent: !wantedName && (Qt.platform.os === "windows" || Qt.platform.os === "osx")
    readonly property SystemPalette system: SystemPalette {}

    readonly property var sets: ({
        fluent: {
            dark: { window: "#1F1F1F", list: "#272727", bar: "#1F1F1F", text: "#FFFFFF", dim: "#ADADAD", line: "#3D3D3D", outline: "#9A9A9A", field: "#2D2D2D", accent: "#82BDFF", raised: "#2C2C2C" },
            light: { window: "#F3F3F3", list: "#FFFFFF", bar: "#F3F3F3", text: "#242424", dim: "#616161", line: "#E0E0E0", outline: "#868686", field: "#FFFFFF", accent: "#0161A3", raised: "#FFFFFF" }
        },
        mac: {
            dark: { window: "#252527", list: "#1C1C1E", bar: "#2E2E31", text: "#ECECEE", dim: "#A1A1A8", line: "#3C3C40", outline: "#5A5A60", field: "#38383B", accent: "#0075C4", raised: "#323235" },
            light: { window: "#F2F2F4", list: "#FFFFFF", bar: "#F6F6F8", text: "#1E1E20", dim: "#67676D", line: "#DCDCE0", outline: "#C4C4CA", field: "#FFFFFF", accent: "#0075C4", raised: "#F8F8FA" }
        },
        plain: {
            dark: { window: "#242428", list: "#1D1D20", bar: "#2C2C31", text: "#F2F2F4", dim: "#AEAEB4", line: "#3D3D43", outline: "#5C5C63", field: "#35353A", accent: "#2D74D2", raised: "#36363B" },
            light: { window: "#F4F4F5", list: "#FFFFFF", bar: "#FAFAFB", text: "#232326", dim: "#62626A", line: "#DEDEE2", outline: "#C0C0C6", field: "#FFFFFF", accent: "#2A6FC4", raised: "#FFFFFF" }
        }
    })
    readonly property var set: sets[name][dark ? "dark" : "light"]

    readonly property color window: set.window
    readonly property color list: set.list
    readonly property color bar: set.bar
    readonly property color text: set.text
    readonly property color dim: set.dim
    readonly property color line: set.line
    readonly property color outline: set.outline
    readonly property color field: set.field
    readonly property color raised: set.raised
    readonly property color accent: systemAccent ? system.accent : set.accent
    // Not "onAccent": QML takes names that begin so for signal handlers.
    readonly property color accentInk: luminance(accent) > 0.3 ? "#000000" : "#FFFFFF"
    readonly property color hover: tint(text, 0.05)
    readonly property color pressed: tint(text, 0.1)
    readonly property color stripe: tint(text, 0.025)

    // A selected row: Windows only tints it, macOS and Linux fill it with the accent colour.
    readonly property bool fullSelection: name !== "fluent"
    readonly property color selected: fullSelection ? accent : tint(text, 0.09)
    readonly property color selectedInk: fullSelection ? accentInk : text
    readonly property color marked: tint(text, 0.09)

    readonly property int row: mac ? 26 : 30
    readonly property int control: mac ? 28 : 32
    readonly property int radius: mac ? 6 : name === "fluent" ? 4 : 8
    readonly property int buttonRadius: mac ? 14 : radius
    readonly property int textSize: mac ? 13 : 13
    readonly property int fast: 100

    readonly property var states: dark
        ? ["#75CB89", "#88BCFF", "#D5A5FE", dim, "#D2B83E", "#D2B83E", "#3ACADB", "#FF9EA0", "#D2B83E", text]
        : ["#16723A", "#1E65AA", "#7B50A1", dim, "#746200", "#746200", "#006E78", "#A2454B", "#746200", text]
    readonly property var stateIcons: ["downloading", "upload", "checked-completed", "stopped", "queued", "stalledDL", "force-recheck", "error", "queued", "set-location"]

    /** Shows where the focus is in lists: only for who works with the keyboard. */
    readonly property bool keys: Hands.keys

    function menuKey(event: var): bool {
        return event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && !!(event.modifiers & Qt.ShiftModifier))
    }
    /** Moves what scrolls so far that an item inside it can be seen. */
    function reveal(view: var, item: Item) {
        let over = item
        while (over && over !== view.contentItem)
            over = over.parent
        if (!over)
            return
        const [top, height] = [item.mapToItem(view.contentItem, 0, 0).y, Math.min(item.height, view.height)]
        const least = view.originY ?? 0
        if (top < view.contentY)
            view.contentY = Math.max(least, top - 8)
        else if (top + height > view.contentY + view.height)
            view.contentY = Math.max(least, Math.min(least + view.contentHeight - view.height, top + height + 8 - view.height))
    }
    /** The keys for a page that only scrolls. */
    function scroll(view: var, event: var) {
        const page = view.height - 30
        const by = ({ [Qt.Key_Up]: -40, [Qt.Key_Down]: 40, [Qt.Key_PageUp]: -page, [Qt.Key_PageDown]: page, [Qt.Key_Home]: -view.contentHeight, [Qt.Key_End]: view.contentHeight })[event.key]
        if (by === undefined)
            return
        view.contentY = Math.max(0, Math.min(Math.max(0, view.contentHeight - view.height), view.contentY + by))
        event.accepted = true
    }

    function tint(colour: color, strength: real): color {
        return Qt.rgba(colour.r, colour.g, colour.b, strength)
    }
    function luminance(colour: color): real {
        const linear = one => one <= 0.04045 ? one / 12.92 : Math.pow((one + 0.055) / 1.055, 2.4)
        return 0.2126 * linear(colour.r) + 0.7152 * linear(colour.g) + 0.0722 * linear(colour.b)
    }
}
