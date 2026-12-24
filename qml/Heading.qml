import QtQuick

Text {
    textFormat: Text.PlainText
    x: Look.mirrored && parent ? parent.width - width : 0 // a column leaves its things at the left
    topPadding: 6
    color: Look.dim
    font { pixelSize: Look.textSize - 1; weight: Font.DemiBold }
    Accessible.role: Accessible.Heading
}
