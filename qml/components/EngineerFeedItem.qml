import QtQuick
import QtQuick.Layouts
import GenXRace

// One line in the Engineer feed: who said it (Coach, Engineer or You), meta, time and the text.
RowLayout {
    id: item

    property string source: "coach" // coach, engineer, driver
    property string meta
    property string time
    property string text

    readonly property string who: source === "engineer" ? "Engineer" : source === "driver" ? "You" : "Coach"
    readonly property string iconName: source === "engineer" ? "headset_mic" : source === "driver" ? "mic" : "bolt"
    readonly property color iconTone: source === "engineer" ? Theme.best : source === "driver" ? Theme.ink2 : Theme.accentStrong

    spacing: 14

    Rectangle {
        Layout.alignment: Qt.AlignTop
        implicitWidth: 36
        implicitHeight: 36
        radius: 18
        color: item.source === "driver" ? Theme.surface2 : Theme.tint(item.iconTone, 0.16)

        MaterialIcon {
            anchors.centerIn: parent
            name: item.iconName
            size: 20
            color: item.iconTone
        }
    }

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 3

        RowLayout {
            Layout.fillWidth: true
            spacing: 8

            Text {
                text: item.who
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
                font.weight: Font.Bold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 0.8
            }

            Text {
                Layout.fillWidth: true
                text: item.meta
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
                elide: Text.ElideRight
            }

            Text {
                text: item.time
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
                font.features: { "tnum": 1 }
            }
        }

        Text {
            Layout.fillWidth: true
            text: item.text
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeBody
            font.weight: item.source === "coach" ? Font.DemiBold : Font.Normal
            wrapMode: Text.WordWrap
        }
    }
}
