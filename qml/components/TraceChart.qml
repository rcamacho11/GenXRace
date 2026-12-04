import QtQuick
import QtQuick.Layouts
import GenXRace

// One lap against the best lap over distance: speed, brake or throttle, with corner names from
// sections.ini along the bottom.
ColumnLayout {
    id: chart

    property var review: ({})
    property int channel: 0 // 0 speed, 1 brake, 2 throttle

    readonly property var lapValues: channel === 0 ? (review.lapSpeed ?? []) : channel === 1 ? (review.lapBrake ?? []) : (review.lapThrottle ?? [])
    readonly property var bestValues: channel === 0 ? (review.bestSpeed ?? []) : channel === 1 ? (review.bestBrake ?? []) : (review.bestThrottle ?? [])
    readonly property real topValue: channel === 0 ? (review.speedMax ?? 300) : 100
    readonly property string unit: channel === 0 ? "km/h" : "%"

    spacing: 8

    RowLayout {
        Layout.fillWidth: true
        Layout.fillHeight: true
        spacing: 8

        Item {
            Layout.preferredWidth: 36
            Layout.fillHeight: true

            Repeater {
                model: [0, 0.5, 1]

                delegate: Text {
                    required property real modelData
                    y: trace.yFor(chart.topValue * modelData) - height / 2
                    width: parent.width
                    horizontalAlignment: Text.AlignRight
                    text: Math.round(chart.topValue * modelData)
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 6

            TraceChartItem {
                id: trace
                objectName: "traceChart"
                Layout.fillWidth: true
                Layout.fillHeight: true
                reference: chart.lapValues.length > 0 && chart.bestValues.length > 0 ? chart.lapValues : []
                values: chart.bestValues.length > 0 ? chart.bestValues : chart.lapValues
                minValue: 0
                maxValue: chart.topValue
                marks: (chart.review.cornerMarks ?? []).map(m => m.pos)
                referenceColor: Theme.grey
                valueColor: chart.channel === 1 ? Theme.critical : Theme.accentStrong
                gridColor: Theme.border
                lineWidth: 2
            }

            Item {
                Layout.fillWidth: true
                implicitHeight: 14
                clip: true

                id: labels

                // Names that would overlap the one before them are left out.
                readonly property var shown: {
                    const out = []
                    let end = -1
                    for (const m of (chart.review.cornerMarks ?? [])) {
                        const x = m.pos * width
                        const w = m.name.length * 5.4 + 10
                        if (x >= end) {
                            out.push(m)
                            end = x + w
                        }
                    }
                    return out
                }

                Repeater {
                    model: labels.shown

                    delegate: Text {
                        required property var modelData
                        x: Math.min(parent.width - width, modelData.pos * parent.width)
                        text: modelData.name
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                    }
                }
            }
        }
    }

    RowLayout {
        Layout.leftMargin: 44
        spacing: 18

        RowLayout {
            visible: (chart.review.bestLegend ?? "").length > 0
            spacing: 6

            Rectangle {
                implicitWidth: 16
                implicitHeight: 3
                radius: 1
                color: chart.channel === 1 ? Theme.critical : Theme.accentStrong
            }

            Text {
                text: chart.review.bestLegend ?? ""
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
            }
        }

        RowLayout {
            visible: (chart.review.lapLegend ?? "").length > 0
            spacing: 6

            Rectangle {
                implicitWidth: 16
                implicitHeight: 3
                radius: 1
                color: Theme.grey
            }

            Text {
                text: chart.review.lapLegend ?? ""
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeCaption
            }
        }

        Text {
            text: chart.unit + " against distance, corners from the track"
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeCaption
        }
    }
}
