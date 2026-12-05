import QtQuick
import QtQuick.Layouts
import GenXRace

// The HUD over Assetto Corsa (issue #13): a see-through window, always on top, that never takes
// a click or the focus from AC. Next corner, the traces and captions, stacked or side by side,
// at a fixed corner of the main display. Always the dark tokens. Shown only during a session.
Window {
    id: win

    // What to show and how; App.hud and App.settings in the app, set directly by the tests.
    property var hudData: App.hud
    property var settings: App.settings

    readonly property bool side: (settings.hudLayout ?? "stacked") === "side"
    readonly property string position: settings.hudPosition ?? "topLeft"
    readonly property bool showCorner: (settings.hudCorner ?? true) && (hudData.corner ?? "").length > 0
    readonly property bool showTelemetry: settings.hudTelemetry ?? true
    readonly property bool showCaptions: (settings.hudCaptions ?? true) && captions.visible

    readonly property int margin: 24
    // The primary display: the first one Qt lists.
    readonly property var display: Qt.application.screens[0]

    objectName: "hudWindow"
    title: "GenXRace HUD"
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowTransparentForInput
           | Qt.WindowDoesNotAcceptFocus
    transientParent: null
    color: "transparent"
    visible: (hudData.hasSession ?? false) && (showCorner || showTelemetry || showCaptions)

    width: Math.ceil(content.implicitWidth)
    height: Math.ceil(content.implicitHeight)
    screen: display
    x: display.virtualX + (position === "topLeft" ? margin
                           : position === "topRight" ? display.width - width - margin
                                                     : (display.width - width) / 2)
    y: display.virtualY + (position === "bottomCentre" ? display.height - height - margin : margin)

    Rectangle {
        id: content
        objectName: "hudPanel"

        implicitWidth: grid.implicitWidth + 32
        implicitHeight: grid.implicitHeight + 28
        anchors.fill: parent
        radius: 16
        color: Theme.tint(Theme.hud.surface, Theme.hudOpacity)

        GridLayout {
            id: grid

            x: 16
            y: 14
            columns: win.side ? 5 : 1
            columnSpacing: 18
            rowSpacing: 12

            HudNextCorner {
                objectName: "hudCorner"
                visible: win.showCorner
                Layout.preferredWidth: win.side ? 260 : 400
                Layout.alignment: Qt.AlignTop
                corner: win.hudData.corner ?? ""
                lastCall: win.hudData.lastCall ?? ""
            }

            Rectangle {
                objectName: "hudDivider1"
                visible: win.showCorner && (win.showTelemetry || win.showCaptions)
                Layout.preferredWidth: win.side ? 1 : 400
                Layout.preferredHeight: win.side ? 150 : 1
                color: Theme.hud.border
            }

            HudTelemetry {
                objectName: "hudTelemetry"
                visible: win.showTelemetry
                Layout.preferredWidth: win.side ? 380 : 400
                Layout.alignment: Qt.AlignTop
                hud: win.hudData
            }

            Rectangle {
                objectName: "hudDivider2"
                visible: win.showCaptions && (win.showCorner || win.showTelemetry)
                Layout.preferredWidth: win.side ? 1 : 400
                Layout.preferredHeight: win.side ? 150 : 1
                color: Theme.hud.border
            }

            HudCaptions {
                id: captions
                objectName: "hudCaptions"
                // Off in Settings: never shown. Otherwise shown while there is something said.
                enabled: win.settings.hudCaptions ?? true
                opacity: enabled && hasText ? 1 : 0
                Layout.preferredWidth: win.side ? 360 : 400
                Layout.alignment: Qt.AlignTop
                engineer: win.hudData.engineer ?? ""
                driver: win.hudData.driver ?? ""
            }
        }
    }
}
