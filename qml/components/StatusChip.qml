import QtQuick
import QtQuick.Layouts
import GenXRace

// Icon and label on a 14% tint of its tone. Pill shaped.
// tone is a Theme token name: "accent", "good", "warning", "critical" or "ink2".
Rectangle {
    id: chip

    property string icon
    property string text
    property string tone: "accent"

    readonly property color toneColor: Theme[tone] !== undefined ? Theme[tone] : Theme.ink2
    readonly property color contentColor: tone === "accent" ? Theme.accentStrong : toneColor

    implicitWidth: row.implicitWidth + 10 + 12
    implicitHeight: row.implicitHeight + 5 + 5
    radius: height / 2
    color: Theme.tint(toneColor, Theme.tintOpacity)
    Accessible.role: Accessible.StaticText
    Accessible.name: text

    RowLayout {
        id: row
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left
        anchors.leftMargin: 10
        spacing: 6

        MaterialIcon {
            visible: chip.icon.length > 0
            name: chip.icon
            size: 16
            color: chip.contentColor
        }

        Text {
            text: chip.text
            color: chip.contentColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeLabel
            font.weight: Font.DemiBold
        }
    }
}
