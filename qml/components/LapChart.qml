import QtQuick
import QtQuick.Layouts
import GenXRace

// Lap times as bars, with the axis in seconds, lap numbers under the bars and a legend.
// Clicking a bar picks that lap for the trace.
ColumnLayout {
    id: chart

    property var laps: []
    property real minS: 0
    property real maxS: 1
    property int selectedLap: -1
    signal lapClicked(int lap)

    spacing: 10

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 8

        // Axis labels
        Item {
            Layout.preferredWidth: 40
            Layout.fillHeight: true

            Repeater {
                model: {
                    const span = chart.maxS - chart.minS
                    const step = span <= 3 ? 0.5 : span <= 6 ? 1.0 : span <= 15 ? 2.5 : 5.0
                    const ticks = []
                    for (let s = Math.ceil(chart.minS / step) * step; s <= chart.maxS + 1e-6; s += step)
                        ticks.push(s)
                    return ticks
                }

                delegate: Text {
                    required property real modelData
                    y: bars.yFor(modelData) - height / 2
                    width: parent.width
                    horizontalAlignment: Text.AlignRight
                    text: modelData.toFixed(1)
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 8

            LapChartItem {
                id: bars
                objectName: "lapChart"
                Layout.fillWidth: true
                Layout.fillHeight: true
                laps: chart.laps
                minS: chart.minS
                maxS: chart.maxS
                selectedLap: chart.selectedLap
                bestColor: Theme.best
                validColor: Theme.accent
                cutColor: Theme.critical
                outInColor: Theme.greySoft
                gridColor: Theme.border
                selectedColor: Theme.ink2

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: mouse => {
                        const lap = bars.lapAt(mouse.x)
                        if (lap >= 0)
                            chart.lapClicked(lap)
                    }
                }
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: 16

                Repeater {
                    model: chart.laps

                    delegate: Text {
                        required property var modelData
                        required property int index
                        // Every lap number while they fit, else every other one.
                        visible: chart.laps.length <= 20 || index % 2 === 0
                        x: bars.barCenter(index) - width / 2
                        text: modelData.lap
                        color: modelData.lap === chart.selectedLap ? Theme.ink : Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: modelData.lap === chart.selectedLap ? Font.Bold : Font.Normal
                    }
                }
            }
        }
    }

    // Wraps onto a second line when the card is narrow.
    Flow {
        Layout.leftMargin: 48
        Layout.fillWidth: true
        spacing: 6

        Repeater {
            model: [
                { label: "Best lap", tone: "best" },
                { label: "Valid lap", tone: "accent" },
                { label: "Cut, not counted", tone: "critical" },
                { label: "Out and in laps", tone: "greySoft" }
            ]

            delegate: Row {
                required property var modelData
                rightPadding: 12
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10
                    height: 10
                    radius: 2
                    color: Theme[modelData.tone]
                }

                Text {
                    text: modelData.label
                    color: Theme.ink2
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                }
            }
        }
    }
}
