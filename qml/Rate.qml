pragma Singleton
import QtQuick

/** Limits of speeds are kept in KiB/s, and shown and typed as the settings say. Sizes stay in bytes. */
QtObject {
    /** Set by the window. */
    property bool bits: false

    readonly property string kib: qsTr("KiB/s")
    readonly property real each: 1024 * 8 / 1000 // kbit in a KiB

    /** Whatever is shown comes back as the same number of KiB: the roundest that does, so 8000 does not become 8004. */
    function shown(value: var): var {
        if (!bits || !(value > 0))
            return value
        for (const step of [1000, 500, 100, 50, 10, 5]) {
            const round = Math.round(value * each / step) * step
            if (round > 0 && read(round) === value)
                return round
        }
        return Math.round(value * each)
    }
    function read(value: real): real {
        return bits && value > 0 ? Math.max(1, Math.round(value / each)) : value
    }
    function words(hint: string): string {
        return bits && hint.startsWith(kib) ? qsTr("kbit/s") + hint.slice(kib.length) : hint
    }
}
