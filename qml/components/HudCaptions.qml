import QtQuick
import QtQuick.Layouts
import GenXRace

// HUD: the driver's question and what the engineer is saying. Shown for as long as it is spoken
// (AppController decides when a line goes); fades out over 200 ms, then takes no space.
ColumnLayout {
    id: panel

    property string engineer
    property string driver

    // What is drawn: the last lines, kept while the panel fades out.
    property string shownEngineer
    property string shownDriver
    readonly property bool hasText: engineer.length > 0 || driver.length > 0

    spacing: 8
    opacity: hasText ? 1 : 0
    visible: opacity > 0

    Behavior on opacity {
        NumberAnimation { duration: 200 }
    }

    // Reads the lines themselves: hasText may not have caught up inside a change handler.
    function refresh() {
        if (engineer.length > 0 || driver.length > 0) {
            shownEngineer = engineer
            shownDriver = driver
        }
    }
    onEngineerChanged: refresh()
    onDriverChanged: refresh()
    Component.onCompleted: refresh()

    RowLayout {
        objectName: "hudDriverLine"
        Layout.fillWidth: true
        visible: panel.shownDriver.length > 0
        spacing: 8

        MaterialIcon {
            Layout.alignment: Qt.AlignTop
            name: "mic"
            size: 18
            color: Theme.hud.ink2
        }

        Text {
            Layout.fillWidth: true
            text: panel.shownDriver
            color: Theme.hud.ink2
            font.family: Theme.fontFamily
            font.pixelSize: 15
            wrapMode: Text.WordWrap
        }
    }

    RowLayout {
        objectName: "hudEngineerLine"
        Layout.fillWidth: true
        visible: panel.shownEngineer.length > 0
        spacing: 8

        MaterialIcon {
            Layout.alignment: Qt.AlignTop
            name: "record_voice_over"
            size: 18
            color: Theme.hud.accent
        }

        Text {
            Layout.fillWidth: true
            text: panel.shownEngineer
            color: Theme.hud.ink
            font.family: Theme.fontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
            wrapMode: Text.WordWrap
        }
    }
}
