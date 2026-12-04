import QtQuick
import QtQuick.Layouts
import GenXRace

// The push-to-talk bar at the foot of Live: idle, listening (button held) or off.
Rectangle {
    id: bar

    property string mode: "idle" // idle, listening, off
    property string text
    property string device
    property string voice
    property string note

    implicitHeight: 64
    radius: height / 2
    color: mode === "listening" ? Theme.accentStrong : mode === "off" ? Theme.surface2 : Theme.surface
    border.color: mode === "idle" ? Theme.border : "transparent"
    border.width: 1
    Accessible.role: Accessible.StaticText
    Accessible.name: label.text

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 22
        spacing: 14

        Rectangle {
            implicitWidth: 40
            implicitHeight: 40
            radius: 20
            color: bar.mode === "listening" ? Theme.tint(Theme.onAccent, 0.2)
                 : bar.mode === "off" ? Theme.tint(Theme.ink, 0.06) : Theme.accentSoft

            MaterialIcon {
                anchors.centerIn: parent
                name: bar.mode === "listening" ? "graphic_eq" : "mic"
                size: 22
                color: bar.mode === "listening" ? Theme.onAccent : bar.mode === "off" ? Theme.muted : Theme.accentStrong
            }
        }

        Text {
            id: label
            objectName: "pttText"
            Layout.fillWidth: true
            text: bar.mode === "listening" ? "Listening. Release to send."
                : bar.mode === "off" ? "Push-to-talk is off while the race engineer is off"
                : (bar.note.length > 0 ? bar.note : bar.text)
            color: bar.mode === "listening" ? Theme.onAccent : bar.mode === "off" ? Theme.muted : Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeBody
            font.weight: bar.mode === "off" ? Font.Normal : Font.DemiBold
            elide: Text.ElideRight
        }

        Text {
            visible: bar.mode === "idle" && bar.device.length > 0
            text: bar.device
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
        }

        MaterialIcon {
            visible: bar.mode === "idle"
            name: "volume_up"
            size: 18
            color: Theme.muted
        }

        Text {
            visible: bar.mode === "idle"
            text: bar.voice
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
        }
    }
}
