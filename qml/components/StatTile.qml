import QtQuick
import QtQuick.Layouts
import GenXRace

// Label, big tabular value, optional sub line in a tone.
Rectangle {
    id: tile

    property string label
    property string value
    property string sub
    property color valueColor: Theme.ink
    property color subColor: Theme.ink2

    implicitWidth: column.implicitWidth + 40
    implicitHeight: column.implicitHeight + 32
    radius: Theme.radiusTile
    color: Theme.surface
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.StaticText
    Accessible.name: label + " " + value + (sub.length > 0 ? ", " + sub : "")

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.topMargin: 16
        anchors.bottomMargin: 16
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        spacing: 4

        Text {
            Layout.fillWidth: true
            text: tile.label
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.weight: Font.Bold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: Theme.sizeCaption * 0.08
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            text: tile.value
            color: tile.valueColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeDisplay
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
            lineHeightMode: Text.FixedHeight
            lineHeight: 38
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            // Always laid out, so tiles in a row keep the same height with or without a sub line.
            text: tile.sub.length > 0 ? tile.sub : " "
            color: tile.subColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeLabel
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }
    }
}
