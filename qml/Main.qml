import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import GenXRace

ApplicationWindow {
    id: window

    width: Math.min(1440, Screen.desktopAvailableWidth - 80)
    height: Math.min(900, Screen.desktopAvailableHeight - 80)
    minimumWidth: 1180
    minimumHeight: 760
    // Set by main.cpp from --profile; empty for the real data folder.
    property string profileName: ""

    visible: true
    title: profileName.length > 0 ? "GenXRace (" + profileName + ")" : "GenXRace"
    color: Theme.page

    font.family: Theme.fontFamily
    font.pixelSize: Theme.sizeText

    Material.theme: Theme.dark ? Material.Dark : Material.Light
    Material.accent: Theme.accentStrong
    Material.primary: Theme.accentStrong
    Material.background: Theme.page
    Material.foreground: Theme.ink

    // Nothing is pushed to the screen while it cannot be seen; the backend keeps recording.
    onVisibilityChanged: App.setWindowActive(visibility !== Window.Minimized && visibility !== Window.Hidden)

    Connections {
        target: App
        function onShowPage(index) { rail.currentIndex = index }
        function onNotice(text) {
            snack.text = text
            snack.open()
        }
    }

    // The HUD over AC: its own window, while it is switched on in Settings.
    Loader {
        id: hudLoader
        objectName: "hudLoader"
        active: App.settings.hudOn ?? false
        sourceComponent: Component {
            Hud {}
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        NavRail {
            id: rail
            objectName: "navRail"
            Layout.fillHeight: true
        }

        StackLayout {
            objectName: "pages"
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: rail.currentIndex

            LivePage {}
            ReviewPage {}
            SessionsPage {}
            SettingsPage {}
        }
    }

    Popup {
        id: snack
        objectName: "notice"

        property string text

        x: (window.width - width) / 2
        y: window.height - height - 28
        padding: 0
        closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
        onOpened: snackTimer.restart()

        background: Rectangle {
            radius: 12
            color: Theme.ink
        }

        contentItem: Text {
            leftPadding: 20
            rightPadding: 20
            topPadding: 14
            bottomPadding: 14
            text: snack.text
            color: Theme.page
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
        }

        Timer {
            id: snackTimer
            interval: 4000
            onTriggered: snack.close()
        }
    }
}
