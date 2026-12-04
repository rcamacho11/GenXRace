import QtQuick
import QtQuick.Layouts
import GenXRace

// One tyre: core temperature in its window tone, pressure and wear.
Rectangle {
    id: cell

    property string wheel
    property string temp
    property string psi
    property string wear
    property string tone: "good" // good in window, warning out of it, greySoft no data

    readonly property color toneColor: Theme[tone] !== undefined ? Theme[tone] : Theme.grey
    // Short (a small window): one line, wheel, temperature and pressure side by side.
    readonly property bool compact: height > 0 && height < 84

    implicitHeight: 102
    radius: 12
    color: Theme.tint(toneColor, tone === "greySoft" ? 0.25 : 0.10)
    border.color: Theme.tint(toneColor, 0.35)
    border.width: 1
    Accessible.role: Accessible.StaticText
    Accessible.name: wheel + " " + temp + ", " + psi

    RowLayout {
        visible: cell.compact
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 8

        Text {
            text: cell.wheel
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.weight: Font.Bold
        }

        Text {
            Layout.fillWidth: true
            text: cell.temp
            color: cell.tone === "warning" ? Theme.warning : Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeBody + 3
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
            elide: Text.ElideRight
        }

        Text {
            text: cell.psi
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.features: { "tnum": 1 }
        }
    }

    ColumnLayout {
        visible: !cell.compact
        anchors.fill: parent
        anchors.margins: 14
        spacing: 2

        RowLayout {
            Layout.fillWidth: true

            Text {
                Layout.fillWidth: true
                text: cell.wheel
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
                font.weight: Font.Bold
            }

            Rectangle {
                visible: cell.tone !== "greySoft"
                width: 8
                height: 8
                radius: 4
                color: cell.toneColor
            }
        }

        Text {
            text: cell.temp
            color: cell.tone === "warning" ? Theme.warning : Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 24
            font.weight: Font.Bold
            font.features: { "tnum": 1 }
        }

        Text {
            text: cell.psi + (cell.wear.length > 0 ? "   " + cell.wear : "")
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
            font.features: { "tnum": 1 }
        }
    }
}
