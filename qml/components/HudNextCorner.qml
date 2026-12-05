import QtQuick
import QtQuick.Layouts
import GenXRace

// HUD: the corner ahead, named as in sections.ini, and the last call made for it.
ColumnLayout {
    id: panel

    property string corner
    property string lastCall

    spacing: 4

    RowLayout {
        spacing: 8

        MaterialIcon {
            name: "turn_right"
            size: 18
            color: Theme.hud.accent
        }

        Text {
            text: "NEXT"
            color: Theme.hud.muted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            font.bold: true
            font.letterSpacing: 0.9
        }

        Text {
            objectName: "hudCornerName"
            Layout.fillWidth: true
            text: panel.corner
            color: Theme.hud.ink
            font.family: Theme.fontFamily
            font.pixelSize: 20
            font.bold: true
            elide: Text.ElideRight
        }
    }

    Text {
        objectName: "hudLastCall"
        Layout.fillWidth: true
        text: panel.lastCall.length > 0 ? "Last call: " + panel.lastCall : "No call yet for this corner"
        color: Theme.hud.ink2
        font.family: Theme.fontFamily
        font.pixelSize: 13
        wrapMode: Text.WordWrap
    }
}
