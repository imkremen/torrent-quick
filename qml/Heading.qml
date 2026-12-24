import QtQuick

Text {
    textFormat: Text.PlainText
    topPadding: 6
    color: Look.dim
    font { pixelSize: Look.textSize - 1; weight: Font.DemiBold }
    Accessible.role: Accessible.Heading
}
