pragma Singleton
import QtQuick

// GenXRace design tokens. The same names are Figma variables in the collections "genxrace"
// (light) and "genxrace-dark" (dark). Screens only ever use these names; the palette swaps
// as a whole when the colour scheme changes.
QtObject {
    id: theme

    readonly property bool dark: Qt.styleHints.colorScheme === Qt.ColorScheme.Dark

    readonly property var lightPalette: ({
        page: "#F3F5F0", surface: "#FFFFFF", surface2: "#EBEFE7", border: "#D8DED3",
        ink: "#1F2421", ink2: "#5B635D", muted: "#8A918B",
        accent: "#7FA86A", accentStrong: "#4F7A3C", accentSoft: "#E2ECDA", onAccent: "#FFFFFF",
        grey: "#9BA39C", greySoft: "#E6E9E6",
        good: "#3E9A72", warning: "#C08A2E", critical: "#C2536A", best: "#8E7CC3",
        scrim: "#1F2421", surfaceRaised: "#FFFFFF"
    })

    readonly property var darkPalette: ({
        page: "#181818", surface: "#222222", surface2: "#2C2C2C", border: "#393939",
        ink: "#EDEDED", ink2: "#B5B5B5", muted: "#8C8C8C",
        accent: "#8FBA78", accentStrong: "#A8CF92", accentSoft: "#33402C", onAccent: "#15200F",
        grey: "#8F8F8F", greySoft: "#474747",
        good: "#5CC193", warning: "#DDA950", critical: "#E57F92", best: "#AE9CE4",
        scrim: "#000000", surfaceRaised: "#303030"
    })

    readonly property var palette: dark ? darkPalette : lightPalette

    // Colour tokens
    readonly property color page: palette.page                  // window background
    readonly property color surface: palette.surface            // cards, rail
    readonly property color surface2: palette.surface2          // quiet fills, disabled bar
    readonly property color border: palette.border              // hairlines
    readonly property color ink: palette.ink                    // main text
    readonly property color ink2: palette.ink2                  // secondary text
    readonly property color muted: palette.muted                // labels, captions
    readonly property color accent: palette.accent              // matcha: bars, valid laps
    readonly property color accentStrong: palette.accentStrong  // filled buttons, active icons
    readonly property color accentSoft: palette.accentSoft      // tonal buttons, active nav pill
    // Text on accentStrong. QML reads "on" plus a capital as a signal handler, so a declared
    // binding here would be dropped; the binding is attached in Component.onCompleted instead.
    property color onAccent
    readonly property color grey: palette.grey                  // comparison trace, live sector
    readonly property color greySoft: palette.greySoft          // out and in laps
    readonly property color good: palette.good                  // personal best, healthy tyre
    readonly property color warning: palette.warning            // slower lap, tyre out of window
    readonly property color critical: palette.critical          // time lost, cut lap
    readonly property color best: palette.best                  // session best
    readonly property color scrim: palette.scrim                // behind dialogs, at scrimOpacity
    readonly property color surfaceRaised: palette.surfaceRaised // dialogs

    // The HUD over AC (Hud.qml) is always dark, whatever the app's theme: the same dark tokens,
    // read by name (Theme.hud.ink, Theme.hud.accentStrong, ...). Its panel fill is the dark
    // surface at hudOpacity.
    readonly property var hud: darkPalette
    readonly property real hudOpacity: 0.72

    readonly property real scrimOpacity: 0.32
    readonly property real tintOpacity: 0.14   // StatusChip fill

    // Returns c with alpha a, for tints of a token.
    function tint(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a)
    }

    // Type
    readonly property string fontFamily: "Titillium Web"
    readonly property string iconFamily: "Material Symbols Rounded"

    readonly property int sizeDisplay: 32   // StatTile value
    readonly property int sizeTitle: 30     // page title
    readonly property int sizeBody: 15      // setting titles, field values
    readonly property int sizeText: 14      // body, subtitles, buttons
    readonly property int sizeLabel: 13     // card titles, chips
    readonly property int sizeCaption: 12   // tile labels, nav labels

    // Radii
    readonly property int radiusCard: 16
    readonly property int radiusTile: 16
    readonly property int radiusField: 10
    readonly property int radiusDialog: 28
    readonly property int radiusFull: 999

    // Layout
    readonly property int railWidth: 96
    readonly property int pagePadH: 32
    readonly property int pagePadV: 26
    readonly property int pageGap: 18

    Component.onCompleted: theme.onAccent = Qt.binding(() => theme.palette.onAccent)
}
