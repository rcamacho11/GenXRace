import QtQuick
import QtQuick.Layouts
import GenXRace

// HUD: speed, throttle and brake against distance, this lap so far against the best lap, as the
// Review page draws them (TraceChartItem), with the corner starts as lines.
ColumnLayout {
    id: panel

    property var hud: ({})

    spacing: 8

    component Trace: ColumnLayout {
        id: trace

        property string label
        property string unit
        property var values: []
        property var best: []
        property real topValue: 100
        property real now: 0
        property int chartHeight: 26

        spacing: 2

        RowLayout {
            Layout.fillWidth: true
            spacing: 6

            Text {
                Layout.fillWidth: true
                text: trace.label.toUpperCase()
                color: Theme.hud.muted
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.bold: true
                font.letterSpacing: 0.9
            }

            Text {
                objectName: "hudValue"
                text: Math.round(trace.now) + " " + trace.unit
                color: Theme.hud.ink
                font.family: Theme.fontFamily
                font.pixelSize: 13
                font.bold: true
                font.features: { "tnum": 1 }
            }
        }

        TraceChartItem {
            id: chart
            objectName: "hudTrace"
            Layout.fillWidth: true
            Layout.preferredHeight: trace.chartHeight
            values: trace.values
            reference: trace.best
            pointCount: panel.hud.points ?? 0
            minValue: 0
            maxValue: trace.topValue
            marks: panel.hud.marks ?? []
            valueColor: Theme.hud.accentStrong
            referenceColor: Theme.hud.grey
            referenceDashed: true
            gridColor: Theme.hud.border
            lineWidth: 2

            // The car, at the end of this lap so far.
            Rectangle {
                visible: trace.values.length > 0
                width: 7
                height: 7
                radius: 3.5
                color: Theme.hud.accentStrong
                x: (trace.values.length - 1) / Math.max(1, (panel.hud.points ?? trace.values.length) - 1) * chart.width - 3.5
                y: Math.max(0, Math.min(chart.height, chart.yFor(trace.values.length > 0 ? trace.values[trace.values.length - 1] : 0))) - 3.5
            }
        }
    }

    Trace {
        objectName: "hudSpeed"
        Layout.fillWidth: true
        label: "Speed"
        unit: "km/h"
        values: panel.hud.lapSpeed ?? []
        best: panel.hud.bestSpeed ?? []
        topValue: panel.hud.speedMax ?? 300
        now: panel.hud.speed ?? 0
        chartHeight: 46
    }

    Trace {
        objectName: "hudThrottle"
        Layout.fillWidth: true
        label: "Throttle"
        unit: "%"
        values: panel.hud.lapThrottle ?? []
        best: panel.hud.bestThrottle ?? []
        now: panel.hud.throttle ?? 0
    }

    Trace {
        objectName: "hudBrake"
        Layout.fillWidth: true
        label: "Brake"
        unit: "%"
        values: panel.hud.lapBrake ?? []
        best: panel.hud.bestBrake ?? []
        now: panel.hud.brake ?? 0
    }

    RowLayout {
        spacing: 12

        Repeater {
            model: [{ color: Theme.hud.accentStrong, text: "This lap" }, { color: Theme.hud.grey, text: "Best lap" }]

            delegate: RowLayout {
                required property var modelData
                spacing: 5

                Rectangle {
                    implicitWidth: 14
                    implicitHeight: 3
                    radius: 2
                    color: modelData.color
                }

                Text {
                    text: modelData.text
                    color: Theme.hud.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }
        }
    }
}
