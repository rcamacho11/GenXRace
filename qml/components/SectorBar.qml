import QtQuick
import QtQuick.Layouts
import GenXRace

// One sector: a coloured bar on top, the label, the time and a note in the sector's tone.
// tone is a Theme token: "best" session best, "good" personal best, "warning" slower,
// "grey" live, "greySoft" not driven yet.
Rectangle {
    id: sector

    property string label
    property string value
    property string note
    property string tone: "greySoft"

    readonly property color toneColor: Theme[tone] !== undefined ? Theme[tone] : Theme.grey

    implicitHeight: 68
    radius: Theme.radiusTile
    color: Theme.surface
    border.color: Theme.border
    border.width: 1
    Accessible.role: Accessible.StaticText
    Accessible.name: label + " " + value + (note.length > 0 ? ", " + note : "")

    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: 12
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        height: 5
        radius: 3
        color: sector.toneColor
    }

    RowLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 12
        spacing: 10

        Text {
            text: sector.label
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.weight: Font.Bold
        }

        Text {
            Layout.fillWidth: true
            text: sector.value
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 20
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }

        Text {
            text: sector.note
            color: sector.tone === "greySoft" ? Theme.muted : sector.tone === "grey" ? Theme.ink2 : sector.toneColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.weight: Font.DemiBold
        }
    }
}
