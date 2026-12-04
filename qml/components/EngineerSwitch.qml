import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// The race engineer on/off switch in the Live header. Off stops Claude Code, silences calls and
// push-to-talk; laps are still recorded.
Rectangle {
    id: box

    property alias checked: toggle.checked
    signal toggled(bool on)

    implicitWidth: row.implicitWidth + 32
    implicitHeight: 46
    radius: height / 2
    color: Theme.surface
    border.color: Theme.border
    border.width: 1

    RowLayout {
        id: row
        anchors.centerIn: parent
        spacing: 10

        Text {
            text: "Race engineer"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            font.weight: Font.DemiBold
        }

        Switch {
            id: toggle
            objectName: "engineerSwitch"
            Accessible.name: "Race engineer"
            onToggled: box.toggled(checked)
        }
    }
}
