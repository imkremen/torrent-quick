import QtQuick
import QtQuick.Controls.impl

/** An icon in any colour. */
ColorImage {
    property string name
    property int size: 16

    source: name ? Qt.resolvedUrl("../icons/" + name + ".svg") : ""
    sourceSize: Qt.size(size, size)
    color: Look.text
    mirror: Look.mirrored && name === "chevron-right"
}
