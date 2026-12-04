import QtQuick
import QtQuick.Layouts
import GenXRace

// Track map, lap N: the selected lap's own line, each corner or sector coloured against your best
// this session. Hovering one fills the panel beside the map.
Card {
    id: card

    property var mapData: ({})
    readonly property bool sectors: picker.currentIndex === 1
    readonly property var segments: (sectors ? mapData.sectors : mapData.corners) ?? []
    readonly property bool hasOutline: mapData.hasOutline ?? false
    readonly property bool hasAiLine: (mapData.reference ?? []).length > 0

    // Shown in the panel: the one under the pointer, else the one that cost the most.
    readonly property int shownIndex: {
        if (map.hoveredIndex >= 0)
            return map.hoveredIndex
        for (const rating of ["bad", "okay", "good", "fastest"]) {
            const i = segments.findIndex(s => s.rating === rating)
            if (i >= 0)
                return i
        }
        return segments.length > 0 ? 0 : -1
    }

    title: mapData.title ?? "Track map"
    icon: "route"
    headerRight: [
        Segmented {
            id: picker
            objectName: "trackMapView"
            namePrefix: "trackMap"
            options: ["Corners", "Sectors"]
            onCurrentIndexChanged: map.hoveredIndex = -1
        }
    ]

    RowLayout {
        visible: card.hasOutline
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(440, detail.implicitHeight)
        spacing: 24

        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            TrackMapItem {
                id: map
                objectName: "trackMap"
                anchors.fill: parent
                outline: card.mapData.outline ?? []
                segments: card.segments
                baseColor: Theme.greySoft
                fastestColor: Theme.best
                goodColor: Theme.good
                okayColor: Theme.warning
                badColor: Theme.critical
                lineWidth: 7
                reference: card.sectors ? [] : (card.mapData.reference ?? [])
                marks: card.sectors ? [] : (card.mapData.marks ?? [])
                referenceColor: Theme.ink
                markColor: Theme.critical
            }

            MouseArea {
                anchors.fill: map
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
                onPositionChanged: mouse => map.hoveredIndex = map.segmentAt(mouse.x, mouse.y)
                onExited: map.hoveredIndex = -1
            }

            // Where the lap starts.
            RowLayout {
                readonly property point at: map.revision > 0 && card.hasOutline ? map.pointFor(0) : Qt.point(-1000, -1000)
                x: at.x - width - 10
                y: at.y - height / 2
                spacing: 4

                Text {
                    text: "Start"
                    color: Theme.ink2
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                }

                MaterialIcon {
                    name: "flag"
                    size: 16
                    color: Theme.ink2
                }
            }

            // The name of the one in the panel, beside its stretch of line.
            Text {
                readonly property point at: map.revision > 0 && card.shownIndex >= 0 && card.segments.length > 0
                                            ? map.segmentCenter(card.shownIndex) : Qt.point(-1000, -1000)
                x: at.x + 12
                y: at.y - height - 6
                text: card.shownIndex >= 0 ? (card.segments[card.shownIndex]?.name ?? "") : ""
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeText
                font.weight: Font.Bold
                style: Text.Outline
                styleColor: Theme.surface
            }
        }

        TrackMapDetail {
            id: detail
            objectName: "trackMapDetail"
            Layout.alignment: Qt.AlignVCenter
            // 420 wide, down to 300 so the map keeps most of a narrow card.
            Layout.preferredWidth: Math.max(300, Math.min(420, card.width * 0.38))
            segment: card.shownIndex >= 0 ? card.segments[card.shownIndex] : ({})
            sectors: card.sectors
        }
    }

    // The legend, then the hint; wraps onto more lines when the card is narrow.
    Flow {
        visible: card.hasOutline
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: [
                { label: "Fastest, your best this session", tone: Theme.best },
                { label: "Good, within 0.10 s", tone: Theme.good },
                { label: "Okay, 0.10 to 0.30 s off", tone: Theme.warning },
                { label: "Bad, over 0.30 s off", tone: Theme.critical },
                { label: card.sectors ? "" : "Between corners", tone: Theme.greySoft },
                { label: card.sectors || !card.hasAiLine ? "" : "AI racing line", tone: Theme.ink, thin: true },
                { label: card.sectors || !card.hasAiLine ? "" : "Off the AI line", tone: Theme.critical, square: true }
            ]

            delegate: Row {
                required property var modelData
                rightPadding: 12
                visible: modelData.label.length > 0
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: modelData.square ? 10 : 18
                    height: modelData.square ? 10 : (modelData.thin ? 2 : 6)
                    radius: modelData.square ? 2 : 3
                    color: modelData.tone
                }

                Text {
                    text: modelData.label
                    color: Theme.ink2
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                }
            }
        }

        Text {
            text: card.sectors ? "Hover a sector for its time and what the engineer said"
                               : "Hover a corner for its time, data and what the engineer said"
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
        }
    }

    // A lap saved without positions has no line to draw.
    ColumnLayout {
        objectName: "trackMapEmpty"
        visible: !card.hasOutline
        Layout.fillWidth: true
        Layout.topMargin: 44
        Layout.bottomMargin: 44
        spacing: 8

        MaterialIcon {
            Layout.alignment: Qt.AlignHCenter
            name: "route"
            size: 40
            color: Theme.muted
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "No track map for this lap"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.Bold
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: "This lap was saved without car positions, so its line cannot be drawn."
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
        }
    }
}
