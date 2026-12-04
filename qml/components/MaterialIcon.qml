import QtQuick
import GenXRace

// A Material Symbols Rounded glyph by ligature name, for example "speed" or "settings".
Text {
    id: icon

    property string name
    property int size: 24

    text: name
    color: Theme.ink2
    textFormat: Text.PlainText
    font.family: Theme.iconFamily
    font.pixelSize: size
    width: size
    height: size
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
    Accessible.ignored: true
}
